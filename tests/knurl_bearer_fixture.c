/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include <knurl/knurl.h>
#include <stdio.h>
#include <string.h>

static const char policy_name[] = "ailo";

static knurl_status identify(knurl_request *request, knurl_reply *reply,
                             void *user, knurl_error *error) {
  const knurl_auth_identity *identity = knurl_request_auth(request);
  (void)user;
  if (!identity || identity->method != KNURL_AUTH_BEARER)
    return KNURL_STATE;
  return knurl_reply_text(reply, 200, "text/plain", identity->subject, error);
}

static knurl_status keys(knurl_request *request, knurl_reply *reply, void *user,
                         knurl_error *error) {
  (void)request;
  return knurl_reply_text(reply, 200, "application/json", user, error);
}

static knurl_status websocket_headers(knurl_request *request,
                                      knurl_websocket_config *config,
                                      knurl_request_plan *plan, void *user,
                                      knurl_error *error) {
  const knurl_auth_identity *identity = knurl_request_auth(request);
  (void)config;
  (void)plan;
  (void)user;
  (void)error;
  return identity && identity->method == KNURL_AUTH_BEARER ? KNURL_OK
                                                           : KNURL_STATE;
}

static knurl_status websocket_open(knurl_websocket *socket, void *user,
                                   knurl_error *error) {
  const knurl_bytes reason = {NULL, 0};
  (void)user;
  return knurl_websocket_close(socket, 1000, reason, error);
}

static knurl_status ready(knurl_server *server,
                          const knurl_process_context *process, void *user,
                          knurl_error *error) {
  knurl_bound_listener listener;
  knurl_status status;
  (void)process;
  (void)user;
  status = knurl_server_listener_at(server, 0, &listener, error);
  if (status != KNURL_OK)
    return status;
  if (!listener.port)
    return KNURL_STATE;
  return printf("%u\n", (unsigned)listener.port) > 0 && fflush(stdout) == 0
             ? KNURL_OK
             : KNURL_IO;
}

static knurl_status serve(knurl_auth_json *store, const char *cert,
                          const char *key, char *jwks, knurl_error *error) {
  static const char *hosts[] = {"localhost"};
  knurl_server_config config;
  knurl_listener_config listener;
  knurl_tls_identity tls;
  knurl_auth_config auth_config;
  knurl_route_config route_config;
  knurl_websocket_route_config websocket;
  knurl_auth *auth = NULL;
  knurl_server *server = NULL;
  knurl_route *route = NULL;
  knurl_run_result result;
  knurl_status status;

  if (!jwks) {
    knurl_auth_config_init(&auth_config);
    auth_config.name = policy_name;
    auth_config.method = KNURL_AUTH_BEARER;
    auth_config.json = store;
    status = knurl_auth_new(&auth_config, &auth, error);
    if (status != KNURL_OK)
      return status;
  }

  knurl_server_config_init(&config);
  knurl_listener_config_init(&listener);
  knurl_tls_identity_init(&tls);
  listener.bind = "127.0.0.1";
  listener.port = 0;
  listener.kind = KNURL_LISTENER_HTTPS;
  tls.mode = KNURL_TLS_MANUAL;
  tls.domains = hosts;
  tls.domain_count = 1;
  tls.certificate.kind = KNURL_MATERIAL_FILE;
  tls.certificate.path = cert;
  tls.private_key.kind = KNURL_MATERIAL_FILE;
  tls.private_key.path = key;
  config.listeners = &listener;
  config.listener_count = 1;
  config.tls.identities = &tls;
  config.tls.identity_count = 1;
  config.workers.count = 1;
  config.workers.affinity_disabled = 1;
  config.http.backend_quiet = 1;
  config.signals.mode = KNURL_SIGNALS_LIBRARY;
  config.callbacks.on_parent_ready = ready;
  status = knurl_server_new(&config, &server, error);
  if (status == KNURL_OK) {
    knurl_route_config_init(&route_config);
    route_config.path = jwks ? "/jwks" : "/identity";
    route_config.handler = jwks ? keys : identify;
    route_config.userdata = jwks;
    status = knurl_router_route(knurl_server_router(server), &route_config,
                                &route, error);
  }
  if (status == KNURL_OK && auth)
    status = knurl_route_set_auth(route, auth, error);
  if (status == KNURL_OK && auth) {
    knurl_websocket_route_config_init(&websocket);
    websocket.path = "/identity/ws";
    websocket.on_headers = websocket_headers;
    websocket.websocket.on_open = websocket_open;
    websocket.websocket.close_timeout_ms = 50;
    status = knurl_router_websocket(knurl_server_router(server), &websocket,
                                    &route, error);
  }
  if (status == KNURL_OK && auth)
    status = knurl_route_set_auth(route, auth, error);
  if (status == KNURL_OK)
    status = knurl_server_run(server, &result, error);

  knurl_auth_close(auth);
  if (server)
    knurl_server_destroy(server, NULL);
  return status;
}

int main(int argc, char **argv) {
  knurl_error error = {0};
  knurl_auth_json *store = NULL;
  knurl_status status;
  char token[KNURL_AUTH_BEARER_KEY_CAPACITY];

  if (argc == 3 && !strcmp(argv[1], "init")) {
    status = knurl_auth_json_init(argv[2], &error);
  } else if (argc == 5 && !strcmp(argv[1], "jwks")) {
    status = serve(NULL, argv[2], argv[3], argv[4], &error);
  } else {
    if (!((argc == 5 && !strcmp(argv[1], "serve")) ||
          (argc == 4 &&
           (!strcmp(argv[1], "issue") || !strcmp(argv[1], "revoke")))))
      return 2;
    status = knurl_auth_json_open(argv[2], &store, &error);
    if (status == KNURL_OK) {
      if (!strcmp(argv[1], "serve"))
        status = serve(store, argv[3], argv[4], NULL, &error);
      else if (!strcmp(argv[1], "issue")) {
        status = knurl_auth_json_issue_bearer(store, policy_name, argv[3],
                                              token, &error);
        if (status == KNURL_OK && puts(token) == EOF)
          status = KNURL_IO;
      } else {
        status =
            knurl_auth_json_revoke_bearer(store, policy_name, argv[3], &error);
      }
      knurl_auth_json_close(store);
    }
  }
  if (status != KNURL_OK)
    fprintf(stderr, "knurl status %d: %s\n", (int)status, error.message);
  return status == KNURL_OK ? 0 : 1;
}
