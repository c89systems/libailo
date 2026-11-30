/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_TTS_H
#define AILO_TTS_H

#include "ailo/artifact.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AILO_TTS_SAMPLE_RATE 24000U

typedef struct ailo_tts_model ailo_tts_model;
typedef struct ailo_tts_stream ailo_tts_stream;

/** With no file source, select the pinned Kokoro-82M model and af_heart.
 * Other speakers can be selected from a supplied .tmod. Keep local files
 * unchanged until the model closes. Close its streams first. */
typedef struct ailo_tts_model_config {
  ailo_artifact_source source;
  /** NULL selects af_heart. */
  const char *speaker;
  /** Zero selects four CPU threads. */
  int threads;
} ailo_tts_model_config;

/** Borrowed 24 kHz mono float PCM. Positive accepts the chunk, zero
 * cancels, and negative reports sink failure. */
typedef int (*ailo_tts_pcm_sink)(void *, const float *, size_t);

/** Acquire a supplied .tmod or prepare the default model from cached upstream
 * assets. Downloads are enabled by default. Set source.offline to use cached
 * files. Free the resulting path with ailo_string_free. */
ailo_status ailo_tts_model_acquire(const ailo_tts_model_config *, char **,
                                   ailo_error *);
/** Acquire and open the model for synthesis. */
ailo_status ailo_tts_model_open(const ailo_tts_model_config *,
                                ailo_tts_model **, ailo_error *);
void ailo_tts_model_close(ailo_tts_model *);

typedef struct ailo_tts_stream_config {
  /* Playback-independent speaking rate. Zero selects 1.0. Valid range is
   * 0.25 to 4.0. The output sample rate stays at 24 kHz. */
  float speed;
} ailo_tts_stream_config;

/** One model turn. Operations on one stream are serial. Sink calls occur
 * synchronously on the push/finish thread. The sink may use a bounded queue
 * to hand audio to a separate playback thread. It must not re-enter the
 * same stream. NULL config selects the defaults. */
ailo_status ailo_tts_stream_open(const ailo_tts_model *,
                                 const ailo_tts_stream_config *,
                                 ailo_tts_pcm_sink, void *, ailo_tts_stream **,
                                 ailo_error *);
/** Supply UTF-8 in any fragmentation, excluding embedded NUL bytes. Vox
 * commits at sentence boundaries and emits append-only PCM. An unfinished
 * suffix longer than 8 KiB is rejected. Closing discards pending text. */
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

/** Owned handles. Methods share the contracts above. Treat each shell and
 * its state as read-only and do not copy it. */
struct ailo_tts_model {
  void *state;
  void (*close)(ailo_tts_model *);
};
struct ailo_tts_stream {
  void *state;
  ailo_status (*push)(ailo_tts_stream *, const char *, size_t, ailo_error *);
  ailo_status (*finish)(ailo_tts_stream *, ailo_error *);
  void (*close)(ailo_tts_stream *);
};
struct ailo_tts_wav {
  void *state;
  /** Use ailo_tts_wav_write directly when passing a PCM sink callback. */
  int (*write)(ailo_tts_wav *, const float *, size_t);
  ailo_status (*close)(ailo_tts_wav *, ailo_error *);
};

#ifdef __cplusplus
}
#endif

#endif
