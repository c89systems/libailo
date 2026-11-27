/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_AUDIO_PLAYBACK_H
#define AILO_AUDIO_PLAYBACK_H

#include "ailo/tts.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ailo_audio_playback ailo_audio_playback;

/** Opens a mono 24 kHz float stream on the default PipeWire output. */
ailo_status ailo_audio_playback_open(ailo_audio_playback **, ailo_error *);
/** TTS sink. Sleeps when the fixed PCM queue is full. */
int ailo_audio_playback_write(void *, const float *, size_t);
/** Plays queued samples through the device, then seals the handle. */
ailo_status ailo_audio_playback_drain(ailo_audio_playback *, ailo_error *);
/** Closes the output immediately. */
void ailo_audio_playback_close(ailo_audio_playback *);

#ifdef __cplusplus
}
#endif
#endif
