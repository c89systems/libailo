/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_AUDIO_CAPTURE_INTERNAL_H
#define AILO_AUDIO_CAPTURE_INTERNAL_H
#include "ailo/audio_capture.h"
#include <stdint.h>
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
