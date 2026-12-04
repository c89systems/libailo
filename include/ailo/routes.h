/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_ROUTES_H
#define AILO_ROUTES_H
#include "ailo/audio_ws.h"
#include "ailo/roboflow.h"
#include "ailo/tts_http.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ailo_route {
  AILO_ROUTE_UNMATCHED = 0,
  AILO_ROUTE_OPENAI,
  AILO_ROUTE_SPEECH,
  AILO_ROUTE_ROBOFLOW,
  AILO_ROUTE_SPEAK,
  AILO_ROUTE_LISTEN
} ailo_route;

/* Find the handler for an origin-form target up to 16 KiB. Query text is
 * passed on to the selected handler. The audio routes match their exact
 * paths. The first path segment may encode either byte of v1 for OpenAI.
 * Roboflow owns its documented fixed paths and two-segment hosted routes
 * outside /v1. Each handler validates its own methods, query and body. */
ailo_route ailo_route_for_target(const char *);

/* Borrowed handlers and upgrade configurations for one call. Leave fields
 * NULL to let the embedding router own those paths. The selected handler's
 * concurrency and lifetime contracts apply. */
typedef struct ailo_routes {
  ailo_handler *openai;
  ailo_tts_http_handler *speech;
  ailo_roboflow_handler *roboflow;
  const ailo_speak_ws_config *speak;
  const ailo_speech_receiver_config *listen;
} ailo_routes;

/* Dispatch a bounded HTTP request. An unclaimed path returns AILO_NOT_FOUND
 * with info.started == 0 and no transport callbacks. HTTP errors written
 * by a selected handler retain its status and exchange accounting. */
ailo_status ailo_routes_handle(const ailo_routes *, const ailo_http_request *,
                               const ailo_http_transport *, ailo_handler_info *,
                               ailo_error *);

/* Open the selected audio handler after the embedding host has authenticated
 * and upgraded a GET request. Reuse its WebSocket framing for the transport
 * and run this call on the inference worker. The new session remains owned
 * by the caller and uses the lifetime contracts in audio_ws.h. Speak accepts
 * the advertised model and the fixed linear16 / 24000 settings as optional
 * query values. Unsupported settings fail before audio metadata is sent. */
ailo_status ailo_routes_audio_open(const ailo_routes *, const char *target,
                                   const ailo_audio_ws_transport *,
                                   ailo_audio_ws **, ailo_error *);

#ifdef __cplusplus
}
#endif
#endif
