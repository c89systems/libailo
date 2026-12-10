/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/audio_ws.h"
#include "ailo/version.h"
#include "ailo_model_defaults.hpp"
#include "ailo_model_internal.hpp"
#include "server.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <openssl/rand.h>
#include <stdexcept>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __GLIBC__
#error "The standalone ailo server requires the musl toolchain"
#endif

namespace ailo::server {
namespace {
void usage(FILE *output) {
  std::fputs(
      "Usage:\n"
      "  ailo serve --tls-cert FILE --tls-key FILE [options]\n"
      "  ailo transcribe [--mic | --mix | FILE] [options] (alias: tx)\n"
      "  ailo key init STORE\n"
      "  ailo key set STORE ID    Create or replace this client's key\n"
      "  ailo key revoke STORE ID\n"
      "  ailo --version\n"
      "  ailo --build-info\n\n"
      "Serve options:\n"
      "  --bind ADDRESS --port PORT --tls-name DOMAIN\n"
      "  --auth-store DIRECTORY (default ./auth-state)\n"
      "  --oauth-issuer HTTPS_URL --oauth-audience AUDIENCE --oauth-scope "
      "SCOPE\n"
      "  --oauth-jwks-uri HTTPS_URL --oauth-ca-file FILE\n"
      "  --model GGUF --model-id NAME --tts-model TMOD --tts-voice SPEAKER\n"
      "  --asr-model GGUF --asr-language LANGUAGE --asr-vad-model GGUF\n"
      "  --asr-diarization [--asr-diarization-model GGUF]\n"
      "  --asr-punctuation DIRECTORY (punctuation.mnn and vocab.gguf)\n"
      "  --audio-setup-timeout SECONDS (default 300)\n"
      "  --rfdetr-model GGUF --yolo26-model MNN\n"
      "  --state-path ABSOLUTE_PATH --store-key ABSOLUTE_FILE --offline\n",
      output);
}

bool parse(int argc, char **argv, settings &options) {
  struct option {
    std::string_view flag;
    const char *settings::*member;
  };
  constexpr option strings[] = {
      {"--bind", &settings::bind},
      {"--tls-name", &settings::tls_name},
      {"--tls-cert", &settings::cert},
      {"--tls-key", &settings::key},
      {"--auth-store", &settings::auth_store},
      {"--oauth-issuer", &settings::issuer},
      {"--oauth-audience", &settings::audience},
      {"--oauth-jwks-uri", &settings::jwks},
      {"--oauth-ca-file", &settings::oauth_ca},
      {"--oauth-scope", &settings::oauth_scope},
      {"--model", &settings::model},
      {"--model-id", &settings::model_id},
      {"--tts-model", &settings::tts_model},
      {"--tts-voice", &settings::speaker},
      {"--asr-model", &settings::asr_model},
      {"--asr-language", &settings::asr_language},
      {"--asr-vad-model", &settings::asr_vad},
      {"--asr-diarization-model", &settings::asr_diarization},
      {"--asr-punctuation", &settings::asr_punctuation},
      {"--rfdetr-model", &settings::rfdetr_model},
      {"--yolo26-model", &settings::yolo26_model},
      {"--state-path", &settings::state_path},
      {"--store-key", &settings::store_key},
  };
  for (int i = 2; i < argc; ++i) {
    const std::string_view flag(argv[i]);
    if (flag == "--offline") {
      options.offline = true;
      continue;
    }
    if (flag == "--asr-diarization") {
      options.diarize = true;
      continue;
    }
    if (++i == argc || !*argv[i] ||
        std::string_view(argv[i]).substr(0, 2) == "--")
      return false;
    if (flag == "--port" || flag == "--audio-setup-timeout") {
      const std::string_view value(argv[i]);
      unsigned number = 0;
      const auto result =
          std::from_chars(value.data(), value.data() + value.size(), number);
      if (result.ec != std::errc{} || result.ptr != value.data() + value.size())
        return false;
      if (flag == "--port") {
        if (number > 65535)
          return false;
        options.port = static_cast<unsigned short>(number);
      } else {
        if (!number || number > 3600)
          return false;
        options.audio_setup_seconds = number;
      }
      continue;
    }
    bool found = false;
    for (const auto &entry : strings)
      if (entry.flag == flag) {
        options.*entry.member = argv[i];
        found = true;
        break;
      }
    if (!found)
      return false;
  }
  if (!options.cert || !options.key)
    return false;
  const std::string_view model(options.model_id);
  if (model == "." || model == ".." ||
      std::any_of(model.begin(), model.end(), [](unsigned char ch) {
        // Knurl validates the decoded path, so escaping these is insufficient.
        return ch == '/' || ch == '\\' || ch == ':' || ch == '?' || ch == '%' ||
               ch < 32 || ch == 127;
      })) {
    std::fputs("ailo: --model-id must be one addressable URL path segment\n",
               stderr);
    return false;
  }
  return options.issuer
             ? options.audience && options.oauth_scope && !options.auth_store
             : !options.audience && !options.jwks && !options.oauth_ca &&
                   !options.oauth_scope;
}

knurl_status ready(knurl_server *server, const knurl_process_context *, void *,
                   knurl_error *error) {
  knurl_bound_listener listener{};
  const auto status = knurl_server_listener_at(server, 0, &listener, error);
  if (status != KNURL_OK)
    return status;
  return std::printf("ailo listening on port %u\n", unsigned(listener.port)) >
                     0 &&
                 std::fflush(stdout) == 0
             ? KNURL_OK
             : KNURL_IO;
}

knurl_status start_worker(knurl_server *server, const knurl_process_context *,
                          void *opaque, knurl_error *error) {
  knurl_task_pool_config config;
  knurl_task_pool_config_init(&config);
  config.threads = 6;
  config.max_tasks = http_requests;
  auto &app = *static_cast<runtime *>(opaque);
  ailo_error diagnostic{};
  auto model = ailo_client_default_config();
  model.source.local_path = app.options.model;
  model.source.offline = app.options.offline;
  model.source = model::with_default(model.source, model::server_text_default);
  model.model_id = app.options.model_id;
  if (app.inference.configure(model, app.options.state_path,
                              app.options.store_key, &diagnostic) != AILO_OK) {
    std::fprintf(stderr, "ailo: inference setup failed: %s\n",
                 diagnostic.message);
    return KNURL_STATE;
  }
  if (app.options.has_vision()) {
    if (app.open_vision(&diagnostic) != AILO_OK) {
      std::fprintf(stderr, "ailo: vision setup failed: %s\n",
                   diagnostic.message);
      return KNURL_STATE;
    }
  }
  const auto status = knurl_task_pool_new(server, &config, &app.pool, error);
  if (status != KNURL_OK)
    return status;
  config.threads = audio_sessions;
  config.max_tasks = audio_sessions;
  return knurl_task_pool_new(server, &config, &app.audio_pool, error);
}

int finish_worker(knurl_server *, const knurl_process_context *, void *opaque) {
  // The terminal hook runs after libknurl has joined the request workers.
  // Release Pouch's writer lease before the fork exits.
  static_cast<runtime *>(opaque)->inference = {};
  return 0;
}

std::string bearer_realm(const char *store) {
  // Knurl authenticates the store. Ailo's random realm survives credential
  // rotation and moves with that store, independently of its path or client
  // IDs.
  constexpr char name[] = "ailo-tenant-id";
  std::array<char, 32> id{};
  const std::unique_ptr<char, decltype(&std::free)> absolute(
      realpath(store, nullptr), std::free);
  if (!absolute)
    model::io_failure("Cannot resolve the Bearer store directory");
  auto root = model::directory(absolute.get(), false);
  auto key = model::existing_file(root.get(), name);
  if (!key) {
    model::plan policy{};
    policy.lock_name = ".ailo-tenant.lock";
    policy.connect_ms = 15000;
    const model::publication_lock lock(root.get(), policy);
    key = model::existing_file(root.get(), name);
    if (!key) {
      if (RAND_bytes(reinterpret_cast<unsigned char *>(id.data()), id.size()) !=
          1)
        throw std::runtime_error("Cannot generate the Bearer store identity");
      model::partial_file partial(root.get(), name);
      ssize_t n;
      do {
        n = write(partial.get(), id.data(), id.size());
      } while (n == -1 && errno == EINTR);
      if (n != static_cast<ssize_t>(id.size()))
        throw std::runtime_error("Cannot write the Bearer store identity");
      partial.publish(name);
      return {id.data(), id.size()};
    }
  }
  struct stat info{};
  if (fstat(key.get(), &info) || !S_ISREG(info.st_mode) ||
      info.st_uid != geteuid() || (info.st_mode & 077) || info.st_nlink != 1 ||
      info.st_size != static_cast<off_t>(id.size()))
    throw std::runtime_error("Invalid Bearer store identity file");
  ssize_t n;
  do {
    n = read(key.get(), id.data(), id.size());
  } while (n == -1 && errno == EINTR);
  if (n != static_cast<ssize_t>(id.size()))
    throw std::runtime_error("Cannot read the Bearer store identity");
  return {id.data(), id.size()};
}

knurl_status serve(const settings &options, knurl_error *error) {
  runtime app(options);
  const char *auth_path =
      options.auth_store ? options.auth_store : "auth-state";
  knurl_auth_config auth_config;
  knurl_auth_config_init(&auth_config);
  auth_config.name = auth_policy;
  knurl_auth_json *raw_store = nullptr;
  if (options.issuer) {
    auth_config.method = KNURL_AUTH_MACHINE;
    auth_config.oidc.issuer = options.issuer;
    auth_config.oidc.audience = options.audience;
    auth_config.oidc.jwks_uri = options.jwks;
    auth_config.oidc.ca_file = options.oauth_ca;
    auth_config.oidc.scope = options.oauth_scope;
  } else {
    const auto status = knurl_auth_json_open(auth_path, &raw_store, error);
    if (status != KNURL_OK)
      return status;
    auth_config.method = KNURL_AUTH_BEARER;
    auth_config.json = raw_store;
  }
  const std::unique_ptr<knurl_auth_json, decltype(&knurl_auth_json_close)>
      store(raw_store, knurl_auth_json_close);
  if (store) {
    try {
      app.auth_realm = bearer_realm(auth_path);
    } catch (const std::exception &problem) {
      error->status = KNURL_IO;
      std::snprintf(error->message, sizeof(error->message), "%s",
                    problem.what());
      return KNURL_IO;
    }
  }
  knurl_auth *raw_auth = nullptr;
  auto status = knurl_auth_new(&auth_config, &raw_auth, error);
  if (status != KNURL_OK)
    return status;
  const std::unique_ptr<knurl_auth, decltype(&knurl_auth_close)> auth(
      raw_auth, knurl_auth_close);

  knurl_server_config config;
  knurl_listener_config listener;
  knurl_tls_identity tls;
  knurl_server_config_init(&config);
  knurl_listener_config_init(&listener);
  knurl_tls_identity_init(&tls);
  const char *hosts[] = {options.tls_name};
  listener.bind = options.bind;
  listener.port = options.port;
  listener.kind = KNURL_LISTENER_HTTPS;
  tls.mode = KNURL_TLS_MANUAL;
  tls.domains = hosts;
  tls.domain_count = 1;
  tls.certificate.kind = KNURL_MATERIAL_FILE;
  tls.certificate.path = options.cert;
  tls.private_key.kind = KNURL_MATERIAL_FILE;
  tls.private_key.path = options.key;
  config.listeners = &listener;
  config.listener_count = 1;
  config.tls.identities = &tls;
  config.tls.identity_count = 1;
  config.workers.count = 1;
  config.workers.affinity_disabled = 1;
  config.http.backend_quiet = 1;
  // Cold model preparation and non-streaming inference can run for longer
  // than the generic HTTP deadline. Transport progress limits still apply.
  config.timeouts.deferred_response.disabled = 1;
  // Receive a full TLS plaintext record in one HTTP body callback.
  config.io.chunk_bytes = 16 * 1024;
  config.limits.websocket_max_frame_bytes = AILO_AUDIO_WS_MAX_EVENT_BYTES;
  config.signals.mode = KNURL_SIGNALS_LIBRARY;
  config.callbacks.on_parent_ready = ready;
  config.callbacks.on_worker_start = start_worker;
  config.callbacks.on_worker_exit = finish_worker;
  config.callbacks.userdata = &app;

  knurl_server *server = nullptr;
  status = knurl_server_new(&config, &server, error);
  if (status == KNURL_OK)
    status =
        register_audio(knurl_server_router(server), auth.get(), app, error);
  if (status == KNURL_OK)
    status = register_http(knurl_server_router(server), auth.get(), app, error);
  if (status == KNURL_OK) {
    knurl_run_result result{};
    status = knurl_server_run(server, &result, error);
  }
  if (server)
    knurl_server_destroy(server, nullptr);
  return status;
}

knurl_status key(std::string_view op, const char *directory, const char *id,
                 knurl_error *error) {
  if (op == "init")
    return knurl_auth_json_init(directory, error);
  knurl_auth_json *raw = nullptr;
  auto status = knurl_auth_json_open(directory, &raw, error);
  if (status != KNURL_OK)
    return status;
  const std::unique_ptr<knurl_auth_json, decltype(&knurl_auth_json_close)>
      store(raw, knurl_auth_json_close);
  if (op == "revoke")
    return knurl_auth_json_revoke_bearer(store.get(), auth_policy, id, error);
  char token[KNURL_AUTH_BEARER_KEY_CAPACITY];
  status =
      knurl_auth_json_issue_bearer(store.get(), auth_policy, id, token, error);
  if (status == KNURL_OK &&
      (std::puts(token) == EOF || std::fflush(stdout) != 0))
    return KNURL_IO;
  return status;
}
} // namespace

bool cpu_supported() {
  // Keep the ISA check in the baseline-compiled CLI, before inference can
  // call the optimized GGML backend. The OS or VM can mask AVX features.
  return __builtin_cpu_supports("sse4.2") && __builtin_cpu_supports("avx") &&
         __builtin_cpu_supports("avx2") && __builtin_cpu_supports("bmi2") &&
         __builtin_cpu_supports("fma") && __builtin_cpu_supports("f16c");
}
} // namespace ailo::server

