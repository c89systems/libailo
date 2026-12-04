/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_decimal_internal.hpp"
#include "ailo_error_internal.h"
#include "ailo_http_exchange_internal.h"
#include "ailo_media_internal.hpp"
#include "ailo_store_internal.hpp"
#include "ailo_tts_encode_internal.hpp"
#include "ailo_tts_http_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))

namespace {
using ailo::client::failure;
using ailo::client::storage::value;
using ailo::tts::audio_encoder;
using ailo::tts::audio_encoding;
constexpr size_t body_limit = 64 * 1024;
constexpr size_t target_limit = 16384;
constexpr size_t text_limit = 4096;

struct handler_state {
  ailo_tts_http_config config;
  ailo::tts::lazy_voice_resolver lazy_resolver;
  ailo::tts::stream_binding bind_stream;
  ailo_tts_http_handler handle;
};

[[noreturn]] void invalid(const char *message) {
  throw failure(AILO_INVALID_ARGUMENT, message);
}

bool supported_field(std::string_view name) {
  return name == "input" || name == "model" || name == "voice" ||
         name == "instructions" || name == "response_format" ||
         name == "speed" || name == "stream_format";
}

value request_body(const ailo_http_request &request) {
  if (!request.body_size)
    invalid("A speech request requires a JSON object");
  value root;
  try {
    root = ailo::client::storage::parse(
        std::string(static_cast<const char *>(request.body), request.body_size),
        body_limit);
  } catch (const failure &error) {
    if (error.status == AILO_NO_MEMORY)
      throw;
    throw failure(AILO_INVALID_JSON, "Invalid speech request JSON");
  }
  if (root.kind != value::object)
    invalid("A speech request requires a JSON object");
  for (const auto &field : root.fields)
    if (!supported_field(field.first))
      invalid("Unknown speech request field");
  return root;
}

std::string_view string_field(const value &root, const char *name,
                              const char *fallback = nullptr) {
  const auto found = root.fields.find(name);
  if (found == root.fields.end() && fallback)
    return fallback;
  if (found == root.fields.end() || found->second.kind != value::string ||
      found->second.text.find('\0') != std::string::npos)
    throw failure(AILO_INVALID_ARGUMENT,
                  std::string("Expected a string for ") + name);
  return found->second.text;
}

ailo_tts_stream_config stream_config(const value &root) {
  ailo_tts_stream_config config{};
  const auto field = root.fields.find("speed");
  if (field == root.fields.end())
    return config;
  double speed = 0;
  if (field->second.kind != value::number ||
      !ailo::parse_decimal(field->second.text, speed) ||
      !std::isfinite(speed) || speed < 0.25 || speed > 4)
    invalid("Speech speed must be a number from 0.25 to 4.0");
  config.speed = static_cast<float>(speed);
  return config;
}

struct speech_output {
  ailo_output_sink sink;
  void *user;
  ailo_api_info &info;
  bool sse;

  int write(const void *p, size_t n) {
    const int accepted = sink(user, p, n);
    if (accepted > 0)
      info.started = 1;
    return accepted;
  }
  int write(std::string_view text) { return write(text.data(), text.size()); }

  static int chunk(void *opaque, const void *data, size_t size) {
    auto &out = *static_cast<speech_output *>(opaque);
    if (!out.sse)
      return out.write(data, size);
    int accepted =
        out.write("data: {\"type\":\"speech.audio.delta\",\"audio\":\"");
    if (accepted > 0)
      ailo::client::media_write_base64(data, size,
                                       [&](const char *bytes, size_t count) {
                                         if (accepted > 0)
                                           accepted = out.write(bytes, count);
                                       });
    return accepted <= 0 ? accepted : out.write("\"}\n\n");
  }

