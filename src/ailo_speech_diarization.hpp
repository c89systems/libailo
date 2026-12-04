/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#pragma once

#include "backend.hpp"
#include "diar_pcm_stream.hpp"
#include "transcription.hpp"

#include <array>
#include <deque>
#include <memory>

namespace ailo::speech {

struct SpeakerWord {
  std::string text;
  long long start = 0;
  long long end = 0;
  unsigned speaker = 0;
  unsigned flags = 0;
  bool joined = false;
};

struct TimedSpeechPiece {
  pk::Word word;
  bool joined;
};

std::vector<TimedSpeechPiece>
group_speech_tokens(const std::vector<pk::TokenInfo> &,
                    const std::vector<std::string> &, bool first_joined);

class Diarization {
public:
  Diarization(const char *path, int threads,
              const pk::ParakeetConfig &recognizer);
  void observe(const float *, int count, bool finishing);
  void decode(const std::vector<pk::TokenInfo> &, int frames);
  void boundary();
  void start_encoder(long long next_sample);
  std::vector<SpeakerWord> take_ready(bool finishing);

private:
  void group(bool flush);
  void attribute(SpeakerWord &) const;

  pk::Backend backend_;
  pk::ModelLoader model_;
  std::unique_ptr<pk::DiarPcmStream> stream_;
  // Activity of eight speakers in 10 ms frames. Keep enough history for the
  // longest encoder window accepted by the speech facade.
  std::array<unsigned char, 6400> activity_{};
  const std::vector<std::string> &pieces_;
  const long long stride_;
  long long decoded_sample_ = 0;
  long long word_origin_ = 0;
  bool open_joined_ = false;
  std::vector<pk::TokenInfo> open_word_;
  std::deque<SpeakerWord> words_;
};

} // namespace ailo::speech
