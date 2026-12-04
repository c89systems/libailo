/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/tts_http.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%d: %s\n", __LINE__, #condition);                       \
      abort();                                                                 \
    }                                                                          \
  } while (0)

static const char request_text[] = "\"input\":\"The window is open. Please "
                                   "take a moment to listen carefully.\","
                                   "\"model\":\"tts-1\",\"voice\":\"alloy\"";

struct barrier {
  pthread_mutex_t mutex;
  pthread_cond_t ready;
  unsigned count;
};

struct response {
  size_t used, capacity, writes;
  char *data;
  int status, begins, finished, aborted;
  const char *content_type;
  struct barrier *barrier;
  int reject_write;
};

static const ailo_tts_model *resolve(void *state, const char *model,
                                     const char *voice) {
  return !strcmp(model, "tts-1") && !strcmp(voice, "alloy") ? state : NULL;
}

static int begin_response(void *opaque, const ailo_http_response *headers) {
  struct response *out = opaque;
  ++out->begins;
  CHECK(out->begins == 1 && headers->status == out->status);
  CHECK(!strcmp(headers->cache_control, "no-store"));
  CHECK(headers->request_id && strlen(headers->request_id) == 36 &&
        !strncmp(headers->request_id, "req_", 4));
  CHECK(!strcmp(headers->content_type, out->content_type));
  if (out->status == 405)
    CHECK(headers->allow && !strcmp(headers->allow, "POST"));
  else
    CHECK(!headers->allow);
  return 1;
}

static int write_response(void *opaque, const void *data, size_t size) {
  struct response *out = opaque;
  struct barrier *barrier = out->barrier;
  CHECK(out->begins == 1 && !out->finished && !out->aborted);
  CHECK(size > 0 && size <= 8192);
  ++out->writes;
  if (barrier) {
    /* Each request must make it to audio while the other can still have
     * a blocked transport. Both cancel as soon as the proof is complete. */
    CHECK(pthread_mutex_lock(&barrier->mutex) == 0);
    ++barrier->count;
    CHECK(pthread_cond_broadcast(&barrier->ready) == 0);
    while (barrier->count < 2)
      CHECK(pthread_cond_wait(&barrier->ready, &barrier->mutex) == 0);
    CHECK(pthread_mutex_unlock(&barrier->mutex) == 0);
    return 0;
  }
  if (out->reject_write)
    return -1;
  if (out->used + size + 1 > out->capacity) {
    out->capacity = 2 * (out->used + size + 1);
    out->data = realloc(out->data, out->capacity);
    CHECK(out->data);
  }
  memcpy(out->data + out->used, data, size);
  out->used += size;
  out->data[out->used] = '\0';
  return 1;
}

static int finish_response(void *opaque) {
  struct response *out = opaque;
  CHECK(out->begins == 1 && out->writes > 0 && !out->aborted);
  CHECK(++out->finished == 1);
  return 1;
}

static void abort_response(void *opaque) {
  struct response *out = opaque;
  CHECK(out->begins == 1 && !out->finished);
  CHECK(++out->aborted == 1);
}

static ailo_status invoke(ailo_tts_http_handler *handler, const char *method,
                          const char *target, const char *body,
                          const char *type, struct response *out) {
  ailo_http_request request;
  ailo_http_transport transport;
  ailo_handler_info info;
  ailo_error error;
  ailo_status result;
  memset(&request, 0, sizeof(request));
  request.method = method;
  request.target = target;
  request.content_type = type;
  request.body = body;
  request.body_size = strlen(body);
  transport.user_data = out;
  transport.begin = begin_response;
  transport.write = write_response;
  transport.finish = finish_response;
  transport.abort = abort_response;
  if (out->status == 405)
    result = ailo_tts_http_handler_handle(handler, &request, &transport, &info,
                                          &error);
  else
    result = handler->handle(handler, &request, &transport, &info, &error);
  CHECK(result == error.status && info.started && out->begins == 1);
  CHECK(info.completed == out->finished && info.aborted == out->aborted);
  CHECK(info.bytes_written.hi == 0 && info.bytes_written.lo == out->used);
  CHECK(info.http_status == out->status);
  return result;
}

static void invalid_request(ailo_tts_http_handler *handler, const char *method,
                            const char *target, const char *body,
                            const char *type, int http, ailo_status status) {
  struct response out = {0};
  out.status = http;
  out.content_type = "application/json";
  CHECK(invoke(handler, method, target, body, type, &out) == status);
  CHECK(out.finished && !out.aborted && strstr(out.data, "\"error\""));
  CHECK(strstr(out.data, ailo_status_name(status)));
  free(out.data);
}