  ailo_status finish(ailo_error *error) {
    if (!sse)
      return AILO_OK;
    // Kokoro has no API token billing. A zero usage object preserves the
    // Speech SSE schema without estimating language or audio tokens.
    const int accepted = write(
        "data: {\"type\":\"speech.audio.done\",\"usage\":{\"input_tokens\":0,"
        "\"output_tokens\":0,\"total_tokens\":0}}\n\n");
    return accepted > 0
               ? AILO_OK
               : ailo_error_set(
                     error, accepted == 0 ? AILO_CANCELLED : AILO_SINK_FAILED,
                     "Could not finish the speech event stream");
  }
};

ailo_status speak(const handler_state &state, const ailo_tts_model *model,
                  std::string_view text, const ailo_tts_stream_config &config,
                  const audio_encoding &encoding, speech_output &out,
                  ailo_error *error) {
  using namespace ailo::tts;
  audio_encoder *raw_encoder = nullptr;
  auto status = encoder_open(encoding.format, speech_output::chunk, &out,
                             &raw_encoder, error);
  if (status != AILO_OK)
    return status;
  const std::unique_ptr<audio_encoder, decltype(&encoder_close)> encoder(
      raw_encoder, encoder_close);

  struct pcm_output {
    audio_encoder *encoder;
    bool received = false;
  } pcm{encoder.get()};
  const auto deliver_pcm = [](void *user, const float *samples, size_t count) {
    auto &output = *static_cast<pcm_output *>(user);
    output.received |= count != 0;
    return encoder_push(output.encoder, samples, count);
  };
  ailo_tts_stream *raw_stream = nullptr;
  status = ailo_tts_stream_open(model, &config, deliver_pcm, &pcm, &raw_stream,
                                error);
  if (status != AILO_OK)
    return status;
  const std::unique_ptr<ailo_tts_stream, decltype(&ailo_tts_stream_close)>
      stream(raw_stream, ailo_tts_stream_close);
  if (state.bind_stream)
    state.bind_stream(state.config.user, stream.get());
  struct release_binding {
    const handler_state &state;
    ~release_binding() {
      if (state.bind_stream)
        state.bind_stream(state.config.user, nullptr);
    }
  } binding{state};
  status = stream->push(stream.get(), text.data(), text.size(), error);
  if (status == AILO_OK)
    status = stream->finish(stream.get(), error);
  if (status != AILO_OK) {
    ailo_error encoder_diagnostic{};
    const auto codec_error = encoder_error(encoder.get(), &encoder_diagnostic);
    if (codec_error == AILO_OK)
      return status;
    return ailo_error_set(error, codec_error, encoder_diagnostic.message);
  }
  // Finishing an encoder can emit a container header even with no PCM.
  if (!pcm.received)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech input produced no audio for this voice");
  status = encoder_finish(encoder.get(), error);
  return status == AILO_OK ? out.finish(error) : status;
}

ailo_status dispatch(void *user, const ailo_http_request *request,
                     ailo_output_sink sink, void *sink_user,
                     ailo_api_info *info, ailo_error *error) {
  const auto &state = *static_cast<handler_state *>(user);
  const auto &config = state.config;
  try {
    if (std::strcmp(request->target, AILO_TTS_HTTP_PATH))
      throw failure(AILO_NOT_FOUND, "Unknown speech endpoint");
    if (std::strcmp(request->method, "POST")) {
      info->allow = "POST";
      info->http_status = 405;
      return ailo_error_set(error, AILO_UNSUPPORTED,
                            "Speech synthesis requires POST");
    }

    const auto body = request_body(*request);
    const auto text = string_field(body, "input");
    const auto count =
        std::count_if(text.begin(), text.end(),
                      [](unsigned char ch) { return (ch & 0xC0) != 0x80; });
    if (!count || static_cast<size_t>(count) > text_limit ||
        text.find_first_not_of(" \t\r\n") == std::string_view::npos)
      invalid("Speech input requires one to 4096 characters");
    ailo::client::require_utf8(text.data(), text.size());
    const auto model = string_field(body, "model");
    const auto voice = string_field(body, "voice");
    if (model.empty() || voice.empty() || model.size() > 256 ||
        voice.size() > 256)
      invalid("Speech model and voice names are required");
    ailo::client::require_utf8(model.data(), model.size());
    ailo::client::require_utf8(voice.data(), voice.size());
    if (!string_field(body, "instructions", "").empty())
      throw failure(AILO_UNSUPPORTED,
                    "Kokoro does not support voice instructions");
    const auto format = string_field(body, "stream_format", "audio");
    if (format != "audio" && format != "sse")
      invalid("Speech stream_format requires audio or sse");
    const auto *encoding =
        ailo::tts::find_encoding(string_field(body, "response_format", "mp3"));
    if (!encoding)
      invalid(
          "Speech response_format requires mp3, opus, aac, flac, wav or pcm");
    const auto options = stream_config(body);

    // These views refer to complete std::string fields. The resolver gets
    // NUL-terminated names and the host controls which models are exposed.
    const ailo_tts_model *engine = nullptr;
    if (state.lazy_resolver) {
      const auto status = state.lazy_resolver(config.user, model.data(),
                                              voice.data(), &engine, error);
      if (status != AILO_OK) {
        info->http_status = ailo::client::api_http_status(status);
        return status;
      }
    } else {
      engine = config.resolve_voice(config.user, model.data(), voice.data());
    }
    if (!engine)
      throw failure(AILO_NOT_FOUND, "Unknown speech model or voice");
    speech_output out{sink, sink_user, *info, format == "sse"};
    info->content_type = out.sse ? "text/event-stream" : encoding->content_type;
    const auto status =
        speak(state, engine, text, options, *encoding, out, error);
    info->http_status =
        out.info.started ? 200 : ailo::client::api_http_status(status);
    return status;
  } catch (const failure &problem) {
    info->http_status = ailo::client::api_http_status(problem.status);
    return ailo_error_set(error, problem.status, problem.what());
  } catch (const std::bad_alloc &) {
    info->http_status = 500;
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech request allocation failed");
  } catch (...) {
    info->http_status = 500;
    return ailo_error_set(error, AILO_INTERNAL_ERROR,
                          "Speech synthesis failed");
  }
}

ailo_status make_handler(ailo_tts_http_config config,
                         ailo::tts::lazy_voice_resolver lazy_resolver,
                         ailo::tts::stream_binding bind_stream,
                         ailo_tts_http_handler **out, ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!out || !(config.resolve_voice || lazy_resolver))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "A voice resolver is required");
  auto *state = new (std::nothrow) handler_state{
      config,
      lazy_resolver,
      bind_stream,
      {nullptr, ailo_tts_http_handler_handle, ailo_tts_http_handler_destroy}};
  if (!state)
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech handler allocation failed");
  state->handle.state = state;
  *out = &state->handle;
  return AILO_OK;
}
} // namespace

