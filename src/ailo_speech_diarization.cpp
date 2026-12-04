/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_speech_diarization.hpp"
#include "ailo/speech.h"
#include "ailo_speech_text_internal.hpp"
#include "ggml_graph.hpp"
#include "tokenizer.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ailo::speech {
namespace {
constexpr int activity_hop = AILO_SPEECH_SAMPLE_RATE / 100;
constexpr int speaker_slots = 8;
} // namespace

Diarization::Diarization(const char *path, int threads,
                         const pk::ParakeetConfig &recognizer)
    : backend_(threads ? threads : 4, nullptr),
      pieces_(recognizer.tokenizer_pieces),
      stride_(static_cast<long long>(recognizer.hop_length) *
              recognizer.subsampling_factor) {
  if (!backend_.handle())
    throw std::runtime_error(
        "Could not initialize the diarization CPU backend");
  const pk::BackendScope route(backend_);
  if (!model_.load(path))
    throw std::runtime_error("Could not load the speaker diarization GGUF");
  const auto &cfg = model_.config();
  if (cfg.arch != "diarization" || !cfg.diarization.present ||
      cfg.sample_rate != AILO_SPEECH_SAMPLE_RATE ||
      cfg.hop_length != activity_hop || cfg.normalize != "NA" ||
      cfg.diarization.n_speakers != speaker_slots || stride_ <= 0)
    throw std::runtime_error("Expected a 16 kHz Nemotron 3 diarization GGUF");
  if (!model_.realize_weights(backend_.handle()))
    throw std::runtime_error("Could not place diarization model weights");
  // The 1.04 s preset runs the full speaker-cache graph less often. Keep
  // this on CPU so Raphael can spend its compute budget on recognition.
  stream_ = std::make_unique<pk::DiarPcmStream>(model_, pk::DiarLatency::Low);
}

void Diarization::observe(const float *pcm, int count, bool finishing) {
  const pk::BackendScope route(backend_);
  auto &state = stream_->sd();
  const auto start = state.frames_done();
  std::vector<pk::StreamingSpeakerSegment> closed;
  stream_->feed(pcm, count, finishing, closed);
  const auto &prob = state.last_probs();
  const int frames = state.last_frames();
  if (prob.size() != static_cast<size_t>(frames) * speaker_slots)
    throw std::runtime_error(
        "Speaker diarization returned an invalid frame block");
  for (int frame = 0; frame < frames; ++frame) {
    unsigned mask = 0;
    for (int speaker = 0; speaker < speaker_slots; ++speaker) {
      const float value = prob[static_cast<size_t>(speaker) * frames + frame];
      if (!std::isfinite(value))
        throw std::runtime_error(
            "Speaker diarization returned non-finite scores");
      if (value >= model_.config().diarization.onset_threshold)
        mask |= 1U << speaker;
    }
    activity_[(start + frame) % activity_.size()] =
        static_cast<unsigned char>(mask);
  }
}

void Diarization::decode(const std::vector<pk::TokenInfo> &tokens, int frames) {
  bool changed = false;
  for (auto token : tokens) {
    const auto &piece = pieces_.at(token.id);
    if (piece == "<EOU>" || piece == "<EOB>") {
      boundary();
      changed = false;
      continue;
    }
    if (piece.empty() || (piece.front() == '<' && piece.back() == '>') ||
        (piece.front() == '[' && piece.back() == ']'))
      continue;
    const auto sample = decoded_sample_ + token.frame * stride_;
    // Keep the unresolved word bounded even on malformed token streams or a
    // checkpoint that resumes after a long silence without an endpoint.
    if (!open_word_.empty() && (open_word_.size() >= 512 ||
                                sample - word_origin_ >= activity_hop * 500))
      group(true);
    if (open_word_.empty())
      word_origin_ = sample;
    token.frame = static_cast<int>((sample - word_origin_) / stride_);
    open_word_.push_back(token);
    changed = true;
  }
  decoded_sample_ += frames * stride_;
  if (changed)
    group(false);
}

