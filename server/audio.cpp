/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "server.hpp"

#include "ailo/audio_ws.h"
#include "ailo_audio_ws_internal.hpp"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <utility>

namespace ailo::server {
namespace {
constexpr size_t input_messages = 32;
constexpr size_t output_bytes = 32768;
static_assert(output_bytes >= AILO_AUDIO_WS_MAX_EVENT_BYTES + 14);
using clock_type = std::chrono::steady_clock;

struct message {
  ailo_audio_ws_kind kind;
  std::string bytes;
  bool interrupt;
};

struct connection {
  connection(runtime &app, bool speak)
      : app(app), speak(speak), loading_voice(speak) {}
  runtime &app;
  const bool speak;

  // The owner loop holds the Knurl handles and assembles one bounded message.
  knurl_websocket *socket = nullptr;
  knurl_task *admitted = nullptr;
  knurl_timer *setup_timer = nullptr;
  bool setup_complete = false;
  clock_type::time_point setup_deadline, setup_ping;
  std::string fragment;
  ailo_audio_ws_kind fragment_kind = AILO_AUDIO_WS_TEXT;

  std::mutex mutex;
  std::condition_variable changed;
  std::deque<message> input;
  bool paused = false;
  bool disconnected = false;
  bool loading_voice;
  std::atomic<bool> close_during_setup{false};
  size_t writable = 0;
  size_t generation = 0;
  ailo_audio_ws *engine = nullptr; // Lifetime protected during interrupt.
  bool producing = false;

  // Only the inference thread accesses these while its task is running.
  knurl_task *task = nullptr;
  size_t producing_generation = 0;
  bool completed = false;

  bool cancelled() const { return disconnected || knurl_task_cancelled(task); }
  bool superseded() const {
    return producing && producing_generation != generation;
  }

  void stop_setup_timer() {
    if (setup_timer)
      knurl_timer_cancel(setup_timer);
  }

  bool expire_setup(clock_type::time_point now) {
    if (setup_complete || now < setup_deadline)
      return false;
    constexpr char reason[] = "Audio setup timed out";
    if (knurl_websocket_close(socket, 1013, {reason, sizeof(reason) - 1},
                              nullptr) == KNURL_OK)
      stop_setup_timer();
    return true;
  }

  template <class Action> knurl_status call(Action action) {
    struct operation {
      connection &self;
      Action &run;
    } op{*this, action};
    return knurl_task_call(
        task,
        [](void *user, knurl_error *error) -> knurl_status {
          auto &op = *static_cast<operation *>(user);
          return op.self.socket ? op.run(op.self.socket, error)
                                : KNURL_CANCELLED;
        },
        &op, nullptr);
  }

  static int send(void *user, ailo_audio_ws_kind kind, const void *bytes,
                  size_t size) {
    auto &self = *static_cast<connection *>(user);
    const auto opcode = kind == AILO_AUDIO_WS_TEXT ? KNURL_WEBSOCKET_TEXT
                                                   : KNURL_WEBSOCKET_BINARY;
    for (;;) {
      size_t observed;
      {
        std::lock_guard<std::mutex> lock(self.mutex);
        if (self.cancelled() || self.superseded())
          return 0;
        observed = self.writable;
      }
      const auto status =
          self.call([&](knurl_websocket *wire, knurl_error *error) {
            {
              std::lock_guard<std::mutex> lock(self.mutex);
              if (self.superseded())
                return KNURL_CANCELLED;
            }
            if (self.expire_setup(clock_type::now()))
              return KNURL_CANCELLED;
            const auto sent =
                knurl_websocket_send(wire, opcode, bytes, size, error);
            // Both engines send Metadata as their first output. Fence it
            // against expiry in the same owner-loop operation as enqueue.
            if (sent == KNURL_OK && !self.setup_complete) {
              self.setup_complete = true;
              self.stop_setup_timer();
            }
            return sent;
          });
      if (status != KNURL_AGAIN)
        return status == KNURL_OK ? 1 : status == KNURL_CANCELLED ? 0 : -1;
      std::unique_lock<std::mutex> lock(self.mutex);
      while (!self.cancelled() && !self.superseded() &&
             observed == self.writable)
        self.changed.wait_for(lock, std::chrono::seconds(1));
    }
  }

