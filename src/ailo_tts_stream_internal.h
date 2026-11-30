/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_TTS_STREAM_INTERNAL_H
#define AILO_TTS_STREAM_INTERNAL_H
#include "ailo/tts.h"
#ifdef __cplusplus
extern "C" {
#endif
/* May overlap a push or finish. The caller keeps the stream alive. */
void ailo_tts_stream_interrupt(ailo_tts_stream *);
#ifdef __cplusplus
}
#endif
#endif