ailo_status ailo::tts::http_handler_new(lazy_voice_resolver resolver,
                                        stream_binding bind_stream, void *user,
                                        ailo_tts_http_handler **out,
                                        ailo_error *error) {
  return make_handler({nullptr, user}, resolver, bind_stream, out, error);
}

AILO_PUBLIC ailo_status
ailo_tts_http_handler_new(const ailo_tts_http_config *config,
                          ailo_tts_http_handler **out, ailo_error *error) {
  return make_handler(config ? *config : ailo_tts_http_config{}, nullptr,
                      nullptr, out, error);
}

AILO_PUBLIC ailo_status ailo_tts_http_handler_handle(
    ailo_tts_http_handler *handler, const ailo_http_request *request,
    const ailo_http_transport *transport, ailo_handler_info *info,
    ailo_error *error) {
  if (!handler || !handler->state) {
    if (info)
      *info = {};
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "A speech handler is required");
  }
  const ailo_http_exchange_config config{dispatch, handler->state, body_limit,
                                         target_limit, 0};
  return ailo_http_exchange_run(&config, AILO_OK, request, transport, info,
                                error);
}

AILO_PUBLIC void ailo_tts_http_handler_destroy(ailo_tts_http_handler *handler) {
  if (handler)
    delete static_cast<handler_state *>(handler->state);
}
