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

/** Trusted local Kokoro .tmod with English lexicons and an embedded voice.
 * Keep the file unchanged until the model closes. Close its streams first. */
typedef struct ailo_tts_model_config {
  const char *model_path;
  /** NULL selects af_heart. */
  const char *speaker;
  /** Zero selects four CPU threads. */
  int threads;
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

#ifdef __cplusplus
}
#endif

#endif
