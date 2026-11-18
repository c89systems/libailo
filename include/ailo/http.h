#ifndef AILO_HTTP_H
#define AILO_HTTP_H
#include "ailo/base.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct ailo_http_request {
  const char *method;
  const char *target;
  const char *content_type;
  const char *content_encoding;
  const void *body;
  size_t body_size;
} ailo_http_request;

/** Borrowed during begin only. Header values contain no CR/LF. The embedding
 * transport maps these fields to its native header API; it owns HTTP framing.
 * retry_after is NULL except for a busy response. */
typedef struct ailo_http_response {
  int status;
  const char *content_type;
  const char *allow;
  const char *cache_control;
  const char *request_id;
  const char *retry_after;
} ailo_http_response;

/** All callbacks are required, synchronous, and must not throw/longjmp.
 * Positive accepts, zero cancels, negative fails. write consumes ALL bytes.
 * finish finalizes successful framing. abort consumes a failed response after
 * begin was attempted, including a failed begin/finish; it must not fail.
 * No callback receives a complete buffered streaming reply. */
typedef struct ailo_http_transport {
  void *user_data;
  int (*begin)(void *, const ailo_http_response *);
  ailo_output_sink write;
  int (*finish)(void *);
  void (*abort)(void *);
} ailo_http_transport;

#ifdef __cplusplus
}
#endif
#endif
