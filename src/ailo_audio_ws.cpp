/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/audio_ws.h"
#include "ailo_audio_ws_internal.hpp"
#include "ailo_bounded_json_internal.hpp"
#include "ailo_error_internal.h"
#include "ailo_integer_bridge.hpp"
#include "ailo_store_internal.hpp"
#include "ailo_tts_pcm_internal.h"
#include "ailo_tts_stream_internal.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))

namespace {
using ailo::client::bounded_json;
using ailo::client::failure;
using ailo::client::storage::value;
using tts_ptr =
    std::unique_ptr<ailo_tts_stream, decltype(&ailo_tts_stream_close)>;
using asr_ptr =
    std::unique_ptr<ailo_transcription, decltype(&ailo_transcription_destroy)>;

[[noreturn]] void reject(const char *text) {
  throw failure(AILO_INVALID_ARGUMENT, text);
}

void check(ailo_status status, const ailo_error &error) {
  if (status != AILO_OK)
    throw failure(status, error.message);
}

void delivered(int result) {
  if (result <= 0)
    throw failure(result ? AILO_SINK_FAILED : AILO_CANCELLED,
                  "WebSocket transport rejected the message");
}

value command(const void *data, size_t size) {
  if (!size || size > AILO_AUDIO_WS_MAX_TEXT_BYTES)
    reject("Invalid audio WebSocket control message size");
  value root;
  try {
    root = ailo::client::storage::parse(
        std::string(static_cast<const char *>(data), size),
        AILO_AUDIO_WS_MAX_TEXT_BYTES);
  } catch (const failure &error) {
    if (error.status == AILO_NO_MEMORY)
      throw;
    throw failure(AILO_INVALID_JSON, "Invalid audio WebSocket control JSON");
  }
  if (root.kind != value::object)
    reject("WebSocket control must be a JSON object");
  return root;
}

const std::string &field(const value &root, const char *name) {
  const auto found = root.fields.find(name);
  if (found == root.fields.end() || found->second.kind != value::string ||
      found->second.text.find('\0') != std::string::npos)
    reject("Missing or invalid WebSocket control string");
  const auto &text = found->second.text;
  ailo::client::require_utf8(text.data(), text.size());
  return text;
}

struct session {
  explicit session(const ailo_audio_ws_transport &transport)
      : wire(transport) {}

  ailo_audio_ws_transport wire;
  ailo_audio_ws shell{this, ailo_audio_ws_receive, ailo_audio_ws_interrupt,
                      ailo_audio_ws_destroy};
  ailo_speak_ws_config speak{};
  tts_ptr tts{nullptr, ailo_tts_stream_close};
  asr_ptr asr{nullptr, ailo_transcription_destroy};
  // Only the inference caller replaces the stream. Interrupt briefly
  // locks its lifetime and never waits on model compute or transport I/O.
  std::mutex stream_mutex;
  std::atomic<bool> interrupted{false};
  std::atomic<bool> busy{false};
  bool ended = false;
  uint64_t sequence = 0;
  uint64_t audio_epoch = 0, audio_delay_ms = 0;
  bool audio_clock_set = false, audio_started = false;
  ailo_status callback_error = AILO_OK;

  int send(ailo_audio_ws_kind kind, const void *data, size_t size) {
    return interrupted.load() ? 0 : wire.send(wire.user, kind, data, size);
  }
  int json(bounded_json &writer) {
    writer.end_object();
    const auto text = writer.finish();
    return send(AILO_AUDIO_WS_TEXT, text.data(), text.size());
  }
  void sent(int accepted) {
    if (accepted <= 0 && !interrupted.load())
      ended = true;
    delivered(accepted);
  }
  void generated(ailo_status status, const ailo_error &error) {
    if (status != AILO_OK && !(status == AILO_CANCELLED && interrupted.load()))
      ended = true;
    check(status, error);
  }
  void metadata();
  void acknowledge(const char *);
  void speak_command(const value &, const std::string &);
  ailo_status listen_packet(const void *, size_t, ailo_error *);
  void listen_command(const std::string &);
  void set_audio_clock(const value &);
  void finish_socket() {
    ended = true;
    delivered(wire.close(wire.user));
  }
  void reset_tts(bool clear) {
    tts_ptr retired{nullptr, ailo_tts_stream_close};
    {
      std::lock_guard<std::mutex> lock(stream_mutex);
      retired.swap(tts);
      if (clear)
        interrupted.store(false);
    }
  }
  void interrupt() {
    std::lock_guard<std::mutex> lock(stream_mutex);
    interrupted.store(true);
    ailo_tts_stream_interrupt(tts.get());
  }