int main(int argc, char **argv) {
  using namespace ailo::server;
  const std::string_view command(argc > 1 ? argv[1] : "--help");
  if (argc <= 2 && command == "--help") {
    usage(stdout);
    return 0;
  }
  if (argc == 2 && command == "--version") {
    std::puts(AILO_VERSION);
    return 0;
  }
  if (argc == 2 && command == "--build-info") {
    std::printf("target=%s\nserver_dependencies_sha256=%s\n",
                AILO_SERVER_TARGET, AILO_SERVER_LOCK_SHA);
    return 0;
  }
  if (command == "transcribe" || command == "tx")
    return transcribe_command(argc, argv);
  knurl_error error{};
  knurl_status status;
  if (command == "serve") {
    if (!cpu_supported()) {
      std::fputs("ailo serve requires SSE4.2, AVX, AVX2, BMI2, FMA and F16C\n",
                 stderr);
      return 2;
    }
    settings config;
    if (!parse(argc, argv, config)) {
      usage(stderr);
      return 2;
    }
    status = serve(config, &error);
  } else if (command == "key" && (argc == 4 || argc == 5)) {
    const std::string_view op(argv[2]);
    if ((argc == 4 && op != "init") ||
        (argc == 5 && op != "set" && op != "revoke")) {
      usage(stderr);
      return 2;
    }
    status = key(op, argv[3], argc == 5 ? argv[4] : nullptr, &error);
  } else {
    usage(stderr);
    return 2;
  }
  if (status != KNURL_OK)
    std::fprintf(stderr, "ailo: %s (%d)\n",
                 error.message[0] ? error.message : "operation failed",
                 int(status));
  return status == KNURL_OK ? 0 : 1;
}
