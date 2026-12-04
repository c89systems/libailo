/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_AUDIO_WS_INTERNAL_HPP
#define AILO_AUDIO_WS_INTERNAL_HPP
#include <string_view>

namespace ailo::audio_ws {
// A host can interrupt an earlier Speak as soon as it accepts a complete
// Clear or Close. Use the same command grammar as the session.
enum class interrupt { none, clear, close };
interrupt parse_interrupt(std::string_view) noexcept;
bool supports_speak_query(std::string_view, std::string_view model) noexcept;
} // namespace ailo::audio_ws
#endif
