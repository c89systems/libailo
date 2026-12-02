/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/routes.h"
#include <stdio.h>
#include <string.h>

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%d: %s (%s)\n", __LINE__, #condition, error.message);   \
      return 1;                                                                \
    }                                                                          \
  } while (0)

typedef struct {
  int status, begins, finishes, aborts;
  size_t used;
  char data[4096];
} output;

static int begin(void *user, const ailo_http_response *head) {
  output *result = user;
  ++result->begins;
  result->status = head->status;
  return 1;
}

static int write(void *user, const void *bytes, size_t count) {
  output *result = user;
  if (count >= sizeof(result->data) - result->used)
    return -1;
  memcpy(result->data + result->used, bytes, count);
  result->used += count;
  result->data[result->used] = '\0';
  return 1;
}

static int finish(void *user) {
  ++((output *)user)->finishes;
  return 1;
}

static void abort_response(void *user) { ++((output *)user)->aborts; }

static int send(void *user, ailo_audio_ws_kind kind, const void *p, size_t n) {
  (void)kind;
  return write(user, p, n);
}

static const ailo_tts_model *voice(void *user, const char *model,
                                   const char *speaker) {
  (void)user;
  (void)model;
  (void)speaker;
  return NULL;
}

int main(int argc, char **argv) {
  ailo_routes routes = {0};
  ailo_handler_info info;
  ailo_http_request request = {0};
  ailo_client *client = NULL;
  ailo_client_config client_config = ailo_client_default_config();
  ailo_handler_config openai = ailo_handler_default_config();
  ailo_tts_http_config speech = {voice, NULL};
  ailo_speak_ws_config speak = {0};
  ailo_roboflow_config vision = {0};
  ailo_audio_ws *session = NULL;
  ailo_error error = {0};
  output out = {0};
  ailo_http_transport http = {NULL, begin, write, finish, abort_response};
  ailo_audio_ws_transport ws = {NULL, send, finish};
  unsigned long bytes = 0;
  CHECK(argc == 2);
  http.user_data = &out;
  ws.user = &out;
  CHECK(ailo_route_for_target("/v1/unknown?x=1") == AILO_ROUTE_OPENAI);
  CHECK(ailo_route_for_target("/%761/models") == AILO_ROUTE_OPENAI);
  CHECK(ailo_route_for_target("/v%31/models") == AILO_ROUTE_OPENAI);
  CHECK(ailo_route_for_target("/%76%31/models") == AILO_ROUTE_OPENAI);
  CHECK(ailo_route_for_target("/v1%2Fmodels") == AILO_ROUTE_UNMATCHED);
  CHECK(ailo_route_for_target(AILO_TTS_HTTP_PATH) == AILO_ROUTE_SPEECH);
  CHECK(ailo_route_for_target("/v1/listen?encoding=opus") == AILO_ROUTE_LISTEN);
  CHECK(ailo_route_for_target(AILO_SPEAK_WS_PATH) == AILO_ROUTE_SPEAK);
  CHECK(ailo_route_for_target("/model/registry") == AILO_ROUTE_ROBOFLOW);
  CHECK(ailo_route_for_target("/yolo26/1?confidence=40") ==
        AILO_ROUTE_ROBOFLOW);
  CHECK(ailo_route_for_target("/openapi.json") == AILO_ROUTE_ROBOFLOW);
  CHECK(ailo_route_for_target("/model/1/") == AILO_ROUTE_UNMATCHED);
  CHECK(ailo_route_for_target("https://host/info") == AILO_ROUTE_UNMATCHED);
  CHECK(ailo_route_for_target("/info#fragment") == AILO_ROUTE_UNMATCHED);

  request.method = "GET";
  request.target = "/v1/models";
  CHECK(ailo_routes_handle(&routes, &request, &http, &info, &error) ==
        AILO_NOT_FOUND);
  CHECK(!info.started && !out.begins);
  client_config.source.local_path = argv[1];
  client_config.lazy = 1;
  CHECK(ailo_client_new(&client_config, &client, &error) == AILO_OK);
  openai.client = client;
  CHECK(ailo_handler_new(&openai, &routes.openai, &error) == AILO_OK);
  CHECK(ailo_tts_http_handler_new(&speech, &routes.speech, &error) == AILO_OK);
  CHECK(ailo_roboflow_handler_create(&vision, &routes.roboflow, &error) ==
        AILO_OK);
  request.target = "/%76%31/%6dodels";
  CHECK(ailo_routes_handle(&routes, &request, &http, &info, &error) == AILO_OK);
  CHECK(out.status == 200 && info.completed &&
        strstr(out.data, "\"object\":\"list\""));

  memset(&out, 0, sizeof(out));
  request.target = "/info";
  CHECK(ailo_routes_handle(&routes, &request, &http, &info, &error) == AILO_OK);
  CHECK(out.begins == 1 && out.status == 200 && out.finishes == 1 &&
        !out.aborts && info.completed && info.http_status == 200 &&
        *info.request_id && strstr(out.data, "\"name\":\"libailo\""));
  CHECK(ailo_u64_to_ulong(info.bytes_written, &bytes, &error) == AILO_OK &&
        bytes == out.used);

  memset(&out, 0, sizeof(out));
  request.target = AILO_TTS_HTTP_PATH;
  CHECK(ailo_routes_handle(&routes, &request, &http, &info, &error) != AILO_OK);
  CHECK(out.status == 405 && info.completed && info.http_status == 405);
  request.target = AILO_LISTEN_WS_PATH;
  CHECK(ailo_routes_handle(&routes, &request, &http, &info, &error) ==
            AILO_NOT_FOUND &&
        !info.started && out.begins == 1);
  CHECK(ailo_routes_audio_open(&routes, request.target, &ws, &session,
                               &error) == AILO_NOT_FOUND &&
        !session);
  routes.speak = &speak;
  CHECK(ailo_routes_audio_open(&routes, AILO_SPEAK_WS_PATH, &ws, &session,
                               &error) == AILO_INVALID_ARGUMENT &&
        !session);

  routes.roboflow->destroy(routes.roboflow);
  routes.speech->destroy(routes.speech);
  routes.openai->destroy(routes.openai);
  ailo_client_destroy(client);
  return 0;
}