static void validation(ailo_tts_http_handler *handler) {
  const char *json = "application/json";
  const char *path = AILO_TTS_HTTP_PATH;
  char body[1024];
  invalid_request(handler, "POST", "/v1/speak", "", json, 404, AILO_NOT_FOUND);
  invalid_request(handler, "GET", path, "", json, 405, AILO_UNSUPPORTED);
  invalid_request(handler, "POST", path, "{}", "text/plain", 415,
                  AILO_UNSUPPORTED);
  invalid_request(handler, "POST", path, "{", json, 400, AILO_INVALID_JSON);
  invalid_request(handler, "POST", path, "{\"input\":\"a\",\"input\":\"b\"}",
                  json, 400, AILO_INVALID_JSON);
  invalid_request(handler, "POST", path, "{}", json, 400,
                  AILO_INVALID_ARGUMENT);
  invalid_request(
      handler, "POST", path,
      "{\"input\":\"\\u0000\",\"model\":\"tts-1\",\"voice\":\"alloy\"}", json,
      400, AILO_INVALID_ARGUMENT);
  CHECK(snprintf(body, sizeof(body), "{%s,\"speed\":0.1}", request_text) > 0);
  invalid_request(handler, "POST", path, body, json, 400,
                  AILO_INVALID_ARGUMENT);
  CHECK(snprintf(body, sizeof(body), "{%s,\"response_format\":\"ogg\"}",
                 request_text) > 0);
  invalid_request(handler, "POST", path, body, json, 400,
                  AILO_INVALID_ARGUMENT);
  CHECK(snprintf(body, sizeof(body), "{%s,\"instructions\":\"whisper\"}",
                 request_text) > 0);
  invalid_request(handler, "POST", path, body, json, 400, AILO_UNSUPPORTED);
  CHECK(snprintf(body, sizeof(body), "{%s}", request_text) > 0);
  invalid_request(handler, "POST", path, body, json, 404, AILO_NOT_FOUND);
  CHECK(snprintf(body, sizeof(body), "{%s},\"ignored\":true", request_text) >
        0);
  invalid_request(handler, "POST", path, body, json, 400, AILO_INVALID_JSON);
}

static const struct {
  const char *format;
  const char *type;
  const char *magic;
} formats[] = {
    {"mp3", "audio/mpeg", "\377"},    {"wav", "audio/wav", "RIFF"},
    {"flac", "audio/flac", "fLaC"},   {"opus", "audio/ogg", "OggS"},
    {"aac", "audio/aac", "\377\361"}, {"pcm", "audio/pcm", NULL},
};

static const char audio_delta[] =
    "data: {\"type\":\"speech.audio.delta\",\"audio\":\"";

