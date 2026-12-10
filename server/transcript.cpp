/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "transcript.hpp"
#include "ailo_integer_bridge.hpp"

#include <algorithm>
#include <cerrno>
#include <ctime>
#include <limits>
#include <system_error>

namespace ailo::server {
namespace {
constexpr unsigned caption_columns = 42;
constexpr std::string_view spaces = " \t\r\n";

std::string label(unsigned speaker, unsigned flags) {
  if (!speaker)
    return flags ? "[Overlap] " : "[Unknown speaker] ";
  return "[P" + std::to_string(speaker) + "] " + (flags ? "[Overlap] " : "");
}

std::string timecode(uint64_t ms, char separator) {
  char text[32];
  std::snprintf(text, sizeof(text), "%02llu:%02u:%02u%c%03u",
                static_cast<unsigned long long>(ms / 3600000),
                static_cast<unsigned>(ms / 60000 % 60),
                static_cast<unsigned>(ms / 1000 % 60), separator,
                static_cast<unsigned>(ms % 1000));
  return text;
}

std::string utc_time(uint64_t ms) {
  const auto seconds = static_cast<std::time_t>(ms / 1000);
  std::tm time{};
  char date[32], suffix[6];
  if (!gmtime_r(&seconds, &time) ||
      !std::strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%S", &time))
    return std::to_string(ms);
  std::snprintf(suffix, sizeof(suffix), ".%03uZ",
                static_cast<unsigned>(ms % 1000));
  return std::string(date) + suffix;
}

bool utf8_start(char byte) {
  return (static_cast<unsigned char>(byte) & 0xc0) != 0x80;
}

bool sentence_end(std::string_view text) {
  const auto end = text.find_last_not_of("\"')]");
  if (end == text.npos)
    return false;
  text = text.substr(0, end + 1);
  if (text.back() == '?' || text.back() == '!')
    return true;
  if (text.back() != '.') {
    const auto tail = text.substr(text.size() > 3 ? text.size() - 3 : 0);
    return tail == "。" || tail == "！" || tail == "？";
  }
  const auto word = text.substr(text.find_last_of(" \n") + 1);
  return word.size() > 2 && word != "Mr." && word != "Mrs." && word != "Ms." &&
         word != "Dr." && word != "e.g." && word != "i.e.";
}

[[noreturn]] void output_error() {
  throw std::system_error(errno ? errno : EIO, std::generic_category(),
                          "Cannot write transcript");
}
} // namespace

transcript::transcript(FILE *output, transcript_format format, bool speakers)
    : output(output), format(format), speakers(speakers) {
  if (format == transcript_format::json) {
    json = std::make_unique<client::wire_json>(
        [this](const void *bytes, size_t size) {
          write({static_cast<const char *>(bytes), size});
        },
        std::numeric_limits<size_t>::max());
    json->array();
    flush();
  }
}

void transcript::write(std::string_view text) {
  if (!text.empty() &&
      std::fwrite(text.data(), 1, text.size(), output) != text.size())
    output_error();
}

void transcript::flush() {
  if (std::fflush(output) != 0)
    output_error();
}

void transcript::json_event(const ailo_speech_fragment &event, uint64_t ms) {
  auto &out = *json;
  out.object();
  out.key("type");
  out.string(event.event == AILO_SPEECH_FINAL ? "Final"
             : event.size                     ? "Transcript"
                                              : "Diarization");
  out.key("turn_id");
  out.number(turn);
  out.key("timestamp_ms");
  out.number(ms);
  out.key("timestamp_clock");
  out.string(unix_clock ? "unix" : "audio");
  if (speakers) {
    out.key("speaker");
    out.number(event.speaker);
    out.key("speaker_label");
    if (event.speaker)
      out.string("P" + std::to_string(event.speaker));
    else
      out.null();
    out.key("overlap");
    out.boolean((event.flags & AILO_SPEECH_TURN_OVERLAP) != 0);
  }
  if (event.size) {
    out.key("text");
    out.string(event.text, event.size);
    out.key("join_previous");
    out.boolean((event.flags & AILO_SPEECH_TURN_CONTIGUOUS) != 0);
  }
  out.end_object();
  write("\n");
  flush();
  if (event.event == AILO_SPEECH_FINAL)
    ++turn;
}

void transcript::begin(uint64_t ms) {
  first_ms = last_ms = ms;
  if (speakers)
    cue = label(speaker, attribution);
  columns = static_cast<unsigned>(cue.size());
}

void transcript::word(std::string_view text, bool space, uint64_t ms) {
  if (space && has_word &&
      (sentence_end(cue) ||
       (format == transcript_format::srt && ms > first_ms + 6000)))
    emit(ms);
  if (!has_word)
    begin(ms);
  if (format == transcript_format::text) {
    if (space && has_word)
      cue += ' ';
    cue += text;
    has_word = true;
    last_ms = ms;
    return;
  }
  while (!text.empty()) {
    auto separator = space && has_word && columns ? 1U : 0U;
    const auto count = static_cast<unsigned>(
        std::count_if(text.begin(), text.end(), utf8_start));
    if (columns == caption_columns ||
        (separator && count > caption_columns - columns - separator)) {
      if (lines == 2) {
        emit(ms);
        begin(ms);
      } else {
        cue += '\n';
        ++lines;
        columns = 0;
      }
      separator = 0;
      space = false;
    }
    if (separator) {
      cue += ' ';
      ++columns;
    }
    size_t bytes = 0;
    for (; bytes < text.size(); ++bytes)
      if (utf8_start(text[bytes])) {
        if (columns == caption_columns)
          break;
        ++columns;
      }
    cue.append(text.substr(0, bytes));
    text.remove_prefix(bytes);
    has_word = true;
    last_ms = ms;
  }
}

void transcript::words(std::string_view text, bool space, uint64_t ms) {
  size_t offset = 0;
  while (offset < text.size()) {
    const auto start = text.find_first_not_of(spaces, offset);
    if (start == text.npos)
      return;
    const auto end = text.find_first_of(spaces, start);
    word(text.substr(start, end - start), space || start != offset, ms);
    offset = end;
    space = true;
  }
}

void transcript::emit(uint64_t boundary) {
  if (!has_word)
    return;
  if (format == transcript_format::text) {
    write("[");
    write(unix_clock ? utc_time(first_ms) : timecode(first_ms, '.'));
    write("] ");
    write(cue);
    write("\n");
  } else {
    const uint64_t start = std::max(first_ms, previous_end);
    // The receiver timestamps the first audio of a fragment. A later cue or
    // terminal boundary can close this one. Shared timestamps and the last
    // fragment can lack an end, so estimate a short reading duration.
    const uint64_t chars = std::count_if(cue.begin(), cue.end(), utf8_start);
    const auto estimate = std::clamp<uint64_t>(chars * 50, 750, 4000);
    const auto end =
        boundary > std::max(start, last_ms)
            ? std::min(boundary, std::max(start + estimate, last_ms + 1))
            : std::max(start + estimate, last_ms + 300);
    write(std::to_string(++sequence) + "\n" + timecode(start, ',') + " --> " +
          timecode(end, ',') + "\n");
    write(cue);
    write("\n\n");
    previous_end = end;
  }
  flush();
  cue.clear();
  has_word = false;
  columns = 0;
  lines = 1;
}

void transcript::append(const ailo_speech_fragment &event) {
  auto ms = detail::to_native(event.timestamp.milliseconds);
  unix_clock = event.timestamp.clock == AILO_SPEECH_CLOCK_UNIX;
  if (json) {
    json_event(event, ms);
    return;
  }
  if (format == transcript_format::srt && unix_clock) {
    if (!origin)
      origin = ms;
    ms -= std::min(ms, *origin);
  }
  const auto flags = event.flags & AILO_SPEECH_TURN_OVERLAP;
  if (speakers && (event.speaker != speaker || flags != attribution)) {
    emit(ms);
    speaker = event.speaker;
    attribution = flags;
  }
  if (event.size)
    words({event.text, event.size},
          !(event.flags & AILO_SPEECH_TURN_CONTIGUOUS), ms);
  if (event.event == AILO_SPEECH_FINAL)
    emit(ms);
}

void transcript::finish() {
  if (json) {
    json->end_array();
    json->finish();
    write("\n");
  } else
    emit(last_ms);
  flush();
}
} // namespace ailo::server
