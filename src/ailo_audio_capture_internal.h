/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_AUDIO_CAPTURE_INTERNAL_H
#define AILO_AUDIO_CAPTURE_INTERNAL_H
#include "ailo/audio_capture.h"
#include <stdint.h>

static inline double ailo_audio_capture_latency_ns(int64_t graph_delay,
                                                   uint32_t rate_num,
                                                   uint32_t rate_denom,
                                                   uint64_t buffered) {
  const double graph_ns =
      graph_delay > 0 && rate_denom
          ? (double)graph_delay * 1.0e9 * rate_num / rate_denom
          : 0.0;
  return graph_ns + (double)buffered * 1.0e9 / AILO_SPEECH_SAMPLE_RATE;
}

/* Translate the capture cycle to wall time and subtract graph/device delay.
 * Use a monotonic bracket no wider than the timestamp's millisecond unit. */
static inline uint64_t ailo_audio_frame_epoch_ms(uint64_t real_ns,
                                                 uint64_t before_ns,
                                                 uint64_t after_ns,
                                                 uint64_t cycle_ns,
                                                 double latency_ns) {
  if (after_ns < before_ns || after_ns - before_ns > 1000000)
    return 0;
  const uint64_t monotonic_ns = before_ns + (after_ns - before_ns) / 2;
  if (cycle_ns == 0)
    cycle_ns = monotonic_ns;
  const double epoch =
      (double)real_ns + ((double)cycle_ns - (double)monotonic_ns) - latency_ns;
  return epoch > 0 ? (uint64_t)(epoch / 1000000.0) : 0;
}

#ifdef __cplusplus
extern "C" {
#endif
/* Stop the producer while retaining queued PCM for nonblocking reads. The
 * receiver owner calls this after its last blocking read, before close. */
void ailo_audio_capture_stop(ailo_audio_capture *);
/* Unix time of the first frame accepted by the PipeWire producer. */
uint64_t ailo_audio_capture_epoch_ms(ailo_audio_capture *);
#ifdef __cplusplus
}
#endif
#endif
