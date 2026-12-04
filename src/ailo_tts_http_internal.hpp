/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_TTS_HTTP_INTERNAL_HPP
#define AILO_TTS_HTTP_INTERNAL_HPP
#include "ailo/tts_http.h"

namespace ailo::tts {
// Used by the standalone server to distinguish an unknown binding from a
// failure to load a known voice, after the HTTP handler validates the request.
using lazy_voice_resolver = ailo_status (*)(void *, const char *, const char *,
                                            const ailo_tts_model **,
                                            ailo_error *);
// The host can interrupt the borrowed stream until notified with NULL.
using stream_binding = void (*)(void *, ailo_tts_stream *);
ailo_status http_handler_new(lazy_voice_resolver, stream_binding, void *,
                             ailo_tts_http_handler **, ailo_error *);
} // namespace ailo::tts
#endif
