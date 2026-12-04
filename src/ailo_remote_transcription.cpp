/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/remote_transcription.h"
#include "ailo_audio_capture_internal.h"

#include "ailo/audio_capture.h"
#include "ailo/audio_ws.h"
#include "ailo_curl_runtime_internal.hpp"
#include "ailo_error_internal.h"
#include "ailo_integer_bridge.hpp"
#include "ailo_speech_text_internal.hpp"
#include "ailo_store_internal.hpp"
#include <opus.h>
#include <poll.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))

namespace {
using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;
using ailo::client::failure;
using ailo::client::storage::value;

void check_curl(CURLcode code) {
  if (code == CURLE_OUT_OF_MEMORY)
    throw std::bad_alloc();
  if (code != CURLE_OK)
    throw failure(AILO_IO_FAILED, curl_easy_strerror(code));
}

void check(ailo_status status, const ailo_error &error) {
  if (status != AILO_OK)
    throw failure(status, error.message);
}

[[noreturn]] void malformed() {
  throw failure(AILO_INVALID_JSON, "Invalid remote transcription event");
}

void validate(const ailo_remote_transcription_config &config) {
  if (!config.url || !config.bearer_token || !*config.bearer_token ||
      config.input < AILO_SPEECH_INPUT_PCM ||
      config.input > AILO_SPEECH_INPUT_PLAYBACK || config.timeout_ms > 3600000)
    throw failure(AILO_INVALID_ARGUMENT,
                  "Invalid remote transcription configuration");
  const std::string_view url(config.url, strnlen(config.url, 4097));
  const std::string_view token(config.bearer_token,
                               strnlen(config.bearer_token, 4097));
  if (url.size() > 4096 || url.substr(0, 6) != "wss://" ||
      url.find('#') != std::string_view::npos || token.size() > 4096 ||
      std::any_of(token.begin(), token.end(),
                  [](unsigned char ch) { return ch <= 32 || ch >= 127; }))
    throw failure(
        AILO_INVALID_ARGUMENT,
        "Remote transcription requires a WSS URL and a valid Bearer token");
  const std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> parsed(
      curl_url(), curl_url_cleanup);
  if (!parsed)
    throw std::bad_alloc();
  const auto status = curl_url_set(parsed.get(), CURLUPART_URL, config.url,
                                   CURLU_DISALLOW_USER);
  if (status == CURLUE_OUT_OF_MEMORY)
    throw std::bad_alloc();
  if (status != CURLUE_OK)
    throw failure(AILO_INVALID_ARGUMENT, "Invalid remote transcription URL");
}

struct receiver {
  ailo_remote_transcription shell{
      this, ailo_remote_transcription_push, ailo_remote_transcription_poll,
      ailo_remote_transcription_finish, ailo_remote_transcription_destroy};
  ailo::curl_runtime runtime;
  std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers{
      nullptr, curl_slist_free_all};
  std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl{nullptr,
                                                           curl_easy_cleanup};
  std::unique_ptr<OpusEncoder, decltype(&opus_encoder_destroy)> encoder{
      nullptr, opus_encoder_destroy};
  std::unique_ptr<ailo_audio_capture, decltype(&ailo_audio_capture_close)>
      capture{nullptr, ailo_audio_capture_close};
  curl_socket_t fd = CURL_SOCKET_BAD;
  ailo_transcription_sink sink;
  void *user;
  std::chrono::milliseconds timeout;
  clock_type::time_point keep_alive;
  std::atomic<bool> busy{false};
  bool ended = false, metadata = false, peer_closed = false, turn_open = false;
  bool timed_server = false;
  bool close_sent = false, pong_pending = false;
  bool sent_audio = false;
  int lookahead = 0;
  size_t used = 0;
  uint64_t turn = 1;
  uint64_t capture_epoch = 0;
  std::array<float, AILO_TRANSCRIPTION_FRAME_SAMPLES> pcm;
  std::array<unsigned char, AILO_TRANSCRIPTION_MAX_PACKET_BYTES> packet;
  std::string pending, peer_close, ping, pong;

