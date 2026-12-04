/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * Encoder window scheduling derived from parakeet.cpp v0.6.1
 * (Copyright (c) 2026 the parakeet.cpp authors, MIT). */
#include "ailo/speech.h"
#include "ailo_error_internal.h"
#include "ailo_gpu_internal.hpp"
#include "ailo_model_defaults.hpp"
#include "ailo_speech_diarization.hpp"
#include "ailo_speech_text_internal.hpp"
#include "backend.hpp"
#include "ggml_graph.hpp"
#include "mel.hpp"
#include "model_loader.hpp"
#include "silero_vad.hpp"
#include "streaming.hpp"
#include "tokenizer.hpp"
#include "vad_segmenter.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct Model {
  Model(int threads, ggml_backend_dev_t device) : backend(threads, device) {}

  std::mutex compute;
  pk::Backend backend;
  // Its device buffers must be released before the backend.
  pk::ModelLoader loader;
};

pk::SegmenterOpts endpoint_options() {
  auto options = pk::default_segmenter_opts(pk::VadKind::kSilero);
  // Give the decoder and its semantic endpoint time to settle. Silero
  // supplies a fallback boundary after a sustained pause.
  options.min_pause_sec = 1.25;
  options.pad_sec = 0;
  return options;
}

class VoiceEndpoint {
public:
  explicit VoiceEndpoint(const char *path) {
    if (!backend.handle())
      throw std::runtime_error("Could not initialize the Silero CPU backend");
    const pk::BackendScope route(backend);
    std::string error;
    model = pk::SileroVad::load(path, &error);
    if (!model)
      throw std::runtime_error(error.empty() ? "Could not load Silero VAD"
                                             : error);
    stream = model->new_stream(AILO_SPEECH_SAMPLE_RATE);
    if (!stream.valid())
      throw std::runtime_error("Silero VAD must support 16 kHz");
  }

  bool observe(const float *pcm, size_t frames) {
    const pk::BackendScope route(backend);
    probabilities.clear();
    if (!stream.process_chunk(pcm, frames, &probabilities))
      throw std::runtime_error("Silero voice activity detection failed");
    events.clear();
    for (const auto probability : probabilities)
      tracker.push(probability, &events);
    return std::any_of(events.begin(), events.end(),
                       [](const auto &event) { return !event.start; });
  }

private:
  pk::Backend backend{1, nullptr};
  std::unique_ptr<pk::SileroVad> model;
  pk::SileroVad::Stream stream;
  pk::VadEventTracker tracker{endpoint_options()};
  std::vector<float> probabilities;
  std::vector<pk::VadEvent> events;
};

bool has_chunk_schedule(const pk::ParakeetConfig &config) {
  const auto &stream = config.streaming;
  return stream.present && stream.chunk_size.size() == 2 &&
         stream.shift_size == stream.chunk_size &&
         stream.pre_encode_cache_size.size() == 2 && stream.chunk_size[0] > 0 &&
         stream.chunk_size[0] <= 4096 && stream.chunk_size[1] > 0 &&
         stream.chunk_size[1] <= 4096 && stream.pre_encode_cache_size[0] == 0 &&
         stream.pre_encode_cache_size[1] >= 0 &&
         stream.pre_encode_cache_size[1] <= 4096;
}
} // namespace

struct speech_model_state {
  ailo_speech_model shell{this, ailo_speech_model_backend,
                          ailo_speech_model_close};
  std::shared_ptr<Model> model;
  ailo_backend_policy placement;

  speech_model_state(std::shared_ptr<Model> source, ailo_backend_policy backend)
      : model(std::move(source)), placement(backend) {}
};

struct speech_stream_state {
  ailo_speech_stream shell{this, ailo_speech_stream_push,
                           ailo_speech_stream_finish, ailo_speech_stream_close};

  speech_stream_state(std::shared_ptr<Model> source, const char *language,
                      ailo_output_sink output, ailo_speech_event_sink events,
                      void *user)
      : model(std::move(source)),
        recognizer(model->loader, language ? language : "", false),
        frontend(model->loader), sink(output), event_sink(events),
        sink_user(user), channels(frontend.n_mels()) {}

