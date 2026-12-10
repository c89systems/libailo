/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_SERVER_TRANSCRIPT_HPP
#define AILO_SERVER_TRANSCRIPT_HPP

#include "ailo/speech_receiver.h"
#include "ailo_wire_json_internal.hpp"

#include <cstdio>
#include <memory>
#include <optional>
#include <string_view>

namespace ailo::server {
enum class transcript_format { json, srt, text };

class transcript {
public:
  transcript(FILE *, transcript_format, bool speakers);
  void append(const ailo_speech_fragment &);
  void finish();

private:
  void write(std::string_view);
  void flush();
  void json_event(const ailo_speech_fragment &, uint64_t);
  void words(std::string_view, bool space, uint64_t);
  void word(std::string_view, bool space, uint64_t);
  void begin(uint64_t);
  void emit(uint64_t boundary);

  FILE *output;
  transcript_format format;
  bool speakers;
  unsigned speaker = 0, attribution = 0;
  unsigned columns = 0, lines = 1;
  bool has_word = false;
  bool unix_clock = false;
  uint64_t first_ms = 0, last_ms = 0, previous_end = 0;
  uint64_t sequence = 0, turn = 1;
  std::optional<uint64_t> origin;
  std::string cue;
  std::unique_ptr<client::wire_json> json;
};
} // namespace ailo::server
#endif
