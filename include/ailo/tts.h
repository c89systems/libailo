/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_TTS_H
#define AILO_TTS_H

#include "ailo/base.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AILO_TTS_SAMPLE_RATE 24000U

typedef struct ailo_tts_model ailo_tts_model;
typedef struct ailo_tts_stream ailo_tts_stream;

/** Trusted local VibeVoice Realtime 0.5B checkpoint, Qwen2 vocabulary-only
 * GGUF and matching preset voice GGUF. Files must remain unchanged until
 * the model closes. Close all streams before closing the model. */
typedef struct ailo_tts_model_config {
  const char *model_path;
  const char *vocab_path;
  const char *voice_path;
  /** Zero selects four CPU threads. */
  int threads;
  /** Zero selects the model's reference schedule of 20 steps. */
  int diffusion_steps;
  /** Zero selects 1.5; 1.0 runs without classifier-free guidance. */
  float guidance;
  /** Zero selects a fresh seed for each stream. */
  ailo_u32 seed;
} ailo_tts_model_config;

/** Borrowed 24 kHz mono float PCM. Positive accepts the chunk, zero
 * cancels, and negative reports sink failure. */
typedef int (*ailo_tts_pcm_sink)(void *, const float *, size_t);

ailo_status ailo_tts_model_open(const ailo_tts_model_config *,
                                ailo_tts_model **, ailo_error *);
void ailo_tts_model_close(ailo_tts_model *);

/** One model turn. Operations on one stream are serial. Sink calls occur
 * synchronously on the push/finish thread. The sink may use a bounded queue
 * to hand audio to a separate playback thread. It must not re-enter the
 * same stream. */
ailo_status ailo_tts_stream_open(const ailo_tts_model *, ailo_tts_pcm_sink,
                                 void *, ailo_tts_stream **, ailo_error *);
/** Supply UTF-8 in any fragmentation. Text and PCM committed to the model
 * are append-only. A short unresolved suffix may be retained for tokenization.
 * Closing alone discards pending text. */
ailo_status ailo_tts_stream_push(ailo_tts_stream *, const char *, size_t,
                                 ailo_error *);
/** Flush the last text and let the model complete speech. After finish,
 * cancellation by the sink or any runtime error, close the stream. */
ailo_status ailo_tts_stream_finish(ailo_tts_stream *, ailo_error *);
void ailo_tts_stream_close(ailo_tts_stream *);

typedef struct ailo_tts_wav ailo_tts_wav;

/** Opens a seekable 24 kHz mono PCM WAV. Samples are written incrementally
 * as signed 16-bit little endian. Close finalizes the header. */
ailo_status ailo_tts_wav_open(const char *, ailo_tts_wav **, ailo_error *);
int ailo_tts_wav_write(void *, const float *, size_t);
ailo_status ailo_tts_wav_close(ailo_tts_wav *, ailo_error *);

#ifdef __cplusplus
}
#endif

#endif