  void append(const std::vector<float> &frames, int columns);
  ailo_status append_utterance(const std::vector<int32_t> &,
                               const std::vector<uint64_t> &, ailo_error *);
  ailo_status cap_utterance(ailo_error *);
  ailo_status emit_tokens(const std::vector<int32_t> &,
                          const std::vector<pk::TokenInfo> &, ailo_error *);
  ailo_status publish(ailo_speech_event, size_t, ailo_error *);
  ailo_status publish_turns(ailo_error *);
  ailo_status decode(bool finishing, ailo_error *);
  ailo_status process(const float *, size_t, bool finishing, ailo_error *);

  std::shared_ptr<Model> model;
  pk::StreamingSession recognizer;
  pk::StreamingMel frontend;
  std::unique_ptr<VoiceEndpoint> endpoint;
  std::unique_ptr<ailo::speech::Diarization> diarization;
  ailo_output_sink sink;
  ailo_speech_event_sink event_sink;
  ailo_speech_turn_sink turn_sink = nullptr;
  void *sink_user;
  const int channels;
  // Feature-major window. Only the overlap and pending encoder chunk survive
  // an operation. Event mode also keeps the bounded current text preview.
  std::vector<float> mel;
  std::string utterance;
  // Byte offsets in the current bounded raw transcript, before punctuation.
  struct text_time {
    size_t byte;
    uint64_t sample;
  };
  std::vector<text_time> text_times;
  uint64_t sample_at(size_t byte) const;
  uint64_t decoded_sample = 0;
  bool timed_output = false;
  long long next_mel_sample = 0;
  unsigned speaker = 0;
  unsigned turn_flags = 0;
  int width = 0;
  int overlap = 0;
  bool first_chunk = true;
  bool first_text = true;
  bool ended = false;
};

uint64_t speech_stream_state::sample_at(size_t byte) const {
  const auto next = std::upper_bound(
      text_times.begin(), text_times.end(), byte,
      [](size_t offset, const text_time &mark) { return offset < mark.byte; });
  return next == text_times.begin() ? decoded_sample : (next - 1)->sample;
}

static ailo_status sink_status(int accepted, ailo_error *error) {
  if (accepted == 0)
    return ailo_error_set(error, AILO_CANCELLED, "Speech sink cancelled");
  if (accepted < 0)
    return ailo_error_set(error, AILO_SINK_FAILED, "Speech sink failed");
  return AILO_OK;
}

ailo_status speech_stream_state::publish(ailo_speech_event event, size_t length,
                                         ailo_error *error) {
  if (length == 0)
    return AILO_OK;
  const int accepted =
      turn_sink ? turn_sink(sink_user, event, speaker, turn_flags,
                            utterance.data(), length)
                : event_sink(sink_user, event, utterance.data(), length);
  const auto status = sink_status(accepted, error);
  if (event == AILO_SPEECH_FINAL) {
    size_t next = length;
    while (next < utterance.size() && utterance[next] == ' ')
      ++next;
    if (!text_times.empty()) {
      const auto cut =
          std::upper_bound(text_times.begin(), text_times.end(), next,
                           [](size_t offset, const text_time &mark) {
                             return offset < mark.byte;
                           });
      if (next == utterance.size()) {
        text_times.clear();
      } else {
        const auto first = cut == text_times.begin() ? cut : cut - 1;
        text_times.erase(text_times.begin(), first);
        for (auto &mark : text_times)
          mark.byte -= std::min(mark.byte, next);
      }
    }
    utterance.erase(0, next);
    if (utterance.empty())
      turn_flags = 0;
  }
  return status;
}

ailo_status
speech_stream_state::append_utterance(const std::vector<int32_t> &ids,
                                      const std::vector<uint64_t> &samples,
                                      ailo_error *error) {
  const auto &pieces = model->loader.config().tokenizer_pieces;
  if (!timed_output) {
    utterance += pk::detokenize(pieces, pk::strip_special_tokens(pieces, ids),
                                utterance.empty());
  } else {
    bool trim = utterance.empty();
    for (size_t i = 0; i < ids.size(); ++i) {
      const auto &piece = pieces[ids[i]];
      if (piece.empty() || (piece.front() == '<' && piece.back() == '>') ||
          (piece.front() == '[' && piece.back() == ']'))
        continue;
      const auto text = pk::detokenize(pieces, {ids[i]}, trim);
      trim = false;
      if (!text.empty()) {
        text_times.push_back({utterance.size(), samples[i]});
        utterance += text;
      }
    }
  }
  return cap_utterance(error);
}