std::vector<TimedSpeechPiece>
group_speech_tokens(const std::vector<pk::TokenInfo> &tokens,
                    const std::vector<std::string> &pieces, bool first_joined) {
  std::vector<TimedSpeechPiece> result;
  for (auto &word : pk::group_words(tokens, pieces, 1.0f)) {
    const bool joined = result.empty() && first_joined;
    auto first = word.tok_first;
    if (has_unspaced(word.text)) {
      std::string_view remaining = word.text;
      const auto append = [&](std::string_view text, int through, float end) {
        const auto start = first == word.tok_first
                               ? word.start
                               : static_cast<float>(tokens[first].frame);
        pk::Word piece = word;
        piece.text = text;
        piece.tok_first = first;
        piece.tok_last = through;
        piece.start = start;
        piece.end = end;
        result.push_back({std::move(piece), first != word.tok_first || joined});
      };
      // Timing comes from token boundaries, but group_words owns the text.
      // Its normalized words can omit tokens such as '_' before punctuation.
      std::vector<int32_t> ids{tokens[first].id};
      for (auto i = first + 1; i <= word.tok_last; ++i) {
        if (starts_unspaced(pieces[tokens[i].id])) {
          auto prefix = pk::detokenize(pieces, ids);
          const auto matches = [&] {
            return !prefix.empty() && prefix.size() < remaining.size() &&
                   remaining.substr(0, prefix.size()) == prefix;
          };
          auto end =
              static_cast<float>(tokens[i - 1].frame + tokens[i - 1].span);
          if (!matches()) {
            const auto normalized = pk::group_words(
                {tokens.begin() + first, tokens.begin() + i}, pieces, 1.0f);
            if (normalized.size() == 1) {
              prefix = normalized.front().text;
              end = normalized.front().end;
            }
          }
          if (matches()) {
            append(remaining.substr(0, prefix.size()), i - 1, end);
            remaining.remove_prefix(prefix.size());
            first = i;
            ids.clear();
          }
        }
        ids.push_back(tokens[i].id);
      }
      if (first != word.tok_first) {
        append(remaining, word.tok_last, word.end);
        continue;
      }
    }
    result.push_back({std::move(word), joined});
  }
  return result;
}

void Diarization::group(bool flush) {
  const auto grouped = group_speech_tokens(open_word_, pieces_, open_joined_);
  const size_t keep = !flush && !grouped.empty() ? 1 : 0;
  for (size_t i = 0; i < grouped.size() - keep; ++i) {
    const auto &[word, joined] = grouped[i];
    if (!word.text.empty())
      words_.push_back(
          {word.text,
           word_origin_ + static_cast<long long>(word.start) * stride_,
           word_origin_ + static_cast<long long>(word.end) * stride_, 0, 0,
           joined});
  }
  if (!keep) {
    open_word_.clear();
    open_joined_ = false;
    return;
  }
  open_word_.erase(open_word_.begin(),
                   open_word_.begin() + grouped.back().word.tok_first);
  open_joined_ = grouped.back().joined;
  const int offset = open_word_.front().frame;
  word_origin_ += offset * stride_;
  for (auto &token : open_word_)
    token.frame -= offset;
}

void Diarization::boundary() {
  group(true);
  if (words_.empty() || !words_.back().text.empty())
    words_.emplace_back();
}

void Diarization::start_encoder(long long next_sample) {
  // A silence endpoint resets ASR caches only. The diarizer's clock and
  // speaker memory continue, including across repeated appearances.
  decoded_sample_ = next_sample;
}

void Diarization::attribute(SpeakerWord &word) const {
  const auto available = stream_->sd().frames_done();
  const auto oldest =
      std::max(0LL, available - static_cast<long long>(activity_.size()));
  const auto begin = std::max(oldest, word.start / activity_hop);
  const auto end =
      std::min(available, (word.end + activity_hop - 1) / activity_hop);
  std::array<unsigned, speaker_slots> votes{};
  for (auto frame = begin; frame < end; ++frame) {
    const unsigned mask = activity_[frame % activity_.size()];
    if ((mask & (mask - 1U)) != 0)
      word.flags |= AILO_SPEECH_TURN_OVERLAP;
    for (int speaker = 0; speaker < speaker_slots; ++speaker)
      votes[speaker] += (mask >> speaker) & 1U;
  }
  const auto winner = std::max_element(votes.begin(), votes.end());
  if (*winner && std::count(votes.begin(), votes.end(), *winner) == 1)
    word.speaker = static_cast<unsigned>(winner - votes.begin()) + 1U;
}

std::vector<SpeakerWord> Diarization::take_ready(bool finishing) {
  const auto covered = stream_->sd().frames_done() * activity_hop;
  std::vector<SpeakerWord> ready;
  while (!words_.empty() && (finishing || words_.front().end <= covered)) {
    auto &word = words_.front();
    if (!word.text.empty())
      attribute(word);
    ready.push_back(std::move(word));
    words_.pop_front();
  }
  return ready;
}

} // namespace ailo::speech
