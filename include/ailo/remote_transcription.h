/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_REMOTE_TRANSCRIPTION_H
#define AILO_REMOTE_TRANSCRIPTION_H
#include "ailo/transcription.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ailo_remote_transcription_config {
  const char *url;          /* Full wss:// URL for the Listen endpoint. */
  const char *bearer_token; /* Required opaque API key or access token. */
  const char *ca_file;      /* NULL uses the TLS provider's default trust. */
  ailo_speech_input input;  /* Zero accepts caller-supplied mono float PCM. */
  unsigned timeout_ms; /* Zero uses 5 minutes for startup and 30 s for I/O. */
} ailo_remote_transcription_config;

typedef struct ailo_remote_transcription ailo_remote_transcription;
/* One active remote session. Methods run on the calling thread and invoke
 * the sink synchronously. Overlapping calls return AILO_BUSY. Join calls
 * before destroy. Treat the owned shell as read-only. */
struct ailo_remote_transcription {
  void *state;
  ailo_status (*push)(ailo_remote_transcription *, const float *, size_t,
                      ailo_error *);
  ailo_status (*poll)(ailo_remote_transcription *, unsigned, ailo_error *);
  ailo_status (*finish)(ailo_remote_transcription *, ailo_error *);
  void (*destroy)(ailo_remote_transcription *);
};

/* Authenticate over verified TLS and wait for server Metadata before
 * opening capture. Config strings are borrowed during construction. The sink
 * and its user state remain valid through finish or destroy. */
ailo_status
ailo_remote_transcription_new(const ailo_remote_transcription_config *,
                              ailo_transcription_sink, void *,
                              ailo_remote_transcription **, ailo_error *);
/* Encode 16 kHz mono samples in [-1, 1] and deliver ready events. PCM input
 * only. Call poll during pauses in production to receive events and keep
 * the session alive. */
ailo_status ailo_remote_transcription_push(ailo_remote_transcription *,
                                           const float *, size_t, ailo_error *);
/* Receive events and, for mic or mix, capture and send a chunk. A timeout
 * with no progress returns AILO_OK. Zero polls without waiting for input.
 * The transport's I/O timeout still applies to an active send. */
ailo_status ailo_remote_transcription_poll(ailo_remote_transcription *,
                                           unsigned timeout_ms, ailo_error *);
/* Send remaining audio, flush the remote turn and finish its close handshake.
 */
ailo_status ailo_remote_transcription_finish(ailo_remote_transcription *,
                                             ailo_error *);
/* Discard pending audio and disconnect. NULL is accepted. */
void ailo_remote_transcription_destroy(ailo_remote_transcription *);
/* Decode a WAV, MP3 or FLAC file on the caller's thread and upload it
 * incrementally. The sink receives events as they arrive, including during
 * upload. Config must select PCM. */
ailo_status
ailo_remote_transcription_file(const ailo_remote_transcription_config *,
                               const char *path, ailo_transcription_sink,
                               void *, ailo_error *);

#ifdef __cplusplus
}
#endif
#endif