ailo_status speech_stream_state::cap_utterance(ailo_error *error) {
  // Long stretches without a model endpoint still consume bounded memory.
  // Prefer a word boundary. For a single long word also preserve UTF-8.
  while (utterance.size() > AILO_SPEECH_UTTERANCE_MAX_BYTES) {
    size_t cut = utterance.rfind(' ', AILO_SPEECH_UTTERANCE_MAX_BYTES);
    if (cut == std::string::npos || cut == 0) {
      cut = AILO_SPEECH_UTTERANCE_MAX_BYTES;
      while ((static_cast<unsigned char>(utterance[cut]) & 0xc0) == 0x80)
        --cut;
      if (cut == 0)
        return ailo_error_set(error, AILO_MODEL_FAILED,
                              "Speech model produced invalid UTF-8");
    }
    const auto status = publish(AILO_SPEECH_FINAL, cut, error);
    if (status != AILO_OK)
      return status;
  }
  return AILO_OK;
}

ailo_status
speech_stream_state::emit_tokens(const std::vector<int32_t> &ids,
                                 const std::vector<pk::TokenInfo> &timed,
                                 ailo_error *error) {
  const auto &pieces = model->loader.config().tokenizer_pieces;
  if (!event_sink && !turn_sink) {
    const auto text = pk::detokenize(
        pieces, pk::strip_special_tokens(pieces, ids), first_text);
    if (text.empty())
      return AILO_OK;
    first_text = false;
    return sink_status(sink(sink_user, text.data(), text.size()), error);
  }
  std::vector<int32_t> pending;
  std::vector<uint64_t> samples;
  pending.reserve(ids.size());
  const auto &config = model->loader.config();
  const uint64_t stride =
      uint64_t(config.hop_length) * config.subsampling_factor;
  for (size_t i = 0; i < ids.size(); ++i) {
    const auto id = ids[i];
    // The upstream session resets decoder state for both EOU and backchannel
    // tokens. Consume these in order so text in the same chunk keeps its
    // original utterance instead of following the boundary.
    if (id < 0 || static_cast<size_t>(id) >= pieces.size())
      continue;
    if (pieces[id] != "<EOU>" && pieces[id] != "<EOB>") {
      pending.push_back(id);
      if (timed_output)
        samples.push_back(decoded_sample +
                          uint64_t(timed.at(i).frame) * stride);
      continue;
    }
    auto status = append_utterance(pending, samples, error);
    if (status == AILO_OK)
      status = publish(AILO_SPEECH_FINAL, utterance.size(), error);
    if (status != AILO_OK)
      return status;
    pending.clear();
    samples.clear();
  }
  if (pending.empty())
    return AILO_OK;
  const auto status = append_utterance(pending, samples, error);
  return status == AILO_OK
             ? publish(AILO_SPEECH_INTERIM, utterance.size(), error)
             : status;
}

ailo_status speech_stream_state::publish_turns(ailo_error *error) {
  bool changed = false;
  for (const auto &word : diarization->take_ready(ended)) {
    if (word.text.empty() || speaker != word.speaker) {
      const auto status = publish(AILO_SPEECH_FINAL, utterance.size(), error);
      if (status != AILO_OK)
        return status;
      changed = false;
    }
    if (word.text.empty())
      continue;
    speaker = word.speaker;
    turn_flags |= word.flags;
    if (!utterance.empty() && !word.joined)
      utterance += ' ';
    if (timed_output)
      text_times.push_back({utterance.size(), uint64_t(word.start)});
    utterance += word.text;
    const auto status = cap_utterance(error);
    if (status != AILO_OK)
      return status;
    changed = true;
  }
  return changed ? publish(AILO_SPEECH_INTERIM, utterance.size(), error)
                 : AILO_OK;
}