  receiver(const ailo_remote_transcription_config &config,
           ailo_transcription_sink sink, void *user)
      : sink(sink), user(user),
        timeout(config.timeout_ms ? config.timeout_ms : 30000) {
    const auto startup_timeout = config.timeout_ms ? timeout : 300000ms;
    const auto deadline = clock_type::now() + startup_timeout;
    check_curl(runtime.status());
    validate(config);
    curl.reset(curl_easy_init());
    if (!curl)
      throw std::bad_alloc();
    const std::string authorization =
        std::string("Authorization: Bearer ") + config.bearer_token;
    headers.reset(curl_slist_append(nullptr, authorization.c_str()));
    if (!headers)
      throw std::bad_alloc();
    set(CURLOPT_HTTPHEADER, headers.get());
    set(CURLOPT_URL, config.url);
    set(CURLOPT_PROTOCOLS_STR, "wss");
    set(CURLOPT_FOLLOWLOCATION, 0L);
    set(CURLOPT_NOSIGNAL, 1L);
    set(CURLOPT_HTTP_VERSION, long(CURL_HTTP_VERSION_1_1));
    set(CURLOPT_CONNECT_ONLY, 2L);
    set(CURLOPT_WS_OPTIONS, CURLWS_NOAUTOPONG);
    if (config.ca_file)
      set(CURLOPT_CAINFO, config.ca_file);
    const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
        deadline - clock_type::now());
    if (remaining <= 0ms)
      throw failure(AILO_IO_FAILED, "Remote transcription startup timed out");
    set(CURLOPT_TIMEOUT_MS, long(remaining.count()));
    const auto status = curl_easy_perform(curl.get());
    if (status != CURLE_OK) {
      long code = 0;
      curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &code);
      if (code == 401 || code == 403)
        throw failure(AILO_IO_FAILED,
                      "Remote transcription authorization rejected");
      check_curl(status);
    }
    check_curl(curl_easy_getinfo(curl.get(), CURLINFO_ACTIVESOCKET, &fd));
    if (fd == CURL_SOCKET_BAD)
      throw failure(AILO_IO_FAILED, "Remote transcription has no live socket");
    await([&] { return metadata; }, deadline,
          "Remote transcription metadata timed out");
    ensure_open();
    keep_alive = clock_type::now() + 10s;