  static int pcm(void *, const float *, size_t);
  static int transcript(void *, const ailo_transcription_event *);
};

void session::metadata() {
  ailo_api_info info{};
  ailo::client::api_identity(info, "req_");
  bounded_json writer(2048);
  writer.object();
  writer.key("type");
  writer.string("Metadata");
  writer.key("request_id");
  writer.string(info.id);
  writer.key("channels");
  writer.number(1);
  writer.key("sample_rate");
  writer.number(speak.model ? AILO_TTS_SAMPLE_RATE : AILO_SPEECH_SAMPLE_RATE);
  writer.key("encoding");
  writer.string(speak.model ? "linear16" : "opus");
  if (speak.model) {
    writer.key("model_name");
    writer.string(speak.model_name ? speak.model_name : "kokoro");
  } else {
    writer.key("timestamp_unit");
    writer.string("ms");
  }
  sent(json(writer));
}

void session::acknowledge(const char *type) {
  bounded_json writer(128);
  writer.object();
  writer.key("type");
  writer.string(type);
  writer.key("sequence_id");
  writer.number(sequence++);
  sent(json(writer));
}

int session::pcm(void *user, const float *samples, size_t count) {
  auto &self = *static_cast<session *>(user);
  std::array<unsigned char, 1024> bytes;
  while (count) {
    const auto n = std::min(count, bytes.size() / 2);
    for (size_t i = 0; i < n; ++i)
      ailo_tts_pcm16_store(bytes.data() + 2 * i, ailo_tts_pcm16(samples[i]));
    const int accepted = self.send(AILO_AUDIO_WS_BINARY, bytes.data(), 2 * n);
    if (accepted <= 0)
      return accepted;
    samples += n;
    count -= n;
  }
  return 1;
}

int session::transcript(void *user, const ailo_transcription_event *event) {
  auto &self = *static_cast<session *>(user);
  try {
    // Each native fragment becomes one bounded message. Keep no transcript
    // history in the wire adapter.
    bounded_json writer(AILO_AUDIO_WS_MAX_EVENT_BYTES);
    writer.object();
    writer.key("type");
    switch (event->kind) {
    case AILO_TRANSCRIPTION_TEXT:
      writer.string("Transcript");
      if (event->flags & AILO_SPEECH_TURN_CONTIGUOUS) {
        writer.key("join_previous");
        writer.boolean(true);
      }
      writer.key("text");
      writer.string(std::string(event->text, event->text_size));
      break;
    case AILO_TRANSCRIPTION_DIARIZATION:
      writer.string("Diarization");
      writer.key("speaker");
      writer.number(event->speaker);
      writer.key("overlap");
      writer.boolean((event->flags & AILO_SPEECH_TURN_OVERLAP) != 0);
      break;
    case AILO_TRANSCRIPTION_TURN_END:
      writer.string("TurnEnd");
      break;
    }
    writer.key("turn_id");
    writer.number(ailo::detail::to_native(event->turn_id));
    const auto offset = ailo::detail::to_native(event->timestamp.milliseconds);
    writer.key("timestamp_ms");
    writer.number(self.audio_epoch + offset -
                  std::min(offset, self.audio_delay_ms));
    writer.key("timestamp_clock");
    writer.string(self.audio_epoch ? "unix" : "audio");
    return self.json(writer);
  } catch (const failure &problem) {
    self.callback_error = problem.status;
  } catch (const std::bad_alloc &) {
    self.callback_error = AILO_NO_MEMORY;
  } catch (...) {
    self.callback_error = AILO_INTERNAL_ERROR;
  }
  return -1;
}

void session::speak_command(const value &message, const std::string &type) {
  ailo_error error{};
  if (type == "Speak") {
    if (message.fields.size() != 2)
      reject("Speak requires only type and text");
    const auto &text = field(message, "text");
    if (!text.empty()) {
      if (!tts) {
        ailo_tts_stream *raw = nullptr;
        const auto status = ailo_tts_stream_open(speak.model, &speak.stream,
                                                 pcm, this, &raw, &error);
        generated(status, error);
        std::lock_guard<std::mutex> lock(stream_mutex);
        tts.reset(raw);
        if (interrupted.load())
          ailo_tts_stream_interrupt(tts.get());
      }
      const auto status =
          tts->push(tts.get(), text.data(), text.size(), &error);
      generated(status, error);
    }
    return;
  }
  if (message.fields.size() != 1)
    reject("Unexpected WebSocket control field");
  if (type == "Clear") {
    reset_tts(true);
    acknowledge("Cleared");
  } else if (type == "Flush") {
    if (tts) {
      const auto status = tts->finish(tts.get(), &error);
      reset_tts(false);
      generated(status, error);
    }
    acknowledge("Flushed");
  } else if (type == "Close") {
    reset_tts(false);
    finish_socket();
  } else
    reject("Unknown Speak command");
}

ailo_status session::listen_packet(const void *data, size_t size,
                                   ailo_error *error) {
  const auto status = asr->push(asr.get(), data, size, error);
  if (callback_error != AILO_OK)
    return ailo_error_set(error, callback_error,
                          "Encoding a transcription event failed");
  audio_started |= status == AILO_OK;
  return status;
}

void session::set_audio_clock(const value &message) {
  if (audio_started || audio_clock_set || message.fields.size() != 3)
    reject("AudioClock is allowed once before the first Opus packet");
  const auto epoch = message.fields.find("epoch_ms");
  const auto delay = message.fields.find("pre_skip_ms");
  if (epoch == message.fields.end() || delay == message.fields.end() ||
      epoch->second.kind != value::number ||
      delay->second.kind != value::number)
    reject("AudioClock requires integer epoch_ms and pre_skip_ms values");
  const auto start = epoch->second.integer();
  const auto skip = delay->second.integer();
  if (start > 253402300799999ULL || skip > 20)
    reject("AudioClock values are outside the supported range");
  audio_epoch = start;
  audio_delay_ms = skip;
  audio_clock_set = true;
}

void session::listen_command(const std::string &type) {
  if (type == "KeepAlive")
    return;
  if (type != "CloseStream")
    reject("Unknown Listen command");
  ailo_error error{};
  ended = true;
  const auto status = asr->finish(asr.get(), &error);
  if (callback_error != AILO_OK)
    throw failure(callback_error, "Encoding a transcription event failed");
  check(status, error);
  finish_socket();
}

template <class Setup>
ailo_status open(const ailo_audio_ws_transport *transport, ailo_audio_ws **out,
                 ailo_error *error, Setup setup) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!transport || !transport->send || !transport->close || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Audio WebSocket transport is required");
  try {
    auto state = std::make_unique<session>(*transport);
    setup(*state);
    state->metadata();
    // The advertised name is only used for the initial message.
    state->speak.model_name = nullptr;
    *out = &state.release()->shell;
    return AILO_OK;
  } catch (const failure &problem) {
    return ailo_error_set(error, problem.status, problem.what());
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Audio WebSocket allocation failed");
  } catch (...) {
    return ailo_error_set(error, AILO_INTERNAL_ERROR,
                          "Opening audio WebSocket failed");
  }
}
} // namespace

