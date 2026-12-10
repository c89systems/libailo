/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_integer_bridge.hpp"
#include "transcript.hpp"

#include <cstdlib>
#include <stdexcept>

using namespace ailo::server;

namespace {
void check(bool passed, const char *description) {
  if (!passed)
    throw std::runtime_error(description);
}

struct stream {
  char *data = nullptr;
  size_t size = 0;
  FILE *fp = open_memstream(&data, &size);
  ~stream() {
    if (fp)
      std::fclose(fp);
    std::free(data);
  }
  std::string_view view() const { return {data, size}; }
};

void append(transcript &out, std::string_view words, uint64_t ms,
            unsigned speaker, unsigned flags = 0, bool final = false,
            ailo_speech_clock clock = AILO_SPEECH_CLOCK_AUDIO) {
  out.append({final ? AILO_SPEECH_FINAL : AILO_SPEECH_DELTA,
              speaker,
              flags,
              words.data(),
              words.size(),
              {ailo::detail::from_unsigned(ms), clock}});
}

void json() {
  stream sink;
  check(sink.fp, "open JSON sink");
  transcript out(sink.fp, transcript_format::json, true);
  append(out, "He said \"hello\"", 40, 1);
  check(sink.view().find("He said \\\"hello\\\"") != sink.view().npos,
        "JSON delta is escaped and delivered before finish");
  append(out, "!", 60, 1, AILO_SPEECH_TURN_CONTIGUOUS, true);
  append(out, "Goodbye.", 100, 2, AILO_SPEECH_TURN_OVERLAP, true);
  out.finish();
  const auto json = sink.view();
  check(json.front() == '[' && json.substr(json.size() - 2) == "]\n" &&
            json.find(R"("timestamp_ms":40)") != json.npos &&
            json.find(R"("speaker_label":"P2")") != json.npos &&
            json.find(R"("join_previous":true)") != json.npos &&
            json.find(R"("turn_id":2)") != json.npos,
        "JSON preserves event timing, speakers, turn IDs and continuation");
}

void text() {
  stream sink;
  check(sink.fp, "open text sink");
  transcript out(sink.fp, transcript_format::text, true);
  append(out, "Dr. Grace said hello", 1735689600100, 1, 0, false,
         AILO_SPEECH_CLOCK_UNIX);
  append(out, ".", 1735689600200, 1, AILO_SPEECH_TURN_CONTIGUOUS, false,
         AILO_SPEECH_CLOCK_UNIX);
  append(out, "Good evening!", 1735689600300, 1, 0, false,
         AILO_SPEECH_CLOCK_UNIX);
  append(out, "Thanks", 1735689600520, 2, AILO_SPEECH_TURN_OVERLAP, true,
         AILO_SPEECH_CLOCK_UNIX);
  out.finish();
  check(sink.view() == "[2025-01-01T00:00:00.100Z] [P1] Dr. Grace said hello.\n"
                       "[2025-01-01T00:00:00.300Z] [P1] Good evening!\n"
                       "[2025-01-01T00:00:00.520Z] [P2] [Overlap] Thanks\n",
        "Text uses sentence timing and speaker changes without losing words");
}

void srt() {
  stream sink;
  check(sink.fp, "open SRT sink");
  transcript out(sink.fp, transcript_format::srt, false);
  const std::string row(42, 'a');
  append(out, row + ' ' + row + " one", 1000, 0);
  append(out, "two.", 2000, 0, 0, true);
  out.finish();
  const auto actual = sink.view();
  check(
      actual.rfind("1\n00:00:01,000 --> 00:00:05,000\n", 0) == 0 &&
          actual.find(row + '\n' + row + "\n\n") != actual.npos &&
          actual.find("\n2\n00:00:05,000 --> ") != actual.npos &&
          actual.find("one two.\n\n") != actual.npos,
      "SRT uses bounded lines, numbered nonoverlapping cues and complete text");
}
} // namespace

int main() {
  try {
    json();
    text();
    srt();
    return 0;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