void speech_stream_state::append(const std::vector<float> &frames,
                                 int columns) {
  if (columns == 0)
    return;
  std::vector<float> next(static_cast<size_t>(channels) * (width + columns));
  for (int channel = 0; channel < channels; ++channel) {
    const size_t old_row = static_cast<size_t>(channel) * width;
    const size_t new_row = static_cast<size_t>(channel) * (width + columns);
    std::copy_n(mel.begin() + old_row, width, next.begin() + new_row);
    std::copy_n(frames.begin() + static_cast<size_t>(channel) * columns,
                columns, next.begin() + new_row + width);
  }
  mel.swap(next);
  width += columns;
  if (diarization || timed_output)
    next_mel_sample +=
        static_cast<long long>(columns) * model->loader.config().hop_length;
}

ailo_status speech_stream_state::decode(bool finishing, ailo_error *error) {
  while (width > overlap) {
    const int chunk =
        first_chunk ? recognizer.chunk_size_first() : recognizer.chunk_size();
    const int pending = width - overlap;
    // A chunk at the current audio boundary may be the final one. Wait for
    // one further mel frame so finish can keep its encoder tail exactly once.
    if (!finishing && pending <= chunk)
      break;
    const int used = overlap + std::min(pending, chunk);
    std::vector<float> window(static_cast<size_t>(channels) * used);
    for (int channel = 0; channel < channels; ++channel)
      std::copy_n(mel.begin() + static_cast<size_t>(channel) * width, used,
                  window.begin() + static_cast<size_t>(channel) * used);

    std::vector<int32_t> ids;
    std::vector<pk::TokenInfo> timed;
    int decoded_frames = 0;
    {
      std::lock_guard<std::mutex> lock(model->compute);
      const pk::BackendScope route(model->backend);
      ids = recognizer.feed_mel_chunk(
          window, used, finishing && used == width,
          diarization || timed_output ? &timed : nullptr,
          diarization || timed_output ? &decoded_frames : nullptr);
    }

    overlap = std::min(used, recognizer.pre_encode_cache_size());
    const int removed = used - overlap;
    const int remaining = width - removed;
    for (int channel = 0; channel < channels; ++channel)
      std::memmove(mel.data() + static_cast<size_t>(channel) * remaining,
                   mel.data() + static_cast<size_t>(channel) * width + removed,
                   sizeof(float) * remaining);
    mel.resize(static_cast<size_t>(remaining) * channels);
    width = remaining;
    first_chunk = false;

    if (diarization) {
      diarization->decode(timed, decoded_frames);
    } else {
      const auto status = emit_tokens(ids, timed, error);
      if (status != AILO_OK)
        return status;
    }
    if (timed_output) {
      const auto &config = model->loader.config();
      decoded_sample += uint64_t(decoded_frames) * config.hop_length *
                        config.subsampling_factor;
    }
  }
  if (diarization) {
    if (finishing)
      diarization->boundary();
    return publish_turns(error);
  }
  if (finishing && (event_sink || turn_sink))
    return publish(AILO_SPEECH_FINAL, utterance.size(), error);
  return AILO_OK;
}

ailo_status speech_stream_state::process(const float *pcm, size_t frames,
                                         bool finishing, ailo_error *error) {
  if (ended)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Speech stream ended");
  try {
    while (frames > 0) {
      // Limit frontend scratch independently of the caller's push size.
      const auto count = std::min<size_t>(frames, AILO_SPEECH_SAMPLE_RATE / 50);
      if (!std::all_of(pcm, pcm + count, [](float value) {
            return std::isfinite(value) && value >= -1.0f && value <= 1.0f;
          })) {
        ended = true;
        return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                              "Speech samples must be finite in [-1, 1]");
      }
      int columns = 0;
      const auto features =
          frontend.feed(pcm, static_cast<int>(count), columns);
      append(features, columns);
      if (diarization)
        diarization->observe(pcm, static_cast<int>(count), false);
      auto status = decode(false, error);
      if (status == AILO_OK && endpoint && endpoint->observe(pcm, count)) {
        // Flush the last encoder window and start the next utterance with
        // fresh acoustic and predictor caches. The PCM frontend stays open.
        status = decode(true, error);
        if (status == AILO_OK) {
          recognizer.reset();
          mel.clear();
          width = overlap = 0;
          first_chunk = true;
          decoded_sample = next_mel_sample;
          if (diarization)
            diarization->start_encoder(next_mel_sample);
        }
      }
      if (status != AILO_OK) {
        ended = true;
        return status;
      }
      pcm += count;
      frames -= count;
    }
    if (finishing) {
      ended = true;
      if (diarization)
        diarization->observe(nullptr, 0, true);
      int columns = 0;
      const auto tail = frontend.finalize(columns);
      append(tail, columns);
      return decode(true, error);
    }
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    ended = true;
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech stream allocation failed");
  } catch (const std::exception &exception) {
    ended = true;
    return ailo_error_set(error, AILO_MODEL_FAILED, exception.what());
  }
}

