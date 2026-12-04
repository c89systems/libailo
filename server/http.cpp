/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_error_internal.h"
#include "ailo_http_exchange_internal.h"
#include "ailo_tts_http_internal.hpp"
#include "ailo_tts_stream_internal.h"
#include "server.hpp"

#include <openssl/sha.h>

#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>

namespace ailo::server {
namespace {
constexpr unsigned api_body_limit = 8U * 1024 * 1024;
constexpr unsigned speech_body_limit = 64U * 1024;
constexpr unsigned vision_body_limit = 32U * 1024 * 1024;
constexpr unsigned aggregate_body_limit = 64U * 1024 * 1024;
constexpr unsigned target_limit = 16384;

std::string copy(knurl_bytes bytes) {
  return bytes.length
             ? std::string(static_cast<const char *>(bytes.data), bytes.length)
             : std::string();
}

std::string header(const knurl_request *request, const char *name) {
  knurl_bytes bytes{};
  knurl_request_header_first(request, name, &bytes, nullptr);
  return copy(bytes);
}

knurl_status content_encoding(const knurl_request *request, std::string &value,
                              knurl_error *error) {
  constexpr char name[] = "Content-Encoding";
  bool seen = false;
  const size_t count = knurl_request_header_count(request);
  for (size_t i = 0; i < count; ++i) {
    knurl_header field{};
    const auto status = knurl_request_header_at(request, i, &field, error);
    if (status != KNURL_OK)
      return status;
    if (field.name.length != sizeof(name) - 1 ||
        strncasecmp(static_cast<const char *>(field.name.data), name,
                    field.name.length))
      continue;
    // The C89 route validators receive the entire coding list, including
    // repeated fields in the order received.
    if (seen)
      value.push_back(',');
    const auto *bytes = static_cast<const char *>(field.value.data);
    if (field.value.length) {
      if (std::memchr(bytes, 0, field.value.length))
        return KNURL_INVALID;
      value.append(bytes, field.value.length);
    }
    seen = true;
  }
  return KNURL_OK;
}

std::string tenant(const knurl_auth_identity &identity, const runtime &app) {
  std::string input =
      identity.method == KNURL_AUTH_BEARER ? "bearer" : "oauth2";
  input.push_back('\0');
  if (app.options.issuer) {
    input.append(app.options.issuer);
    input.push_back('\0');
    input.append(app.options.audience);
  } else
    input.append(app.auth_realm);
  input.push_back('\0');
  input.append(identity.subject);
  unsigned char digest[SHA256_DIGEST_LENGTH];
  if (!SHA256(reinterpret_cast<const unsigned char *>(input.data()),
              input.size(), digest))
    return {};
  const char hex[] = "0123456789abcdef";
  std::string name;
  for (const auto byte : digest) {
    name += hex[byte >> 4];
    name += hex[byte & 15];
  }
  return name;
}

knurl_status unavailable(knurl_response *response, int code,
                         knurl_error *error) {
  const char *message =
      code == 503 ? "{\"error\":{\"message\":\"Inference workers are "
                    "busy.\",\"type\":\"server_error\"}}"
                  : "{\"error\":{\"message\":\"The server could not complete "
                    "the request.\",\"type\":\"server_error\"}}";
  return knurl_response_bytes(response, code, "application/json",
                              {message, std::strlen(message)}, error);
}

struct job {
  job(runtime &app, unsigned body_bytes) : app(app), body_bytes(body_bytes) {
    ++app.active_http;
    app.reserved_body_bytes += body_bytes;
  }
  ~job() {
    --app.active_http;
    app.reserved_body_bytes -= body_bytes;
  }
  runtime &app;
  const unsigned body_bytes;
  // Only the owner loop reads, clears or releases these handles.
  knurl_response *response = nullptr;
  knurl_task *admitted = nullptr;
  knurl_task *native = nullptr; // Used exclusively by the work callback.
  std::string method, target, type, encoding, identity, body;
  ailo_route route = AILO_ROUTE_UNMATCHED;
  std::mutex mutex;
  std::condition_variable changed;
  unsigned capacity = 0;
  std::atomic<bool> disconnected{false};
  ailo_tts_stream *speech_stream = nullptr;