    int code;
    encoder.reset(opus_encoder_create(AILO_SPEECH_SAMPLE_RATE, 1,
                                      OPUS_APPLICATION_VOIP, &code));
    if (code == OPUS_ALLOC_FAIL)
      throw std::bad_alloc();
    if (!encoder ||
        opus_encoder_ctl(encoder.get(), OPUS_SET_BITRATE(24000)) != OPUS_OK ||
        opus_encoder_ctl(encoder.get(), OPUS_GET_LOOKAHEAD(&lookahead)) !=
            OPUS_OK ||
        lookahead < 0)
      throw failure(AILO_INTERNAL_ERROR, "Cannot configure the Opus encoder");
    if (config.input != AILO_SPEECH_INPUT_PCM) {
      ailo_error error{};
      ailo_audio_capture *raw = nullptr;
      const auto open = config.input == AILO_SPEECH_INPUT_MICROPHONE
                            ? ailo_audio_capture_open
                            : ailo_audio_capture_open_playback;
      check(open(&raw, &error), error);
      capture.reset(raw);
    }
  }

  template <class T> void set(CURLoption option, T value) {
    check_curl(curl_easy_setopt(curl.get(), option, value));
  }

  bool ready(short events, clock_type::time_point deadline) const {
    for (;;) {
      const auto delay = std::chrono::ceil<std::chrono::milliseconds>(
          deadline - clock_type::now());
      if (delay <= 0ms)
        return false;
      pollfd descriptor{fd, events, 0};
      const int result = ::poll(&descriptor, 1,
                                int(std::min<int64_t>(INT_MAX, delay.count())));
      if (result >= 0)
        return result > 0;
      if (errno != EINTR)
        throw failure(AILO_IO_FAILED, "Waiting on transcription socket failed");
    }
  }

  void event_message() {
    try {
      const auto root =
          ailo::client::storage::parse(pending, AILO_AUDIO_WS_MAX_EVENT_BYTES);
      const auto type = root.at("type").str();
      if (!metadata) {
        if (type != "Metadata" || root.at("encoding").str() != "opus" ||
            root.at("sample_rate").integer() != AILO_SPEECH_SAMPLE_RATE ||
            root.at("channels").integer() != 1)
          malformed();
        const auto timestamp = root.fields.find("timestamp_unit");
        timed_server =
            timestamp != root.fields.end() && timestamp->second.str() == "ms";
        metadata = true;
        return;
      }

      const auto id = root.at("turn_id").integer();
      if (id != turn)
        malformed();
      ailo_transcription_event event{};
      event.turn_id = ailo::detail::from_unsigned(id);
      if (timed_server) {
        const auto basis = root.at("timestamp_clock").str();
        if (basis != "audio" && basis != "unix")
          malformed();
        event.timestamp = {
            ailo::detail::from_unsigned(root.at("timestamp_ms").integer()),
            basis == "unix" ? AILO_SPEECH_CLOCK_UNIX : AILO_SPEECH_CLOCK_AUDIO};
      }
      if (type == "Transcript") {
        const auto &text = root.at("text");
        // Punctuation can expand the raw ASR fragment. Both peers already
        // bound the formatted event by the WebSocket JSON byte limit.
        if (text.kind != value::string || text.text.empty() ||
            text.text.find('\0') != std::string::npos)
          malformed();
        event.kind = AILO_TRANSCRIPTION_TEXT;
        event.text = text.text.data();
        event.text_size = text.text.size();
        const auto join = root.fields.find("join_previous");
        if (join != root.fields.end()) {
          if (join->second.kind != value::boolean)
            malformed();
          if (join->second.text == "true")
            event.flags |= AILO_SPEECH_TURN_CONTIGUOUS;
        }
      } else if (type == "Diarization") {
        const auto speaker = root.at("speaker").integer();
        const auto &overlap = root.at("overlap");
        if (speaker > UINT_MAX || overlap.kind != value::boolean)
          malformed();
        event.kind = AILO_TRANSCRIPTION_DIARIZATION;
        event.speaker = unsigned(speaker);
        if (overlap.text == "true")
          event.flags = AILO_SPEECH_TURN_OVERLAP;
      } else if (type == "TurnEnd") {
        event.kind = AILO_TRANSCRIPTION_TURN_END;
        ++turn;
      } else {
        malformed();
      }
      turn_open = event.kind != AILO_TRANSCRIPTION_TURN_END;
      const int accepted = sink(user, &event);
      if (accepted <= 0)
        throw failure(accepted ? AILO_SINK_FAILED : AILO_CANCELLED,
                      "Transcription event sink ended the session");
    } catch (const failure &error) {
      if (error.status == AILO_SINK_FAILED || error.status == AILO_CANCELLED ||
          error.status == AILO_NO_MEMORY)
        throw;
      malformed();
    }
  }

  bool drain(bool writing = false,
             clock_type::time_point deadline = clock_type::time_point::max()) {
    std::array<char, 2048> bytes;
    bool received = false;
    const bool opening = !metadata;
    // Bound a pump so a peer sending continuously cannot starve the encoder
    // or the transport deadline.
    for (unsigned budget = 32; budget && !peer_closed; --budget) {
      size_t size = 0;
      const curl_ws_frame *frame = nullptr;
      const auto status =
          curl_ws_recv(curl.get(), bytes.data(), bytes.size(), &size, &frame);
      if (status == CURLE_AGAIN)
        break;
      check_curl(status);
      received = true;
      if (frame->flags & CURLWS_PING) {
        if (size > 125 - ping.size())
          malformed();
        ping.append(bytes.data(), size);
        if (!frame->bytesleft) {
          // A partially written frame owns libcurl's send state. Keep only
          // the latest pending Ping until that write reaches its boundary.
          ping.swap(pong);
          ping.clear();
          pong_pending = true;
        }
        continue;
      }
      if (frame->flags & CURLWS_PONG)
        continue;
      if (frame->flags & CURLWS_CLOSE) {
        if (size > 125 - peer_close.size())
          malformed();
        peer_close.append(bytes.data(), size);
        peer_closed = frame->bytesleft == 0;
        if (peer_closed && peer_close.size() == 1)
          malformed();
        continue;
      }
      if (!(frame->flags & CURLWS_TEXT) ||
          size > AILO_AUDIO_WS_MAX_EVENT_BYTES - pending.size())
        malformed();
      pending.append(bytes.data(), size);
      if (!frame->bytesleft && !(frame->flags & CURLWS_CONT)) {
        event_message();
        pending.clear();
        if (opening)
          break; // The caller must receive its shell before any sink callback.
      }
    }
    if (!writing)
      reply_to_control(std::min(deadline, clock_type::now() + timeout));
    return received;
  }

  void ensure_open() const {
    if (peer_closed)
      throw failure(AILO_IO_FAILED, "Remote transcription closed the stream");
  }

  template <class Done>
  void await(Done done, clock_type::time_point deadline,
             const char *description) {
    while (clock_type::now() < deadline) {
      const bool received = drain(false, deadline);
      if (done() && clock_type::now() < deadline)
        return;
      ensure_open();
      if (!received && !ready(POLLIN, deadline))
        break;
    }
    throw failure(AILO_IO_FAILED, description);
  }

  void write_frame(std::string_view payload, unsigned flags,
                   clock_type::time_point deadline, bool receive) {
    while (clock_type::now() < deadline) {
      size_t consumed = 0;
      const auto status = curl_ws_send(curl.get(), payload.data(),
                                       payload.size(), &consumed, 0, flags);
      payload.remove_prefix(consumed);
      if (status == CURLE_OK && payload.empty()) {
        keep_alive = clock_type::now() + 10s;
        return;
      }
      if (status != CURLE_AGAIN)
        check_curl(status);
      if (!ready(receive && !peer_closed ? POLLIN | POLLOUT : POLLOUT,
                 deadline))
        break;
      if (receive && !peer_closed)
        drain(true);
    }
    throw failure(AILO_IO_FAILED, "Sending transcription data timed out");
  }

  void reply_to_control(clock_type::time_point deadline) {
    if (peer_closed) {
      if (!close_sent) {
        write_frame(peer_close, CURLWS_CLOSE, deadline, false);
        close_sent = true;
      }
    } else if (pong_pending) {
      write_frame(pong, CURLWS_PONG, deadline, false);
      pong.clear();
      pong_pending = false;
    }
  }

  void send(std::string_view payload, unsigned flags) {
    drain();
    ensure_open();
    const auto deadline = clock_type::now() + timeout;
    write_frame(payload, flags, deadline, true);
    reply_to_control(deadline);
    ensure_open();
  }

  void encode() {
    if (!sent_audio && timed_server) {
      const auto delay = lookahead / (AILO_SPEECH_SAMPLE_RATE / 1000);
      send("{\"type\":\"AudioClock\",\"epoch_ms\":" +
               std::to_string(capture_epoch) +
               ",\"pre_skip_ms\":" + std::to_string(delay) + "}",
           CURLWS_TEXT);
    }
    const auto size = opus_encode_float(encoder.get(), pcm.data(), pcm.size(),
                                        packet.data(), packet.size());
    if (size <= 0)
      throw failure(AILO_INTERNAL_ERROR,
                    "Encoding a transcription packet failed");
    send({reinterpret_cast<const char *>(packet.data()), size_t(size)},
         CURLWS_BINARY);
    sent_audio = true;
    used = 0;
  }

  void push(const float *samples, size_t count) {
    // A sub-frame capture may first be encoded after finish closes PipeWire.
    if (count && timed_server && capture && !capture_epoch) {
      capture_epoch = ailo_audio_capture_epoch_ms(capture.get());
      if (!capture_epoch)
        throw failure(AILO_IO_FAILED,
                      "Could not correlate the PipeWire and wall clocks");
    }
    while (count) {
      const size_t size = std::min(count, pcm.size() - used);
      std::copy_n(samples, size, pcm.data() + used);
      used += size;
      if (used == pcm.size())
        encode();
      samples += size;
      count -= size;
    }
    drain();
    ensure_open();
  }

  void poll(unsigned milliseconds) {
    const auto deadline =
        clock_type::now() + std::chrono::milliseconds(milliseconds);
    for (;;) {
      const bool received = drain();
      ensure_open();
      const auto now = clock_type::now();
      if (now >= keep_alive)
        send(R"({"type":"KeepAlive"})", CURLWS_TEXT);
      const auto next = std::min(deadline, keep_alive);
      if (!capture) {
        if (received || !ready(POLLIN, next)) {
          if (!received && next == keep_alive && clock_type::now() < deadline)
            continue;
          return;
        }
        continue;
      }
      // The capture handle owns its own PipeWire wait. Short slices keep the
      // same driver available for incoming events even when the device is idle.
      const auto wait = std::clamp(
          std::chrono::ceil<std::chrono::milliseconds>(next - now), 0ms, 10ms);
      std::array<float, AILO_TRANSCRIPTION_FRAME_SAMPLES> samples;
      size_t count = 0;
      ailo_error error{};
      check(capture->read(capture.get(), samples.data(), samples.size(), &count,
                          received ? 0 : unsigned(wait.count()), &error),
            error);
      if (count)
        push(samples.data(), count);
      if (received || count || clock_type::now() >= deadline)
        return;
    }
  }

  void disconnect() {
    ended = true;
    capture.reset();
    curl.reset();
  }

  void finish() {
    if (capture) {
      ailo_audio_capture_stop(capture.get());
      std::array<float, AILO_TRANSCRIPTION_FRAME_SAMPLES> samples;
      size_t count = 0;
      ailo_error error{};
      do {
        check(capture->read(capture.get(), samples.data(), samples.size(),
                            &count, 0, &error),
              error);
        push(samples.data(), count);
      } while (count);
      capture.reset();
    }
    if (used || sent_audio) {
      // Opus delays the signal into later packets even after complete frames.
      // Pad through that delay before asking the server to finish decoding.
      for (size_t frames = used + static_cast<size_t>(lookahead); frames;
           frames -= std::min(frames, pcm.size())) {
        std::fill(pcm.begin() + used, pcm.end(), 0.0f);
        encode();
      }
    }
    send(R"({"type":"CloseStream"})", CURLWS_TEXT);
    await([&] { return peer_closed; }, clock_type::now() + timeout,
          "Finishing remote transcription timed out");
    if (peer_close.size() < 2 || peer_close[0] != '\x03' ||
        static_cast<unsigned char>(peer_close[1]) != 0xe8 || !pending.empty())
      throw failure(AILO_IO_FAILED,
                    "Remote transcription closed with an error");
    if (turn_open)
      throw failure(AILO_IO_FAILED,
                    "Remote transcription closed before ending the last turn");
    disconnect();
  }
};

