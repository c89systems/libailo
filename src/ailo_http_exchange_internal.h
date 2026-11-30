/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_HTTP_EXCHANGE_INTERNAL_H
#define AILO_HTTP_EXCHANGE_INTERNAL_H
#include "ailo/handler.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef ailo_status (*ailo_http_dispatch)(void *, const ailo_http_request *,
                                          ailo_output_sink, void *,
                                          ailo_api_info *, ailo_error *);
typedef struct ailo_http_exchange_config {
  ailo_http_dispatch dispatch;
  void *user;
  size_t max_body_bytes;
  size_t max_target_bytes;
} ailo_http_exchange_config;

/* The caller holds any engine-specific admission until the exchange returns. */
ailo_status ailo_http_exchange_run(const ailo_http_exchange_config *,
                                   ailo_status admission,
                                   const ailo_http_request *,
                                   const ailo_http_transport *,
                                   ailo_handler_info *, ailo_error *);

#ifdef __cplusplus
}
#endif
#endif
