/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/audio_playback.h"
#include "ailo_audio_capture_internal.h"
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

void ailo_audio_capture_stop(ailo_audio_capture *capture) { (void)capture; }
uint64_t ailo_audio_capture_epoch_ms(ailo_audio_capture *capture) {
  (void)capture;
  return 0;
}
void ailo_audio_capture_close(ailo_audio_capture *capture) { (void)capture; }

ailo_status ailo_audio_playback_open(ailo_audio_playback **out,
                                     ailo_error *error) {
  if (!out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Playback requires an output handle");
  *out = NULL;
  return ailo_error_set(error, AILO_UNSUPPORTED,
                        "PipeWire playback is unavailable on macOS. Use WAV.");
}

int ailo_audio_playback_write(void *user, const float *pcm, size_t frames) {
  (void)user;
  (void)pcm;
  (void)frames;
  return -1;
}

ailo_status ailo_audio_playback_drain(ailo_audio_playback *playback,
                                      ailo_error *error) {
  (void)playback;
  return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                        "Drain requires open playback");
}

void ailo_audio_playback_close(ailo_audio_playback *p) { (void)p; }