static void check_pcm_events(const char *events, const unsigned char *pcm,
                             size_t size) {
  static const char alphabet[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  const char *character, *digit;
  unsigned value, bits;
  size_t decoded = 0;
  while ((events = strstr(events, audio_delta)) != NULL) {
    character = events + strlen(audio_delta);
    value = 0;
    bits = 0;
    while (*character && *character != '"' && *character != '=') {
      digit = strchr(alphabet, *character++);
      CHECK(digit);
      value = (value << 6) | (unsigned)(digit - alphabet);
      bits += 6;
      if (bits >= 8) {
        bits -= 8;
        CHECK(decoded < size && ((value >> bits) & 255U) == pcm[decoded]);
        ++decoded;
      }
    }
    while (*character == '=')
      ++character;
    CHECK(!strncmp(character, "\"}\n\n", 4));
    events = character + 4;
  }
  CHECK(decoded == size);
}

static struct response synthesize(ailo_tts_http_handler *handler, size_t index,
                                  int sse) {
  struct response out = {0};
  char body[1024];
  const char *done = "data: {\"type\":\"speech.audio.done\",\"usage\":";
  if (index || sse)
    CHECK(snprintf(body, sizeof(body),
                   "{%s,\"speed\":1.6,\"response_format\":\"%s\","
                   "\"stream_format\":\"%s\"}",
                   request_text, formats[index].format,
                   sse ? "sse" : "audio") > 0);
  else
    CHECK(snprintf(body, sizeof(body), "{%s}", request_text) > 0);
  out.status = 200;
  out.content_type = sse ? "text/event-stream" : formats[index].type;
  CHECK(invoke(handler, "POST", AILO_TTS_HTTP_PATH, body,
               "Application/JSON; charset=UTF-8", &out) == AILO_OK);
  CHECK(out.finished && !out.aborted && out.writes > 5 && out.used > 1000);
  if (sse) {
    const char *end = strstr(out.data, done);
    CHECK(!strncmp(out.data, audio_delta, strlen(audio_delta)));
    CHECK(strstr(out.data + strlen(audio_delta), audio_delta));
    CHECK(end && !strstr(end, audio_delta));
    CHECK(strstr(end, "\"total_tokens\":0}}\n\n"));
  } else if (formats[index].magic) {
    CHECK(
        !memcmp(out.data, formats[index].magic, strlen(formats[index].magic)));
  } else
    CHECK(!(out.used % 2));
  return out;
}

struct worker {
  ailo_tts_http_handler *handler;
  struct barrier *barrier;
};

static void *concurrent(void *opaque) {
  struct worker *worker = opaque;
  struct response out = {0};
  char body[1024];
  out.status = 200;
  out.content_type = "audio/pcm";
  out.barrier = worker->barrier;
  CHECK(snprintf(body, sizeof(body), "{%s,\"response_format\":\"pcm\"}",
                 request_text) > 0);
  CHECK(invoke(worker->handler, "POST", AILO_TTS_HTTP_PATH, body,
               "application/json", &out) == AILO_CANCELLED);
  CHECK(out.writes == 1 && !out.finished && out.aborted);
  return NULL;
}

static void trained(ailo_tts_http_handler *handler) {
  pthread_t a, b;
  pthread_attr_t attrs;
  struct barrier barrier;
  struct worker work;
  struct response failed = {0};
  char body[1024];
  size_t i;
  CHECK(pthread_mutex_init(&barrier.mutex, NULL) == 0);
  CHECK(pthread_cond_init(&barrier.ready, NULL) == 0);
  barrier.count = 0;
  work.handler = handler;
  work.barrier = &barrier;
  CHECK(pthread_attr_init(&attrs) == 0);
  CHECK(pthread_attr_setstacksize(&attrs, 128U * 1024U) == 0);
  CHECK(pthread_create(&a, &attrs, concurrent, &work) == 0);
  CHECK(pthread_create(&b, &attrs, concurrent, &work) == 0);
  CHECK(pthread_join(a, NULL) == 0);
  CHECK(pthread_join(b, NULL) == 0);
  CHECK(pthread_attr_destroy(&attrs) == 0);
  CHECK(pthread_cond_destroy(&barrier.ready) == 0);
  CHECK(pthread_mutex_destroy(&barrier.mutex) == 0);
  CHECK(barrier.count == 2);
  for (i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i) {
    struct response audio = synthesize(handler, i, 0);
    struct response events = synthesize(handler, i, 1);
    if (!strcmp(formats[i].format, "pcm"))
      check_pcm_events(events.data, (const unsigned char *)audio.data,
                       audio.used);
    free(events.data);
    free(audio.data);
  }
  for (i = 0; i < sizeof(formats) / sizeof(formats[0]); ++i) {
    const char *stream_formats[] = {"audio", "sse"};
    size_t mode;
    for (mode = 0; mode < sizeof(stream_formats) / sizeof(stream_formats[0]);
         ++mode) {
      CHECK(snprintf(body, sizeof(body),
                     "{\"input\":\"\\u4f60\\u597d\",\"model\":\"tts-1\","
                     "\"voice\":\"alloy\",\"response_format\":\"%s\","
                     "\"stream_format\":\"%s\"}",
                     formats[i].format, stream_formats[mode]) > 0);
      invalid_request(handler, "POST", AILO_TTS_HTTP_PATH, body,
                      "application/json", 400, AILO_INVALID_ARGUMENT);
    }
  }
  failed.status = 200;
  failed.content_type = "audio/mpeg";
  failed.reject_write = 1;
  CHECK(snprintf(body, sizeof(body), "{%s}", request_text) > 0);
  CHECK(invoke(handler, "POST", AILO_TTS_HTTP_PATH, body, "application/json",
               &failed) == AILO_SINK_FAILED);
  CHECK(failed.writes == 1 && !failed.finished && failed.aborted);
}

int main(int argc, char **argv) {
  ailo_tts_http_handler *handler = NULL;
  ailo_tts_model *model = NULL;
  ailo_tts_http_config config;
  ailo_tts_model_config options;
  ailo_error error;
  CHECK(argc <= 2);
  CHECK(ailo_tts_http_handler_new(NULL, &handler, &error) ==
            AILO_INVALID_ARGUMENT &&
        !handler);
  config.resolve_voice = resolve;
  config.user = NULL;
  CHECK(ailo_tts_http_handler_new(&config, &handler, &error) == AILO_OK);
  validation(handler);
  ailo_tts_http_handler_destroy(handler);
  if (argc == 2) {
    memset(&options, 0, sizeof(options));
    options.source.local_path = argv[1];
    options.source.offline = 1;
    options.threads = 2;
    CHECK(ailo_tts_model_open(&options, &model, &error) == AILO_OK);
    config.user = model;
    CHECK(ailo_tts_http_handler_new(&config, &handler, &error) == AILO_OK);
    trained(handler);
    handler->destroy(handler);
    model->close(model);
  }
  return 0;
}
