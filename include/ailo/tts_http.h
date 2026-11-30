/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_TTS_HTTP_H
#define AILO_TTS_HTTP_H
#include "ailo/handler.h"
#include "ailo/tts.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AILO_TTS_HTTP_PATH "/v1/audio/speech"

/* Resolve the requested API names to a loaded voice. Return NULL for an
 * unknown binding. Names are borrowed during the callback. The selected
 * model must outlive the request. The callback may run concurrently. */
typedef const ailo_tts_model *(*ailo_tts_voice_resolver)(void *, const char *,
                                                         const char *);

typedef struct ailo_tts_http_config {
  ailo_tts_voice_resolver resolve_voice;
  void *user;
} ailo_tts_http_config;

typedef struct ailo_tts_http_handler ailo_tts_http_handler;
/* Bind handle to POST AILO_TTS_HTTP_PATH. Responses stream encoded audio
 * or SSE to the supplied transport. The host owns authentication and HTTP
 * framing. Calls on one handler may overlap. Join them before destroy.
 * Treat the shell as read-only and keep the resolver's user state valid. */
struct ailo_tts_http_handler {
  void *state;
  ailo_status (*handle)(ailo_tts_http_handler *, const ailo_http_request *,
                        const ailo_http_transport *, ailo_handler_info *,
                        ailo_error *);
  void (*destroy)(ailo_tts_http_handler *);
};

ailo_status ailo_tts_http_handler_new(const ailo_tts_http_config *,
                                      ailo_tts_http_handler **, ailo_error *);
ailo_status ailo_tts_http_handler_handle(ailo_tts_http_handler *,
                                         const ailo_http_request *,
                                         const ailo_http_transport *,
                                         ailo_handler_info *, ailo_error *);
void ailo_tts_http_handler_destroy(ailo_tts_http_handler *);

#ifdef __cplusplus
}
#endif
#endif
