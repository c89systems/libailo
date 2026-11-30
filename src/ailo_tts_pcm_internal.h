/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_TTS_PCM_INTERNAL_H
#define AILO_TTS_PCM_INTERNAL_H
#include "ailo/base.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AILO_TTS_WAV_HEADER_BYTES 44U

ailo_i16 ailo_tts_pcm16(float sample);
void ailo_tts_pcm16_store(unsigned char *, ailo_i16);
/* UINT_MAX marks an unknown stream length in both RIFF fields. */
void ailo_tts_wav_header(unsigned char *, ailo_u32 bytes);

#ifdef __cplusplus
}
#endif
#endif