  void notify(bool closed) {
    {
      std::lock_guard<std::mutex> lock(mutex);
      ++capacity;
      if (closed) {
        disconnected.store(true);
        ailo_tts_stream_interrupt(speech_stream);
      }
    }
    changed.notify_all();
  }

  template <class Action> knurl_status call(Action action) {
    // knurl_task_call keeps this stack record alive until the loop has
    // consumed it. No borrowed request handle reaches the worker.
    struct operation {
      job &self;
      Action &run;
    } op{*this, action};
    return knurl_task_call(
        native,
        [](void *opaque, knurl_error *error) -> knurl_status {
          auto &op = *static_cast<operation *>(opaque);
          return op.self.response ? op.run(op.self.response, error)
                                  : KNURL_CANCELLED;
        },
        &op, nullptr);
  }

  template <class Action> knurl_status wait_for_output(Action action) {
    for (;;) {
      unsigned observed;
      {
        std::lock_guard<std::mutex> lock(mutex);
        if (disconnected || knurl_task_cancelled(native))
          return KNURL_CANCELLED;
        observed = capacity;
      }
      const auto status = call(action);
      if (status != KNURL_AGAIN)
        return status;
      std::unique_lock<std::mutex> lock(mutex);
      while (!disconnected && observed == capacity &&
             !knurl_task_cancelled(native))
        changed.wait_for(lock, std::chrono::seconds(1));
    }
  }

  static int accepted(knurl_status status) {
    return status == KNURL_OK ? 1 : status == KNURL_CANCELLED ? 0 : -1;
  }
  static int begin(void *opaque, const ailo_http_response *head) {
    auto &self = *static_cast<job *>(opaque);
    return accepted(
        self.call([&](knurl_response *response, knurl_error *error) {
          auto status = knurl_response_status(response, head->status, error);
          const struct {
            const char *name;
            const char *value;
          } fields[] = {
              {"Content-Type", head->content_type},
              {"Allow", head->allow},
              {"Cache-Control", head->cache_control},
              {"X-Request-ID", head->request_id},
              {"Retry-After", head->retry_after},
          };
          for (const auto &field : fields)
            if (status == KNURL_OK && field.value)
              status = knurl_response_header_set(response, field.name,
                                                 field.value, error);
          return status == KNURL_OK ? knurl_response_begin(response, error)
                                    : status;
        }));
  }

  static int write(void *opaque, const void *data, size_t size) {
    auto &self = *static_cast<job *>(opaque);
    const auto *bytes = static_cast<const char *>(data);
    while (size) {
      size_t consumed = 0;
      const auto status = self.wait_for_output([&](knurl_response *response,
                                                   knurl_error *error) {
        return knurl_response_write(response, bytes, size, &consumed, error);
      });
      if (status != KNURL_OK)
        return accepted(status);
      if (!consumed || consumed > size)
        return -1;
      bytes += consumed;
      size -= consumed;
    }
    return 1;
  }

  static int finish(void *opaque) {
    return accepted(static_cast<job *>(opaque)->wait_for_output(
        [](knurl_response *response, knurl_error *error) {
          return knurl_response_end(response, nullptr, 0, error);
        }));
  }

  static void abort(void *opaque) {
    static_cast<job *>(opaque)->call(
        [](knurl_response *response, knurl_error *error) {
          return knurl_response_abort(response, KNURL_IO, error);
        });
  }