ailo::audio_ws::interrupt
ailo::audio_ws::parse_interrupt(std::string_view bytes) noexcept {
  try {
    const auto parsed = command(bytes.data(), bytes.size());
    if (parsed.fields.size() == 1) {
      const auto &type = field(parsed, "type");
      if (type == "Clear")
        return interrupt::clear;
      if (type == "Close")
        return interrupt::close;
    }
  } catch (...) {
  }
  return interrupt::none;
}

AILO_PUBLIC ailo_status ailo_speak_ws_new(const ailo_speak_ws_config *config,
                                          const ailo_audio_ws_transport *wire,
                                          ailo_audio_ws **out,
                                          ailo_error *error) {
  return open(wire, out, error, [&](session &state) {
    if (!config || !config->model)
      reject("Speak requires a loaded voice");
    const float speed = config->stream.speed;
    if (speed != 0 && !(speed >= 0.25f && speed <= 4.0f))
      reject("Speak speed must be from 0.25 to 4.0");
    if (config->model_name) {
      const size_t size = strnlen(config->model_name, 257);
      if (!size || size > 256)
        reject("Invalid Speak model name");
      ailo::client::require_utf8(config->model_name, size);
    }
    state.speak = *config;
  });
}

AILO_PUBLIC ailo_status
ailo_listen_ws_new(const ailo_speech_receiver_config *config,
                   const ailo_audio_ws_transport *wire, ailo_audio_ws **out,
                   ailo_error *error) {
  return open(wire, out, error, [&](session &state) {
    ailo_transcription *raw = nullptr;
    ailo_error diagnostic{};
    const auto status = ailo_transcription_new(config, session::transcript,
                                               &state, &raw, &diagnostic);
    check(status, diagnostic);
    state.asr.reset(raw);
  });
}

