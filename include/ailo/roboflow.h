/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_ROBOFLOW_H
#define AILO_ROBOFLOW_H
#include "ailo/http.h"
#include "ailo/media.h"
#include "ailo/vision_rfdetr.h"
#include "ailo/vision_yolo26.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ailo_roboflow_handler ailo_roboflow_handler;
typedef struct ailo_roboflow_model {
  const char *model_id;
  ailo_vision_rfdetr *context;
} ailo_roboflow_model;
typedef struct ailo_roboflow_yolo26_model {
  const char *model_id;
  ailo_vision_yolo26 *context;
} ailo_roboflow_yolo26_model;
/** Copies IDs, borrows contexts and resolver user state until destroy. Contexts
 * must outlive the handler. Model IDs are explicit local aliases, never URLs or
 * download instructions. API keys do not change local authentication policy. */
typedef struct ailo_roboflow_config {
  const ailo_roboflow_model *models;
  size_t model_count;
  ailo_media_resolver resolver;
  void *resolver_user_data;
  long resolver_timeout_ms;  /** 0 selects 30 seconds. */
  size_t max_body_bytes;     /** 0 selects 32 MiB. */
  size_t max_target_bytes;   /** 0 selects 16 KiB. */
  size_t max_images;         /** 0 selects 8. */
  size_t max_decoded_bytes;  /** 0 selects 128 MiB per batch, including codec
                                scratch. */
  size_t max_response_bytes; /** 0 selects 128 MiB; also bounds polygon
                                workspace. */
} ailo_roboflow_config;
typedef struct ailo_roboflow_info {
  int http_status;
  ailo_bool started, completed, aborted;
  ailo_u64 bytes_written;
  char request_id[37];
} ailo_roboflow_info;
void ailo_roboflow_config_init(ailo_roboflow_config *);
ailo_status ailo_roboflow_handler_create(const ailo_roboflow_config *,
                                         ailo_roboflow_handler **,
                                         ailo_error *);
/** Bind YOLO26 models alongside config.models. IDs are unique across both
 * lists. Copies the IDs and borrows both kinds of contexts until destroy. */
ailo_status ailo_roboflow_handler_create_with_yolo26(
    const ailo_roboflow_config *, const ailo_roboflow_yolo26_model *,
    size_t yolo26_count, ailo_roboflow_handler **, ailo_error *);
/** Synchronous transport-neutral dispatch. Request bytes are borrowed and
 * bounded; images and native results are materialized. Response JSON flows
 * directly to write, with no complete response buffer. Overlap/reentry is BUSY.
 * HTTP errors can be fully delivered while the returned status identifies their
 * cause. After a failed begin/write/finish, abort runs exactly once. */
ailo_status ailo_roboflow_handler_handle(ailo_roboflow_handler *,
                                         const ailo_http_request *,
                                         const ailo_http_transport *,
                                         ailo_roboflow_info *, ailo_error *);
/** Cancel is safe during calls/from another thread; destruction requires no
 * active calls or callbacks. Idle cancellation does not poison the next call.
 * The application owns HTTP sockets, TLS, authentication and scheduling. */
void ailo_roboflow_handler_cancel(ailo_roboflow_handler *);
void ailo_roboflow_handler_destroy(ailo_roboflow_handler *);

/** Owned handle. Methods share the contracts above. Treat the shell and its
 * state as read-only and do not copy it. */
struct ailo_roboflow_handler {
  void *state;
  ailo_status (*handle)(ailo_roboflow_handler *, const ailo_http_request *,
                        const ailo_http_transport *, ailo_roboflow_info *,
                        ailo_error *);
  void (*cancel)(ailo_roboflow_handler *);
  void (*destroy)(ailo_roboflow_handler *);
};
#ifdef __cplusplus
}
#endif
#endif
