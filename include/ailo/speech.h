/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_SPEECH_H
#define AILO_SPEECH_H

#include "ailo/base.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AILO_SPEECH_SAMPLE_RATE 16000U

typedef struct ailo_speech_model ailo_speech_model;
typedef struct ailo_speech_stream ailo_speech_stream;

typedef struct ailo_speech_model_config {
  /** Local, trusted GGUF for a cache-aware Parakeet or Nemotron RNN-T model. */
  const char *local_path;
  /** AUTO selects CPU. Vulkan may run individual unsupported ops on CPU. */
  ailo_backend_policy backend;
  /** 0 selects two compute threads. */
  int threads;
} ailo_speech_model_config;

/** Loads model weights once. Streams retain the model until they close. */
ailo_status ailo_speech_model_open(const ailo_speech_model_config *,
                                   ailo_speech_model **, ailo_error *);
/** Returns the selected backend. NULL returns AILO_BACKEND_AUTO. */
ailo_backend_policy ailo_speech_model_backend(const ailo_speech_model *);
void ailo_speech_model_close(ailo_speech_model *);

/** NULL language uses the model default. For multilingual Nemotron use a
 * locale such as "en-US" or "sv-SE". The sink receives append-only UTF-8
 * deltas synchronously on the push/finish caller's thread. */
ailo_status ailo_speech_stream_open(ailo_speech_model *, const char *language,
                                    ailo_output_sink, void *user,
                                    ailo_speech_stream **, ailo_error *);
/** Mono normalized float PCM at 16 kHz. Input is borrowed for this call.
 * Call operations on one stream serially. Streams sharing a model serialize
 * compute. A sink must not call back into the same stream. */
ailo_status ailo_speech_stream_push(ailo_speech_stream *, const float *,
                                    size_t frames, ailo_error *);
/** Flushes pending audio. After finish, a runtime error, or rejection by
 * the sink, only close is valid. Closing alone discards pending audio. */
ailo_status ailo_speech_stream_finish(ailo_speech_stream *, ailo_error *);
void ailo_speech_stream_close(ailo_speech_stream *);

#ifdef __cplusplus
}
#endif
#endif
