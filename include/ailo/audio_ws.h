/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_AUDIO_WS_H
#define AILO_AUDIO_WS_H
#include "ailo/transcription.h"
#include "ailo/tts.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AILO_SPEAK_WS_PATH "/v1/speak"
#define AILO_LISTEN_WS_PATH "/v1/listen"
#define AILO_AUDIO_WS_MAX_TEXT_BYTES 16384U
#define AILO_AUDIO_WS_MAX_EVENT_BYTES                                          \
  (6U * AILO_SPEECH_UTTERANCE_MAX_BYTES + 256U)

typedef enum ailo_audio_ws_kind {
  AILO_AUDIO_WS_TEXT = 0,
  AILO_AUDIO_WS_BINARY
} ailo_audio_ws_kind;

/* The embedding transport owns the upgrade, authentication and framing.
 * The callbacks consume one whole bounded message or request normal WS
 * closure. Positive accepts, zero cancels, negative fails. The callbacks
 * run synchronously and must not throw or retain borrowed bytes. */
typedef struct ailo_audio_ws_transport {
  void *user;
  int (*send)(void *, ailo_audio_ws_kind, const void *, size_t);
  int (*close)(void *);
} ailo_audio_ws_transport;

typedef struct ailo_speak_ws_config {
  const ailo_tts_model *model; /* Must outlive the session. */
  const char *model_name;      /* NULL advertises kokoro. */
  ailo_tts_stream_config stream;
} ailo_speak_ws_config;

typedef struct ailo_audio_ws ailo_audio_ws;
/* One upgraded connection. Receive takes a complete text or binary
 * message. Concurrent or reentrant receives return AILO_BUSY. Interrupt
 * can run concurrently with receive. Join both calls before destroy.
 * Do not copy the shell. */
struct ailo_audio_ws {
  void *state;
  ailo_status (*receive)(ailo_audio_ws *, ailo_audio_ws_kind, const void *,
                         size_t, ailo_error *);
  void (*interrupt)(ailo_audio_ws *);
  void (*destroy)(ailo_audio_ws *);
};

/* Use after upgrade on the inference worker. Both constructors send
 * initial metadata. Configs are borrowed for setup. Transport callbacks
 * and their user state remain valid through the last receive call. */
ailo_status ailo_speak_ws_new(const ailo_speak_ws_config *,
                              const ailo_audio_ws_transport *, ailo_audio_ws **,
                              ailo_error *);
ailo_status ailo_listen_ws_new(const ailo_speech_receiver_config *,
                               const ailo_audio_ws_transport *,
                               ailo_audio_ws **, ailo_error *);

/* Speak accepts Speak, Flush, Clear and Close. Audio is raw mono linear16
 * at 24 kHz. Listen accepts 20 ms raw mono Opus packets and the KeepAlive
 * and CloseStream controls. Its JSON messages report transcript deltas,
 * diarization changes and turn boundaries separately. */
ailo_status ailo_audio_ws_receive(ailo_audio_ws *, ailo_audio_ws_kind,
                                  const void *, size_t, ailo_error *);
/* Suppress subsequent sends and cancel active TTS. The host can use this
 * on disconnect or before dispatching an ordered Speak Clear/Close.
 * Clear reopens Speak for fresh input. Release a blocked send in the
 * embedding transport when interrupting. */
void ailo_audio_ws_interrupt(ailo_audio_ws *);
/* Discards uncommitted input. Does not send or close the transport. */
void ailo_audio_ws_destroy(ailo_audio_ws *);

#ifdef __cplusplus
}
#endif
#endif