template <class Action> ailo_status report(ailo_error *error, Action action) {
  try {
    action();
    return AILO_OK;
  } catch (const failure &problem) {
    return ailo_error_set(error, problem.status, problem.what());
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Remote transcription allocation failed");
  } catch (...) {
    return ailo_error_set(error, AILO_INTERNAL_ERROR,
                          "Remote transcription failed");
  }
}

template <class Action>
ailo_status run(ailo_remote_transcription *shell, ailo_error *error,
                Action action) {
  ailo_error_clear(error);
  if (!shell || !shell->state)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Remote transcription receiver is required");
  auto &self = *static_cast<receiver *>(shell->state);
  if (self.busy.exchange(true))
    return ailo_error_set(error, AILO_BUSY,
                          "Remote transcription receiver is busy");
  struct release {
    std::atomic<bool> &busy;
    ~release() { busy.store(false); }
  } guard{self.busy};
  if (self.ended)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Remote transcription session ended");
  return report(error, [&] { action(self); });
}

template <class Action> void operate(receiver &self, Action action) {
  try {
    action();
  } catch (...) {
    self.disconnect();
    throw;
  }
}
} // namespace

AILO_PUBLIC ailo_status ailo_remote_transcription_new(
    const ailo_remote_transcription_config *config,
    ailo_transcription_sink sink, void *user, ailo_remote_transcription **out,
    ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!config || !sink || !out)
    return ailo_error_set(
        error, AILO_INVALID_ARGUMENT,
        "Remote transcription configuration and sink are required");
  return report(error, [&] {
    *out = &std::make_unique<receiver>(*config, sink, user).release()->shell;
  });
}