  static ailo_status resolve_voice(void *user, const char *model,
                                   const char *voice,
                                   const ailo_tts_model **engine,
                                   ailo_error *error) {
    auto &self = *static_cast<job *>(user);
    auto &app = self.app;
    const char *speaker =
        app.options.speaker ? app.options.speaker : "af_heart";
    if ((std::strcmp(model, "kokoro") && std::strcmp(model, "tts-1")) ||
        (std::strcmp(voice, speaker) && std::strcmp(voice, "alloy")))
      return AILO_OK; // The handler reports the missing binding.
    ailo_error diagnostic{};
    const auto status = app.open_voice(self.native, &diagnostic);
    if (status == AILO_CANCELLED)
      return ailo_error_set(error, status, diagnostic.message);
    if (status != AILO_OK) {
      std::fprintf(stderr, "ailo: could not open speech model: %s\n",
                   diagnostic.message);
      return ailo_error_set(error, AILO_INTERNAL_ERROR,
                            "Speech model is unavailable");
    }
    *engine = app.voice.get();
    return AILO_OK;
  }

  static void bind_stream(void *user, ailo_tts_stream *stream) {
    auto &self = *static_cast<job *>(user);
    std::lock_guard<std::mutex> lock(self.mutex);
    self.speech_stream = stream;
    if (self.disconnected.load() || knurl_task_cancelled(self.native))
      ailo_tts_stream_interrupt(stream);
  }