AILO_PUBLIC ailo_status ailo_audio_ws_receive(ailo_audio_ws *handle,
                                              ailo_audio_ws_kind kind,
                                              const void *data, size_t size,
                                              ailo_error *error) {
  ailo_error_clear(error);
  if (!handle || !handle->state || !data ||
      (kind != AILO_AUDIO_WS_TEXT && kind != AILO_AUDIO_WS_BINARY))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Invalid audio WebSocket message");
  auto &state = *static_cast<session *>(handle->state);
  if (state.busy.exchange(true))
    return ailo_error_set(error, AILO_BUSY, "Audio WebSocket session is busy");
  struct release_busy {
    std::atomic<bool> &busy;
    ~release_busy() { busy.store(false); }
  } release{state.busy};
  if (state.ended)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Audio WebSocket session ended");

  try {
    if (state.asr && kind == AILO_AUDIO_WS_BINARY) {
      if (state.interrupted.load())
        return ailo_error_set(error, AILO_CANCELLED, "Listen interrupted");
      const auto status = state.listen_packet(data, size, error);
      // Bad Opus framing does not advance or terminate the native receiver.
      state.ended = status != AILO_OK && status != AILO_INVALID_ARGUMENT;
      return status;
    }
    if (kind != AILO_AUDIO_WS_TEXT)
      reject("Speak requires text messages");
    const auto message = command(data, size);
    const auto &type = field(message, "type");
    if (state.interrupted.load() &&
        !(state.speak.model && (type == "Clear" || type == "Close")))
      throw failure(AILO_CANCELLED, "Audio WebSocket interrupted");
    if (state.speak.model) {
      state.speak_command(message, type);
    } else if (type == "AudioClock") {
      state.set_audio_clock(message);
    } else {
      if (message.fields.size() != 1)
        reject("Unexpected Listen control field");
      state.listen_command(type);
    }
    return AILO_OK;
  } catch (const failure &problem) {
    return ailo_error_set(error, problem.status, problem.what());
  } catch (const std::bad_alloc &) {
    state.ended = true;
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Audio WebSocket allocation failed");
  } catch (...) {
    state.ended = true;
    return ailo_error_set(error, AILO_INTERNAL_ERROR, "Audio WebSocket failed");
  }
}

AILO_PUBLIC void ailo_audio_ws_interrupt(ailo_audio_ws *handle) {
  if (handle)
    static_cast<session *>(handle->state)->interrupt();
}

AILO_PUBLIC void ailo_audio_ws_destroy(ailo_audio_ws *handle) {
  if (handle)
    delete static_cast<session *>(handle->state);
}
