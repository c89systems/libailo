/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#pragma once
#include "ailo/speech.h"

#include <string_view>

namespace ailo::speech {
// Render a word-aligned range, using the surrounding input as model context.
ailo_status punctuate(ailo_speech_punctuation *, std::string_view, size_t begin,
                      size_t end, ailo_output_sink, void *, ailo_error *);
} // namespace ailo::speech