  knurl_status run() {
    if (disconnected.load())
      return KNURL_CANCELLED;
    ailo_error diagnostic{};
    ailo_handler_info info{};
    const ailo_http_request request{method.c_str(), target.c_str(),
                                    type.c_str(),   encoding.c_str(),
                                    body.data(),    body.size()};
    const ailo_http_transport transport{this, begin, write, finish, abort};
    ailo_status status;
    if (route == AILO_ROUTE_SPEECH) {
      ailo_tts_http_handler *raw = nullptr;
      status = tts::http_handler_new(resolve_voice, bind_stream, this, &raw,
                                     &diagnostic);
      const std::unique_ptr<ailo_tts_http_handler,
                            decltype(&ailo_tts_http_handler_destroy)>
          speech(raw, ailo_tts_http_handler_destroy);
      if (status == AILO_OK) {
        ailo_routes mounted{};
        mounted.speech = raw;
        status = ailo_routes_handle(&mounted, &request, &transport, &info,
                                    &diagnostic);
      }
    } else if (route == AILO_ROUTE_ROBOFLOW) {
      // The handler arbitrates the shared vision engine and writes 503 when
      // it is busy. A departing request only cancels its own operation.
      ailo_roboflow_info vision{};
      status = roboflow::handle_request(app.vision.get(), &request, &transport,
                                        &vision, &diagnostic, &disconnected);
      info.started = vision.started;
    } else {
      ailo_client *raw = nullptr;
      status = app.inference.open_client(identity.c_str(), &disconnected, &raw,
                                         &diagnostic);
      const std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)> owner(
          raw, ailo_client_destroy);
      if (status == AILO_OK) {
        const ailo_handler_config limits{raw, api_body_limit, target_limit};
        ailo_handler *handler = nullptr;
        status = ailo_handler_new(&limits, &handler, &diagnostic);
        const std::unique_ptr<ailo_handler, decltype(&ailo_handler_destroy)>
            receiver(handler, ailo_handler_destroy);
        if (status == AILO_OK) {
          status = ailo_handler_handle_finish_failed_event(
              handler, &request, &transport, &info, &diagnostic);
        }
      }
      if (status != AILO_OK && status != AILO_CANCELLED &&
          (!info.started || info.http_status >= 500) && diagnostic.message[0])
        std::fprintf(stderr, "ailo: OpenAI request failed: %s\n",
                     diagnostic.message);
    }
    if (status == AILO_CANCELLED)
      return KNURL_CANCELLED;
    if (info.started)
      return KNURL_OK; // The SDK finished the exchange or already aborted it.
    return KNURL_IO;
  }
};

knurl_status run(knurl_task *task, void *opaque, knurl_error *) {
  auto &self = *static_cast<job *>(opaque);
  self.native = task;
  try {
    return self.run();
  } catch (const std::bad_alloc &) {
    return KNURL_NOMEM;
  } catch (...) {
    return KNURL_IO;
  }
}

void retire(knurl_task *, knurl_status status, const knurl_error *,
            void *opaque) {
  auto *self = static_cast<job *>(opaque);
  self->admitted = nullptr;
  if (!self->response) {
    delete self;
    return;
  }
  if (status != KNURL_OK) {
    if (knurl_response_is_committed(self->response) ||
        status == KNURL_CANCELLED)
      knurl_response_abort(self->response, status, nullptr);
    else if (unavailable(self->response, 500, nullptr) != KNURL_OK)
      knurl_response_abort(self->response, status, nullptr);
  }
}

knurl_status body(knurl_request *, const void *bytes, size_t size,
                  size_t *consumed, void *opaque, knurl_error *) {
  auto &self = *static_cast<job *>(opaque);
  if (size > self.body_bytes - self.body.size())
    return KNURL_LIMIT;
  try {
    self.body.append(static_cast<const char *>(bytes), size);
    *consumed = size;
    return KNURL_OK;
  } catch (const std::bad_alloc &) {
    return KNURL_NOMEM;
  }
}

knurl_status complete(knurl_request *, void *opaque, knurl_error *error) {
  auto &self = *static_cast<job *>(opaque);
  knurl_task_config config;
  knurl_task_config_init(&config);
  config.work = run;
  config.retired = retire;
  config.userdata = &self;
  config.timeout_disabled = 1;
  const auto status =
      knurl_task_pool_submit(self.app.pool, &config, &self.admitted, error);
  return status == KNURL_AGAIN ? unavailable(self.response, 503, error)
                               : status;
}

void writable(knurl_request *, void *opaque) {
  static_cast<job *>(opaque)->notify(false);
}

void close(knurl_request *, const knurl_request_outcome *, void *opaque) {
  auto *self = static_cast<job *>(opaque);
  self->response = nullptr;
  self->notify(true);
  if (self->admitted)
    knurl_task_cancel(self->admitted, nullptr);
  else
    delete self;
}

knurl_status headers(knurl_request *request, knurl_request_plan *plan,
                     void *opaque, knurl_error *error) {
  auto &app = *static_cast<runtime *>(opaque);
  const auto *identity = knurl_request_auth(request);
  const auto expected =
      app.options.issuer ? KNURL_AUTH_MACHINE : KNURL_AUTH_BEARER;
  if (!identity || identity->method != expected || !identity->subject[0])
    return KNURL_STATE;
  if (knurl_request_target(request).length > target_limit) {
    plan->disposition = KNURL_REQUEST_REPLY;
    const char message[] = "Request target is too long";
    return knurl_response_bytes(knurl_request_response(request), 414,
                                "text/plain", {message, sizeof(message) - 1},
                                error);
  }
  try {
    auto *response = knurl_request_response(request);
    auto target = copy(knurl_request_target(request));
    const auto route = ailo_route_for_target(target.c_str());
    unsigned body_limit;
    switch (route) {
    case AILO_ROUTE_OPENAI:
      body_limit = api_body_limit;
      break;
    case AILO_ROUTE_SPEECH:
      body_limit = speech_body_limit;
      break;
    case AILO_ROUTE_ROBOFLOW:
      if (app.vision) {
        body_limit = vision_body_limit;
        break;
      }
      [[fallthrough]];
    default: {
      plan->disposition = KNURL_REQUEST_REPLY;
      const char message[] = "{\"error\":{\"message\":\"Unknown API route\","
                             "\"type\":\"invalid_request_error\"}}";
      return knurl_response_bytes(response, 404, "application/json",
                                  {message, sizeof(message) - 1}, error);
    }
    }
    int length_present = 0;
    knurl_u64 length{};
    const auto framed =
        knurl_request_content_length(request, &length_present, &length, error);
    if (framed != KNURL_OK)
      return framed;
    if (length_present && (length.high || length.low > body_limit)) {
      plan->disposition = KNURL_REQUEST_REPLY;
      const char message[] = "Request body is too large\n";
      return knurl_response_bytes(response, 413, "text/plain",
                                  {message, sizeof(message) - 1}, error);
    }
    // Knurl validates transfer framing before admitting request headers.
    knurl_bytes transfer{};
    knurl_request_header_first(request, "Transfer-Encoding", &transfer,
                               nullptr);
    // Chunked uploads reserve their route maximum. Keep the reservation until
    // a disconnected worker retires and its request storage can be freed.
    const unsigned reservation = length_present    ? length.low
                                 : transfer.length ? body_limit
                                                   : 0;
    if (app.active_http == http_requests ||
        reservation > aggregate_body_limit - app.reserved_body_bytes) {
      plan->disposition = KNURL_REQUEST_REPLY;
      return unavailable(response, 503, error);
    }
    auto state = std::make_unique<job>(app, reservation);
    state->body.reserve(reservation);
    state->response = response;
    state->method = copy(knurl_request_method_token(request));
    state->target = std::move(target);
    state->route = route;
    state->type = header(request, "Content-Type");
    const auto encoding = content_encoding(request, state->encoding, error);
    if (encoding != KNURL_OK)
      return encoding;
    state->identity = tenant(*identity, app);
    if (state->identity.empty())
      return KNURL_IO;
    knurl_body_policy_init_stream(&plan->body);
    plan->body.max_bytes.low = body_limit;
    plan->on_body = body;
    plan->on_body_end = complete;
    plan->on_writable = writable;
    plan->on_close = close;
    plan->userdata = state.release();
    return KNURL_OK;
  } catch (const std::bad_alloc &) {
    return KNURL_NOMEM;
  }
}
} // namespace

