/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_AUDIO_CAPTURE_H
#define AILO_AUDIO_CAPTURE_H

#include "ailo/speech.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ailo_audio_capture ailo_audio_capture;

/** Connects to the current PipeWire session's default input. The session
 * must allow microphone access. Capture runs until close. Platforms without
 * live capture return AILO_UNSUPPORTED. */
ailo_status ailo_audio_capture_open(ailo_audio_capture **, ailo_error *);
/** Captures the monitor of the PipeWire session's default playback sink.
 * Platforms without live capture return AILO_UNSUPPORTED. */
ailo_status ailo_audio_capture_open_playback(ailo_audio_capture **,
                                             ailo_error *);
/** Reads mono float PCM at AILO_SPEECH_SAMPLE_RATE. Captured peaks are
 * clamped to [-1, 1] and non-finite samples are replaced with silence.
 * Timeout is in milliseconds. Zero polls. A timeout returns OK with zero
 * frames. An overrun or disconnect returns IO_FAILED. One caller may read
 * at a time. */
ailo_status ailo_audio_capture_read(ailo_audio_capture *, float *,
                                    size_t capacity, size_t *frames,
                                    unsigned int timeout_ms, ailo_error *);
/** Close after all read calls have returned. NULL is accepted. */
void ailo_audio_capture_close(ailo_audio_capture *);

/** Owned handle with the same contracts as the free functions. Treat the
 * shell and its state as read-only and do not copy it. */
struct ailo_audio_capture {
  void *state;
  ailo_status (*read)(ailo_audio_capture *, float *, size_t, size_t *,
                      unsigned int, ailo_error *);
  void (*close)(ailo_audio_capture *);
};

#ifdef __cplusplus
}
#endif
#endif