ailo_status ailo_speech_model_open(const ailo_speech_model_config *config,
                                   ailo_speech_model **out, ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!out || !config || config->backend < AILO_BACKEND_AUTO ||
      config->backend > AILO_BACKEND_VULKAN || config->threads < 0 ||
      config->threads > 256)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Invalid speech model path or configuration");
  try {
    ggml_backend_dev_t device = nullptr;
    if (config->backend == AILO_BACKEND_VULKAN) {
      for (const auto &candidate : ailo::client::gpu_devices())
        if (candidate.eligible) {
          device = candidate.device;
          break;
        }
      if (!device)
        return ailo_error_set(error, AILO_UNSUPPORTED,
                              "No eligible Vulkan speech device");
    }
    auto source = ailo::model::with_default(config->source,
                                            ailo::model::recognizer_default);
    char *path = nullptr;
    const auto acquired = ailo_model_acquire(&source, &path, error);
    if (acquired != AILO_OK)
      return acquired;
    const std::unique_ptr<char, decltype(&ailo_string_free)> resolved(
        path, ailo_string_free);
    auto model =
        std::make_shared<Model>(config->threads ? config->threads : 2, device);
    if (!model->backend.handle())
      return ailo_error_set(
          error, AILO_MODEL_FAILED,
          "Could not initialize the requested speech backend");
    if (!model->loader.load(path))
      return ailo_error_set(error, AILO_MODEL_FAILED,
                            "Could not load the Parakeet GGUF");
    const auto &metadata = model->loader.config();
    if (metadata.arch != "rnnt" || !has_chunk_schedule(metadata) ||
        metadata.sample_rate != AILO_SPEECH_SAMPLE_RATE ||
        metadata.normalize != "NA")
      return ailo_error_set(
          error, AILO_UNSUPPORTED,
          "Expected a cache-aware 16 kHz streaming RNN-T GGUF");
    if (!model->loader.realize_weights(model->backend.handle()))
      return ailo_error_set(error, AILO_MODEL_FAILED,
                            "Could not place Parakeet model weights");
    auto *state = new speech_model_state(
        std::move(model), device ? AILO_BACKEND_VULKAN : AILO_BACKEND_CPU);
    *out = &state->shell;
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech model allocation failed");
  } catch (const std::exception &exception) {
    return ailo_error_set(error, AILO_MODEL_FAILED, exception.what());
  }
}

ailo_backend_policy ailo_speech_model_backend(const ailo_speech_model *model) {
  return model
             ? static_cast<const speech_model_state *>(model->state)->placement
             : AILO_BACKEND_AUTO;
}

void ailo_speech_model_close(ailo_speech_model *model) {
  if (model)
    delete static_cast<speech_model_state *>(model->state);
}