AILO_PUBLIC ailo_status ailo_remote_transcription_push(
    ailo_remote_transcription *shell, const float *samples, size_t count,
    ailo_error *error) {
  return run(shell, error, [&](receiver &self) {
    if (self.capture || (!samples && count))
      throw failure(AILO_INVALID_ARGUMENT, "Push requires caller PCM input");
    for (size_t i = 0; i < count; ++i)
      if (!std::isfinite(samples[i]) || samples[i] < -1 || samples[i] > 1)
        throw failure(AILO_INVALID_ARGUMENT,
                      "Speech samples must be finite in [-1, 1]");
    operate(self, [&] { self.push(samples, count); });
  });
}

AILO_PUBLIC ailo_status ailo_remote_transcription_poll(
    ailo_remote_transcription *shell, unsigned timeout, ailo_error *error) {
  return run(shell, error, [&](receiver &self) {
    operate(self, [&] { self.poll(timeout); });
  });
}

AILO_PUBLIC ailo_status ailo_remote_transcription_finish(
    ailo_remote_transcription *shell, ailo_error *error) {
  return run(shell, error,
             [&](receiver &self) { operate(self, [&] { self.finish(); }); });
}

AILO_PUBLIC void
ailo_remote_transcription_destroy(ailo_remote_transcription *shell) {
  if (shell)
    delete static_cast<receiver *>(shell->state);
}

AILO_PUBLIC ailo_status ailo_remote_transcription_file(
    const ailo_remote_transcription_config *config, const char *path,
    ailo_transcription_sink sink, void *user, ailo_error *error) {
  if (!config || config->input != AILO_SPEECH_INPUT_PCM || !path || !*path)
    return ailo_error_set(
        error, AILO_INVALID_ARGUMENT,
        "Remote file transcription requires a path and PCM configuration");
  ailo_remote_transcription *raw = nullptr;
  auto status = ailo_remote_transcription_new(config, sink, user, &raw, error);
  if (status != AILO_OK)
    return status;
  const std::unique_ptr<ailo_remote_transcription,
                        decltype(&ailo_remote_transcription_destroy)>
      session(raw, ailo_remote_transcription_destroy);
  status = ailo::client::decode_audio_file(
      path,
      [&](const float *pcm, size_t frames) {
        return session->push(session.get(), pcm, frames, error);
      },
      error);
  return status == AILO_OK ? session->finish(session.get(), error) : status;
}
