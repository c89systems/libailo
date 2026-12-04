/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_SPEECH_H
#define AILO_SPEECH_H

#include "ailo/model.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AILO_SPEECH_SAMPLE_RATE 16000U
#define AILO_SPEECH_UTTERANCE_MAX_BYTES 4096U

typedef struct ailo_speech_model ailo_speech_model;
typedef struct ailo_speech_stream ailo_speech_stream;
typedef struct ailo_speech_punctuation ailo_speech_punctuation;

typedef enum ailo_speech_event {
  AILO_SPEECH_INTERIM,
  AILO_SPEECH_FINAL,
  /** Committed fragment within an open turn, emitted by the receiver API. */
  AILO_SPEECH_DELTA
} ailo_speech_event;

/** An interim replaces the previous preview of the current utterance. A
 * final commits it and starts a new utterance. Borrowed UTF-8 text is valid
 * during the call. Positive accepts, zero cancels, negative fails. */
typedef int (*ailo_speech_event_sink)(void *, ailo_speech_event, const char *,
                                      size_t);

typedef struct ailo_speech_model_config {
  /** A cache-aware Parakeet or Nemotron RNN-T GGUF. An empty source selects
   * the pinned Parakeet recognizer. */
  ailo_model_source source;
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
/** Opens a stream for a checkpoint with end-of-utterance tokens. Finals
 * occur at model endpoints, at finish, or once the preview reaches its
 * bounded size. Sink calls run synchronously on the push/finish thread. */
ailo_status ailo_speech_stream_open_events(ailo_speech_model *,
                                           const char *language,
                                           ailo_speech_event_sink, void *user,
                                           ailo_speech_stream **, ailo_error *);
/** Adds silence endpoints from a trusted 16 kHz Silero GGUF. At a sustained
 * pause the stream flushes pending text and resets the recognizer's utterance
 * state. Continue pushing PCM on the same stream. The recognizer may also
 * supply its own utterance boundaries. */
ailo_status ailo_speech_stream_open_events_with_vad(
    ailo_speech_model *, const char *language, const char *vad_path,
    ailo_speech_event_sink, void *user, ailo_speech_stream **, ailo_error *);

#define AILO_SPEECH_TURN_OVERLAP 1U
#define AILO_SPEECH_TURN_CONTIGUOUS 2U

typedef struct ailo_speech_turn_config {
  const char *language;
  const char *vad_path;         /* NULL disables silence endpoints. */
  const char *diarization_path; /* NULL disables speaker attribution. */
  int diarization_threads;      /* 0 selects four CPU threads. */
} ailo_speech_turn_config;

/** Same lifetime and return rules as ailo_speech_event_sink. Speakers are
 * numbered from 1 within the stream. 0 means unknown or disabled. Flags can
 * include AILO_SPEECH_TURN_OVERLAP when multiple speakers were active. */
typedef int (*ailo_speech_turn_sink)(void *, ailo_speech_event,
                                     unsigned speaker, unsigned flags,
                                     const char *, size_t);

/** Enables speaker turns using a trusted 16 kHz Nemotron diarization GGUF.
 * Recognition and CPU attribution share one PCM stream. Changes in speaker
 * can commit turns even without a pause. Pass a zero-initialized config for
 * ordinary unlabeled events. Checkpoints without native endpoints can commit
 * at the text limit or on finish. */
ailo_status ailo_speech_stream_open_turns(ailo_speech_model *,
                                          const ailo_speech_turn_config *,
                                          ailo_speech_turn_sink, void *,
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

/** Opens locally prepared Horizon Labs punctuation MNN and vocabulary GGUF
 * files. The caller supplies trusted files built from the same weights. */
ailo_status ailo_speech_punctuation_open(const char *model_path,
                                         const char *vocab_path,
                                         ailo_speech_punctuation **,
                                         ailo_error *);
/** Adds punctuation and casing to one unpunctuated UTF-8 utterance of up
 * to AILO_SPEECH_UTTERANCE_MAX_BYTES bytes. Output is borrowed during the
 * sink call. One caller may operate on a handle at a time. */
ailo_status ailo_speech_punctuation_apply(ailo_speech_punctuation *,
                                          const char *, size_t,
                                          ailo_output_sink, void *,
                                          ailo_error *);
void ailo_speech_punctuation_close(ailo_speech_punctuation *);

/** Owned handles. Methods share the contracts above. Treat each shell and
 * its state as read-only and do not copy it. */
struct ailo_speech_model {
  void *state;
  ailo_backend_policy (*backend)(const ailo_speech_model *);
  void (*close)(ailo_speech_model *);
};
struct ailo_speech_stream {
  void *state;
  ailo_status (*push)(ailo_speech_stream *, const float *, size_t,
                      ailo_error *);
  ailo_status (*finish)(ailo_speech_stream *, ailo_error *);
  void (*close)(ailo_speech_stream *);
};
struct ailo_speech_punctuation {
  void *state;
  ailo_status (*apply)(ailo_speech_punctuation *, const char *, size_t,
                       ailo_output_sink, void *, ailo_error *);
  void (*close)(ailo_speech_punctuation *);
};

#ifdef __cplusplus
}
#endif
#endif