static ailo_status open_stream(ailo_speech_model *model,
                               const ailo_speech_turn_config &config,
                               ailo_output_sink sink,
                               ailo_speech_event_sink event_sink,
                               ailo_speech_turn_sink turn_sink, void *user,
                               ailo_speech_stream **out, ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!model || (!sink && !event_sink && !turn_sink) || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech stream requires a model and a sink");
  try {
    const auto &source = static_cast<speech_model_state *>(model->state)->model;
    auto &state = *source;
    const auto &metadata = state.loader.config();
    const auto &prompt = metadata.prompt;
    const char *language = config.language;
    if (language && *language && prompt.present &&
        prompt.lang_to_index(language) < 0)
      return ailo_error_set(
          error, AILO_INVALID_ARGUMENT,
          "Speech model does not support the requested locale");
    if (event_sink && !config.vad_path && !config.diarization_path &&
        std::find(metadata.tokenizer_pieces.begin(),
                  metadata.tokenizer_pieces.end(),
                  "<EOU>") == metadata.tokenizer_pieces.end())
      return ailo_error_set(error, AILO_UNSUPPORTED,
                            "Speech events require an end-of-utterance model");
    std::unique_ptr<speech_stream_state> stream;
    {
      std::lock_guard<std::mutex> lock(state.compute);
      const pk::BackendScope route(state.backend);
      stream = std::make_unique<speech_stream_state>(source, language, sink,
                                                     event_sink, user);
    }
    stream->turn_sink = turn_sink;
    if (config.vad_path)
      stream->endpoint = std::make_unique<VoiceEndpoint>(config.vad_path);
    if (config.diarization_path)
      stream->diarization = std::make_unique<ailo::speech::Diarization>(
          config.diarization_path, config.diarization_threads, metadata);
    *out = &stream.release()->shell;
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech stream allocation failed");
  } catch (const std::exception &exception) {
    return ailo_error_set(error, AILO_MODEL_FAILED, exception.what());
  }
}

ailo_status ailo_speech_stream_open(ailo_speech_model *model,
                                    const char *language, ailo_output_sink sink,
                                    void *user, ailo_speech_stream **out,
                                    ailo_error *error) {
  return open_stream(model, {language, nullptr, nullptr, 0}, sink, nullptr,
                     nullptr, user, out, error);
}

ailo_status ailo_speech_stream_open_events(ailo_speech_model *model,
                                           const char *language,
                                           ailo_speech_event_sink sink,
                                           void *user, ailo_speech_stream **out,
                                           ailo_error *error) {
  return open_stream(model, {language, nullptr, nullptr, 0}, nullptr, sink,
                     nullptr, user, out, error);
}

ailo_status ailo_speech_stream_open_events_with_vad(
    ailo_speech_model *model, const char *language, const char *vad_path,
    ailo_speech_event_sink sink, void *user, ailo_speech_stream **out,
    ailo_error *error) {
  if (!vad_path || !*vad_path) {
    if (out)
      *out = nullptr;
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech events require a Silero VAD model path");
  }
  return open_stream(model, {language, vad_path, nullptr, 0}, nullptr, sink,
                     nullptr, user, out, error);
}

ailo_status ailo_speech_stream_open_turns(ailo_speech_model *model,
                                          const ailo_speech_turn_config *config,
                                          ailo_speech_turn_sink sink,
                                          void *user, ailo_speech_stream **out,
                                          ailo_error *error) {
  if (!config || (config->vad_path && !*config->vad_path) ||
      (config->diarization_path && !*config->diarization_path) ||
      config->diarization_threads < 0 || config->diarization_threads > 256) {
    if (out)
      *out = nullptr;
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech turns require valid stream options");
  }
  return open_stream(model, *config, nullptr, nullptr, sink, user, out, error);
}

void ailo_speech_stream_enable_timing(ailo_speech_stream *stream) {
  static_cast<speech_stream_state *>(stream->state)->timed_output = true;
}

uint64_t ailo_speech_stream_sample_at(const ailo_speech_stream *stream,
                                      size_t byte) {
  return static_cast<const speech_stream_state *>(stream->state)
      ->sample_at(byte);
}

ailo_status ailo_speech_stream_push(ailo_speech_stream *stream,
                                    const float *pcm, size_t frames,
                                    ailo_error *error) {
  ailo_error_clear(error);
  if (!stream || (!pcm && frames > 0))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech push requires a stream and valid PCM");
  return static_cast<speech_stream_state *>(stream->state)
      ->process(pcm, frames, false, error);
}
ailo_status ailo_speech_stream_finish(ailo_speech_stream *stream,
                                      ailo_error *error) {
  ailo_error_clear(error);
  if (!stream)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech finish requires a stream");
  return static_cast<speech_stream_state *>(stream->state)
      ->process(nullptr, 0, true, error);
}
void ailo_speech_stream_close(ailo_speech_stream *stream) {
  if (stream)
    delete static_cast<speech_stream_state *>(stream->state);
}