ailo_status runtime::open_voice(knurl_task *task, ailo_error *error,
                                const std::atomic<bool> *closing) {
  struct acquisition {
    knurl_task *task;
    const std::atomic<bool> *closing;
    bool cancelled() const {
      return knurl_task_cancelled(task) || (closing && closing->load());
    }
  } setup{task, closing};
  std::unique_lock<std::timed_mutex> lock(tts_mutex, std::defer_lock);
  // An admitted HTTP or Speak task can leave while another loads the voice.
  while (!setup.cancelled() &&
         !lock.try_lock_for(std::chrono::milliseconds(50))) {
  }
  if (setup.cancelled())
    return ailo_error_set(error, AILO_CANCELLED, "Speech setup cancelled");
  if (voice)
    return AILO_OK;
  ailo_tts_model_config config{};
  config.source.local_path = options.tts_model;
  config.source.offline = options.offline;
  config.source.progress = [](void *user, unsigned, unsigned, ailo_u64,
                              ailo_u64) {
    return static_cast<acquisition *>(user)->cancelled() ? 0 : 1;
  };
  config.source.user_data = &setup;
  config.speaker = options.speaker;
  ailo_tts_model *raw = nullptr;
  const auto status = ailo_tts_model_open(&config, &raw, error);
  if (status == AILO_OK)
    voice.reset(raw);
  if (setup.cancelled())
    return ailo_error_set(error, AILO_CANCELLED, "Speech setup cancelled");
  return status;
}

knurl_status register_http(knurl_router *router, knurl_auth *auth, runtime &app,
                           knurl_error *error) {
  knurl_route_config config;
  knurl_route_config_init(&config);
  // Keep the raw-segment match in sync with ailo_route_for_target.
  config.path = app.options.has_vision() ? "^/.*$" : "^/(v|%76)(1|%31)(/.*)?$";
  config.path_kind = KNURL_PATH_REGEX;
  config.methods = KNURL_HTTP_METHODS_ALL;
  config.on_headers = headers;
  config.userdata = &app;
  knurl_route *route = nullptr;
  const auto status = knurl_router_route(router, &config, &route, error);
  return status == KNURL_OK ? knurl_route_set_auth(route, auth, error) : status;
}
} // namespace ailo::server
