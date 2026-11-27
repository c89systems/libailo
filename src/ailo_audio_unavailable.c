/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/audio_capture.h"
#include "ailo_error_internal.h"

ailo_status ailo_audio_capture_open(ailo_audio_capture **out,
                                    ailo_error *error) {
  if (!out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Capture requires an output handle");
  *out = NULL;
  return ailo_error_set(error, AILO_UNSUPPORTED,
                        "Live capture is unavailable on macOS. Use PCM input.");
}

ailo_status ailo_audio_capture_open_playback(ailo_audio_capture **out,
                                             ailo_error *error) {
  return ailo_audio_capture_open(out, error);
}

ailo_status ailo_audio_capture_read(ailo_audio_capture *capture, float *pcm,
                                    size_t capacity, size_t *frames,
                                    unsigned timeout_ms, ailo_error *error) {
  (void)capture;
  (void)pcm;
  (void)capacity;
  (void)timeout_ms;
  if (frames)
    *frames = 0;
  return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                        "Capture read requires an open handle");
}

void ailo_audio_capture_close(ailo_audio_capture *capture) { (void)capture; }
