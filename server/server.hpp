/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_SERVER_HPP
#define AILO_SERVER_HPP
#include "ailo/routes.h"
#include "ailo_serving_internal.hpp"

#include <atomic>
#include <knurl/knurl.h>
#include <memory>
#include <mutex>
#include <string>

namespace ailo::server {
inline constexpr const char *auth_policy = "ailo";
inline constexpr unsigned audio_sessions = 6;
inline constexpr unsigned http_requests = 16;

bool cpu_supported();
int transcribe_command(int, char **);

struct settings {
  const char *bind = "127.0.0.1";
  const char *tls_name = "localhost";
  const char *cert = nullptr;
  const char *key = nullptr;
  const char *auth_store = nullptr;
  const char *issuer = nullptr;
  const char *audience = nullptr;
  const char *jwks = nullptr;
  const char *oauth_ca = nullptr;
  const char *oauth_scope = nullptr;
  const char *model = nullptr;
  const char *model_id = "ailo";
  const char *tts_model = nullptr;
  const char *speaker = nullptr;
  const char *asr_model = nullptr;
  const char *asr_language = nullptr;
  const char *asr_vad = nullptr;
  const char *asr_diarization = nullptr;
  const char *asr_punctuation = nullptr;
  const char *rfdetr_model = nullptr;
  const char *yolo26_model = nullptr;
  const char *state_path = nullptr;
  const char *store_key = nullptr;
  unsigned short port = 8443;
  unsigned audio_setup_seconds = 300;
  bool offline = false;
  bool diarize = false;
  bool has_vision() const { return rfdetr_model || yolo26_model; }
};

struct runtime {
  explicit runtime(const settings &options) : options(options) {}
  const settings options;
  std::string auth_realm;
  knurl_task_pool *pool = nullptr; // Owner loop only, owned by libknurl.
  unsigned active_http = 0;
  unsigned reserved_body_bytes = 0;
  client::serving_resources inference;
  // An idle live stream holds a worker. Reserve HTTP capacity independently.
  knurl_task_pool *audio_pool = nullptr;
  unsigned active_audio = 0;
  std::timed_mutex tts_mutex;
  std::unique_ptr<ailo_tts_model, decltype(&ailo_tts_model_close)> voice{
      nullptr, ailo_tts_model_close};
  ailo_status open_voice(knurl_task *, ailo_error *,
                         const std::atomic<bool> *closing = nullptr);
  std::unique_ptr<ailo_vision_rfdetr, decltype(&ailo_vision_rfdetr_destroy)>
      rfdetr{nullptr, ailo_vision_rfdetr_destroy};
  std::unique_ptr<ailo_vision_yolo26, decltype(&ailo_vision_yolo26_destroy)>
      yolo26{nullptr, ailo_vision_yolo26_destroy};
  std::unique_ptr<ailo_roboflow_handler,
                  decltype(&ailo_roboflow_handler_destroy)>
      vision{nullptr, ailo_roboflow_handler_destroy};
  ailo_status open_vision(ailo_error *);
};

knurl_status register_http(knurl_router *, knurl_auth *, runtime &,
                           knurl_error *);
knurl_status register_audio(knurl_router *, knurl_auth *, runtime &,
                            knurl_error *);
} // namespace ailo::server
#endif
