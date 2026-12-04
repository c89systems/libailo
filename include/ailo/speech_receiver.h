/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_SPEECH_RECEIVER_H
#define AILO_SPEECH_RECEIVER_H
#include "ailo/artifact.h"
#include "ailo/speech.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ailo_speech_input {
  AILO_SPEECH_INPUT_PCM = 0,
  AILO_SPEECH_INPUT_MICROPHONE,
  AILO_SPEECH_INPUT_PLAYBACK
} ailo_speech_input;

typedef struct ailo_speech_receiver_config {
  ailo_speech_input input;
  ailo_backend_policy backend;
  int threads;
  int diarization_threads;
  const char *language;
  ailo_bool enable_vad;
  ailo_bool enable_diarization;
  ailo_bool enable_punctuation;
  /** Use local or cached files only for every enabled source when set. */
  ailo_bool offline;
  const char *cache_root; /**< Default for sources without their own root. */
  ailo_artifact_progress
      progress; /**< Default for sources without a callback. */
  void *progress_user_data;
  /** NULL selects pinned default weights for these three components. */
  const ailo_artifact_source *recognizer;
  const ailo_artifact_source *vad;
  const ailo_artifact_source *diarization;
  /** Supply both sources when enabling the punctuation formatter. */
  const ailo_artifact_source *punctuation_model;      /**< MNN model. */
  const ailo_artifact_source *punctuation_vocabulary; /**< GGUF vocabulary. */
} ailo_speech_receiver_config;

typedef enum ailo_speech_clock {
  AILO_SPEECH_CLOCK_UNKNOWN = 0,
  AILO_SPEECH_CLOCK_AUDIO,
  AILO_SPEECH_CLOCK_UNIX
} ailo_speech_clock;

typedef struct ailo_speech_timestamp {
  ailo_u64 milliseconds;
  ailo_speech_clock clock;
} ailo_speech_timestamp;

typedef struct ailo_speech_fragment {
  ailo_speech_event event;
  unsigned speaker, flags;
  const char *text;
  size_t size;
  ailo_speech_timestamp timestamp;
} ailo_speech_fragment;

/* The fragment and text are borrowed during the callback. Text timestamps
 * locate the first audio represented by the fragment, in milliseconds on the
 * input timeline. PCM starts at zero; PipeWire reports Unix time. */
typedef int (*ailo_speech_fragment_sink)(void *, const ailo_speech_fragment *);

typedef struct ailo_speech_receiver ailo_speech_receiver;
/** An allocated receiver for one transcription. Use push for caller PCM and
 * poll for PipeWire capture. Poll consumes one available chunk or returns OK
 * on timeout. Finish stops capture and flushes pending text. Destroy alone
 * discards pending text. Calls use the caller's thread; overlapping push,
 * poll and finish return BUSY. Join calls before destroy. Do not copy the
 * shell. */
struct ailo_speech_receiver {
  void *state;
  ailo_status (*push)(ailo_speech_receiver *, const float *, size_t,
                      ailo_error *);
  ailo_status (*poll)(ailo_speech_receiver *, unsigned timeout_ms,
                      ailo_error *);
  ailo_status (*finish)(ailo_speech_receiver *, ailo_error *);
  void (*destroy)(ailo_speech_receiver *);
};

/** Defaults enable silence endpoints with caller-supplied PCM. Set offline
 * to use local or cached assets only. */
ailo_speech_receiver_config ailo_speech_receiver_default_config(void);
/** Acquire enabled models synchronously through the shared cache, then open
 * the stream. Config and sources are borrowed only during new. The text sink
 * and its user state must remain valid until destroy. DELTA appends committed
 * text during a turn. FINAL appends its remaining text and closes the turn;
 * a boundary with no remaining text has size zero. Join nonempty fragments
 * with spaces unless AILO_SPEECH_TURN_CONTIGUOUS is set. A zero-byte DELTA
 * reports changed speaker metadata independently of text. Punctuation holds
 * a short right context before committing text.
 * A stream failure or sink rejection ends the receiver. */
ailo_status ailo_speech_receiver_new(const ailo_speech_receiver_config *,
                                     ailo_speech_turn_sink, void *,
                                     ailo_speech_receiver **, ailo_error *);
/* Same receiver and lifetime as ailo_speech_receiver_new, with timing. */
ailo_status ailo_speech_receiver_new_timed(const ailo_speech_receiver_config *,
                                           ailo_speech_fragment_sink, void *,
                                           ailo_speech_receiver **,
                                           ailo_error *);
/* Decode a WAV, MP3 or FLAC file incrementally into a timed PCM receiver.
 * Config must select PCM. Calls the sink on the caller's thread, and closes
 * the file and receiver before returning. */
ailo_status ailo_speech_transcribe_file(const ailo_speech_receiver_config *,
                                        const char *path,
                                        ailo_speech_fragment_sink, void *,
                                        ailo_error *);
ailo_status ailo_speech_receiver_push(ailo_speech_receiver *, const float *,
                                      size_t, ailo_error *);
ailo_status ailo_speech_receiver_poll(ailo_speech_receiver *,
                                      unsigned timeout_ms, ailo_error *);
ailo_status ailo_speech_receiver_finish(ailo_speech_receiver *, ailo_error *);
void ailo_speech_receiver_destroy(ailo_speech_receiver *);

#ifdef __cplusplus
}
#endif
#endif