  static int finish(void *user) {
    auto &self = *static_cast<connection *>(user);
    const auto status =
        self.call([](knurl_websocket *wire, knurl_error *error) {
          return knurl_websocket_close(wire, 1000, {nullptr, 0}, error);
        });
    self.completed = status == KNURL_OK;
    return self.completed ? 1 : status == KNURL_CANCELLED ? 0 : -1;
  }

  static int progress(void *user, unsigned, unsigned, ailo_u64, ailo_u64) {
    const auto &self = *static_cast<connection *>(user);
    return !knurl_task_cancelled(self.task);
  }

  ailo_status open_listener(const ailo_audio_ws_transport &wire,
                            ailo_audio_ws **session, ailo_error *error) {
    const auto &settings = app.options;
    ailo_artifact_source recognizer{}, vad{}, diarization{}, punctuation{},
        vocabulary{};
    auto config = ailo_speech_receiver_default_config();
    config.backend = AILO_BACKEND_CPU;
    config.language = settings.asr_language;
    config.offline = settings.offline;
    config.progress = progress;
    config.progress_user_data = this;
    if (settings.asr_model) {
      recognizer.local_path = settings.asr_model;
      config.recognizer = &recognizer;
    }
    if (settings.asr_vad) {
      vad.local_path = settings.asr_vad;
      config.vad = &vad;
    }
    config.enable_diarization = settings.diarize || settings.asr_diarization;
    if (settings.asr_diarization) {
      diarization.local_path = settings.asr_diarization;
      config.diarization = &diarization;
    }
    std::string model, vocab;
    if (settings.asr_punctuation) {
      model = std::string(settings.asr_punctuation) + "/punctuation.mnn";
      vocab = std::string(settings.asr_punctuation) + "/vocab.gguf";
      punctuation.local_path = model.c_str();
      vocabulary.local_path = vocab.c_str();
      config.enable_punctuation = 1;
      config.punctuation_model = &punctuation;
      config.punctuation_vocabulary = &vocabulary;
    }
    ailo_routes routes{};
    routes.listen = &config;
    return ailo_routes_audio_open(&routes, AILO_LISTEN_WS_PATH, &wire, session,
                                  error);
  }

  ailo_status open(ailo_audio_ws **session, ailo_error *error) {
    const ailo_audio_ws_transport transport{this, send, finish};
    if (!speak)
      return open_listener(transport, session, error);
    ailo_speak_ws_config config{};
    config.model = app.voice.get();
    ailo_routes routes{};
    routes.speak = &config;
    return ailo_routes_audio_open(&routes, AILO_SPEAK_WS_PATH, &transport,
                                  session, error);
  }

  knurl_status run() {
    ailo_error error{};
    ailo_audio_ws *session = nullptr;
    auto status = AILO_OK;
    if (speak) {
      status = app.open_voice(task, &error, &close_during_setup);
      {
        std::lock_guard<std::mutex> lock(mutex);
        loading_voice = false;
        if (close_during_setup.load())
          return KNURL_OK;
      }
    }
    if (status == AILO_OK)
      status = open(&session, &error);
    if (status != AILO_OK) {
      if (status != AILO_CANCELLED)
        std::fprintf(stderr, "ailo: %s setup failed: %s\n",
                     speak ? "speak" : "listen", error.message);
      return status == AILO_CANCELLED ? KNURL_CANCELLED : KNURL_IO;
    }
    {
      std::lock_guard<std::mutex> lock(mutex);
      engine = session;
    }
    while (!completed) {
      message next{};
      bool resume;
      {
        std::unique_lock<std::mutex> lock(mutex);
        while (input.empty() && !cancelled())
          changed.wait_for(lock, std::chrono::seconds(1));
        if (cancelled())
          return KNURL_CANCELLED;
        next = std::move(input.front());
        input.pop_front();
        resume = std::exchange(paused, false);
        producing = !next.interrupt;
        producing_generation = generation;
      }
      if (resume) {
        const auto result = call([](knurl_websocket *wire, knurl_error *error) {
          return knurl_websocket_resume(wire, error);
        });
        if (result != KNURL_OK)
          return result;
      }
      status = session->receive(session, next.kind, next.bytes.data(),
                                next.bytes.size(), &error);
      {
        std::lock_guard<std::mutex> lock(mutex);
        if (cancelled())
          return KNURL_CANCELLED;
        if (superseded() && status == AILO_CANCELLED)
          status = AILO_OK;
        producing = false;
      }
      if (status != AILO_OK)
        return status == AILO_INVALID_ARGUMENT || status == AILO_INVALID_JSON
                   ? KNURL_INVALID
                   : KNURL_IO;
    }
    return KNURL_OK;
  }
};

void release_if_done(connection *state) {
  if (state->socket || state->admitted || state->setup_timer)
    return;
  --state->app.active_audio;
  delete state;
}

void setup_retired(void *user) {
  auto *state = static_cast<connection *>(user);
  state->setup_timer = nullptr;
  release_if_done(state);
}

void setup_tick(knurl_timer *, void *user) {
  auto &state = *static_cast<connection *>(user);
  if (!state.socket || state.setup_complete ||
      knurl_websocket_state(state.socket) != KNURL_WEBSOCKET_OPEN) {
    state.stop_setup_timer();
    return;
  }
  const auto now = clock_type::now();
  if (state.expire_setup(now) || now < state.setup_ping)
    return;
  // Keep the connection alive during downloads, disk reads, and model loads.
  constexpr char probe[] = "setup";
  if (knurl_websocket_send(state.socket, KNURL_WEBSOCKET_PING, probe,
                           sizeof(probe) - 1, nullptr) == KNURL_OK)
    state.setup_ping = now + std::chrono::seconds(30);
}

void retire(knurl_task *, knurl_status status, const knurl_error *,
            void *user) {
  auto *state = static_cast<connection *>(user);
  state->admitted = nullptr;
  state->stop_setup_timer();
  if (!state->socket) {
    release_if_done(state);
    return;
  }
  if (knurl_websocket_state(state->socket) != KNURL_WEBSOCKET_OPEN)
    return;
  const char *reason =
      status == KNURL_INVALID ? "Invalid audio message" : "Audio stream failed";
  knurl_websocket_close(state->socket, status == KNURL_INVALID ? 1007 : 1011,
                        {reason, std::strlen(reason)}, nullptr);
}

knurl_status work(knurl_task *task, void *user, knurl_error *) {
  auto &self = *static_cast<connection *>(user);
  self.task = task;
  knurl_status status;
  try {
    status = self.run();
  } catch (const std::bad_alloc &) {
    status = KNURL_NOMEM;
  } catch (...) {
    status = KNURL_IO;
  }
  ailo_audio_ws *engine;
  {
    std::lock_guard<std::mutex> lock(self.mutex);
    engine = std::exchange(self.engine, nullptr);
  }
  ailo_audio_ws_destroy(engine);
  return status;
}

knurl_status opened(knurl_websocket *wire, void *user, knurl_error *error) {
  auto &state = *static_cast<connection *>(user);
  knurl_task_config config;
  knurl_task_config_init(&config);
  config.work = work;
  config.retired = retire;
  config.userdata = &state;
  config.timeout_disabled = 1;
  const auto status = knurl_task_pool_submit(state.app.audio_pool, &config,
                                             &state.admitted, error);
  if (status == KNURL_AGAIN) {
    constexpr char busy[] = "Audio workers are busy";
    return knurl_websocket_close(wire, 1013, {busy, sizeof(busy) - 1}, error);
  }
  if (status != KNURL_OK)
    return status;
  const auto timeout =
      std::chrono::seconds(state.app.options.audio_setup_seconds);
  const auto now = clock_type::now();
  state.setup_deadline = now + timeout;
  state.setup_ping = now + std::min(timeout / 4, std::chrono::seconds(30));
  return knurl_loop_timer(knurl_websocket_loop(wire), 1000, 1000, setup_tick,
                          setup_retired, &state, &state.setup_timer, error);
}

knurl_status frame(knurl_websocket *wire, knurl_websocket_opcode opcode,
                   int final, knurl_bytes bytes, void *user,
                   knurl_error *error) {
  auto &state = *static_cast<connection *>(user);
  if (opcode != KNURL_WEBSOCKET_CONTINUATION)
    state.fragment_kind = opcode == KNURL_WEBSOCKET_TEXT ? AILO_AUDIO_WS_TEXT
                                                         : AILO_AUDIO_WS_BINARY;
  const size_t limit = state.fragment_kind == AILO_AUDIO_WS_TEXT
                           ? AILO_AUDIO_WS_MAX_TEXT_BYTES
                           : AILO_TRANSCRIPTION_MAX_PACKET_BYTES;
  if (bytes.length > limit - state.fragment.size())
    return knurl_websocket_close(wire, 1009, {nullptr, 0}, error);
  try {
    const auto *data = static_cast<const char *>(bytes.data);
    if (!final) {
      if (bytes.length)
        state.fragment.append(data, bytes.length);
      return KNURL_OK;
    }
    message received{state.fragment_kind, state.fragment, false};
    if (bytes.length)
      received.bytes.append(data, bytes.length);
    const auto interrupt = state.speak && received.kind == AILO_AUDIO_WS_TEXT
                               ? audio_ws::parse_interrupt(received.bytes)
                               : audio_ws::interrupt::none;
    received.interrupt = interrupt != audio_ws::interrupt::none;
    bool overloaded = false;
    {
      std::unique_lock<std::mutex> lock(state.mutex);
      if (state.close_during_setup.load())
        return KNURL_OK;
      if (state.loading_voice && interrupt == audio_ws::interrupt::close) {
        // Close on the owner loop even if setup is between progress calls.
        // Cancel only this connection's acquisition.
        state.close_during_setup.store(true);
        state.fragment.clear();
        lock.unlock();
        return knurl_websocket_close(wire, 1000, {nullptr, 0}, error);
      }
      if (received.interrupt) {
        // Clear invalidates queued speech and wakes a send waiting on output
        // capacity. Preserve accepted Clear acknowledgments in wire order.
        const auto first =
            std::remove_if(state.input.begin(), state.input.end(),
                           [](const message &item) { return !item.interrupt; });
        state.input.erase(first, state.input.end());
      }
      if (state.input.size() == input_messages) {
        if (!state.speak) {
          state.paused = true;
          return KNURL_AGAIN;
        }
        // Pausing Speak would leave Clear and Close behind an unread data
        // frame while its worker waits for the caller to drain PCM output.
        overloaded = true;
        state.disconnected = true;
        if (state.engine)
          ailo_audio_ws_interrupt(state.engine);
      } else {
        if (received.interrupt) {
          ++state.generation;
          if (state.producing && state.engine)
            ailo_audio_ws_interrupt(state.engine);
        }
        state.input.push_back(std::move(received));
      }
    }
    state.fragment.clear();
    state.changed.notify_one();
    if (overloaded) {
      constexpr char reason[] = "Speak input queue is full";
      return knurl_websocket_close(wire, 1013, {reason, sizeof(reason) - 1},
                                   error);
    }
    return KNURL_OK;
  } catch (const std::bad_alloc &) {
    return KNURL_NOMEM;
  }
}

void writable(knurl_websocket *, void *user) {
  auto &state = *static_cast<connection *>(user);
  {
    std::lock_guard<std::mutex> lock(state.mutex);
    ++state.writable;
  }
  state.changed.notify_one();
}

void closed(knurl_websocket *, const knurl_websocket_outcome *, void *user) {
  auto *state = static_cast<connection *>(user);
  state->socket = nullptr;
  state->stop_setup_timer();
  {
    std::lock_guard<std::mutex> lock(state->mutex);
    state->disconnected = true;
    if (state->engine)
      ailo_audio_ws_interrupt(state->engine);
  }
  state->changed.notify_one();
  if (state->admitted)
    knurl_task_cancel(state->admitted, nullptr);
  release_if_done(state);
}

knurl_status reply(knurl_request *request, knurl_request_plan *plan, int status,
                   const char *text, knurl_error *error) {
  plan->disposition = KNURL_REQUEST_REPLY;
  return knurl_response_bytes(knurl_request_response(request), status,
                              "text/plain", {text, std::strlen(text)}, error);
}

template <bool Speak>
knurl_status headers(knurl_request *request, knurl_request_plan *plan,
                     void *user, knurl_error *error) {
  auto &app = *static_cast<runtime *>(user);
  const auto *identity = knurl_request_auth(request);
  const auto expected =
      app.options.issuer ? KNURL_AUTH_MACHINE : KNURL_AUTH_BEARER;
  if (!identity || identity->method != expected || !identity->subject[0])
    return KNURL_STATE;
  if constexpr (Speak) {
    const auto raw = knurl_request_query(request);
    if (raw.length &&
        !audio_ws::supports_speak_query(
            {static_cast<const char *>(raw.data), raw.length}, "kokoro"))
      return reply(request, plan, 400, "Unsupported Speak query options\n",
                   error);
  }
  if (app.active_audio == audio_sessions)
    return reply(request, plan, 503, "Audio workers are busy\n", error);
  try {
    auto state = std::make_unique<connection>(app, Speak);
    knurl_websocket_config config;
    knurl_websocket_config_init(&config);
    config.max_frame_bytes = AILO_AUDIO_WS_MAX_EVENT_BYTES;
    config.max_message_bytes = config.max_frame_bytes;
    config.output_queue_bytes = output_bytes;
    config.on_open = opened;
    config.on_frame = frame;
    config.on_writable = writable;
    config.on_close = closed;
    config.userdata = state.get();
    const auto status =
        knurl_websocket_accept(request, &config, &state->socket, error);
    if (status == KNURL_INVALID)
      return reply(request, plan, 400, "Invalid WebSocket handshake\n", error);
    if (status != KNURL_OK)
      return status;
    plan->disposition = KNURL_REQUEST_WEBSOCKET;
    ++app.active_audio;
    state.release();
    return KNURL_OK;
  } catch (const std::bad_alloc &) {
    return KNURL_NOMEM;
  }
}
} // namespace

knurl_status register_audio(knurl_router *router, knurl_auth *auth,
                            runtime &app, knurl_error *error) {
  const struct {
    const char *path;
    knurl_headers_fn open;
  } routes[] = {{AILO_SPEAK_WS_PATH, headers<true>},
                {AILO_LISTEN_WS_PATH, headers<false>}};
  for (const auto &audio : routes) {
    knurl_route_config config;
    knurl_route_config_init(&config);
    config.path = audio.path;
    config.methods = KNURL_HTTP_METHODS_GET;
    config.on_headers = audio.open;
    config.userdata = &app;
    knurl_route *route = nullptr;
    auto status = knurl_router_route(router, &config, &route, error);
    if (status == KNURL_OK)
      status = knurl_route_set_auth(route, auth, error);
    if (status != KNURL_OK)
      return status;
  }
  return KNURL_OK;
}
} // namespace ailo::server
