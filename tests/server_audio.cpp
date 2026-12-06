/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/audio_ws.h"

#include <curl/curl.h>
#include <netinet/in.h>
#include <opus.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <future>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {
using namespace std::chrono_literals;
using clock_type = std::chrono::steady_clock;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition))                                                          \
      throw std::runtime_error(std::to_string(__LINE__) + ": " #condition);    \
  } while (0)

void check_curl(CURLcode code) {
  if (code != CURLE_OK)
    throw std::runtime_error(curl_easy_strerror(code));
}

bool ready(curl_socket_t fd, short events, clock_type::time_point deadline) {
  for (;;) {
    const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(
        deadline - clock_type::now());
    if (remaining <= 0ms)
      return false;
    pollfd poller{fd, events, 0};
    const auto n = poll(&poller, 1, static_cast<int>(remaining.count()));
    if (n >= 0)
      return n > 0;
    CHECK(errno == EINTR);
  }
}

using curl_handle = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;

curl_handle make_loopback_curl(const char *url, const char *ca,
                               long timeout_ms) {
  curl_handle curl(curl_easy_init(), curl_easy_cleanup);
  CHECK(curl);
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_URL, url));
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_CAINFO, ca));
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_NOPROXY, "*"));
  // Keep the localhost certificate name while connecting to the IPv4
  // test listener. An unrelated IPv6 service can bind the same port.
  check_curl(
      curl_easy_setopt(curl.get(), CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4));
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT_MS, timeout_ms));
  return curl;
}

curl_handle connect_http(const char *url, const char *ca) {
  auto curl = make_loopback_curl(url, ca, 8000L);
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_HTTP_VERSION,
                              CURL_HTTP_VERSION_1_1));
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_CONNECT_ONLY, 1L));
  check_curl(curl_easy_perform(curl.get()));
  return curl;
}

// Exercise the IPv4 test listener even when localhost also has an IPv6 peer
// on the selected port. There is deliberately no TLS service on this socket.
struct ipv6_loopback_listener {
  int fd = -1;

  ~ipv6_loopback_listener() {
    if (fd >= 0)
      close(fd);
  }

  void listen_at(const char *url, const char *ca) {
    long port = 0;
    {
      auto connection = connect_http(url, ca);
      check_curl(
          curl_easy_getinfo(connection.get(), CURLINFO_PRIMARY_PORT, &port));
    }
    CHECK(port > 0 && port <= 65535);
    fd = socket(AF_INET6, SOCK_STREAM, 0);
    if (fd < 0)
      return;
    sockaddr_in6 address{};
    address.sin6_family = AF_INET6;
    address.sin6_addr = in6addr_loopback;
    address.sin6_port = htons(static_cast<uint16_t>(port));
    if (bind(fd, reinterpret_cast<const sockaddr *>(&address),
             sizeof(address)) == 0 &&
        listen(fd, 4) == 0)
      std::puts("Listening on the parallel IPv6 loopback port");
  }
};

curl_socket_t http_socket(CURL *curl) {
  curl_socket_t fd = CURL_SOCKET_BAD;
  check_curl(curl_easy_getinfo(curl, CURLINFO_ACTIVESOCKET, &fd));
  CHECK(fd != CURL_SOCKET_BAD);
  return fd;
}

void send_http(CURL *curl, std::string_view bytes,
               clock_type::time_point deadline) {
  const auto fd = http_socket(curl);
  while (!bytes.empty()) {
    size_t sent = 0;
    const auto code = curl_easy_send(curl, bytes.data(), bytes.size(), &sent);
    if (code == CURLE_AGAIN) {
      CHECK(ready(fd, POLLOUT, deadline));
      continue;
    }
    check_curl(code);
    CHECK(sent > 0 && sent <= bytes.size());
    bytes.remove_prefix(sent);
  }
}

curl_handle expect_upload(const char *url, const char *ca,
                          const std::string &token, unsigned bytes,
                          unsigned expected, bool chunked = false) {
  auto curl = connect_http(url, ca);
  const auto fd = http_socket(curl.get());

  std::string headers =
      bytes || chunked ? "POST /v1/chat/completions" : "GET /v1/models";
  headers +=
      " HTTP/1.1\r\nHost: localhost\r\nAuthorization: Bearer " + token + "\r\n";
  if (bytes || chunked) {
    headers += "Expect: 100-continue\r\nContent-Type: application/json\r\n";
    headers += chunked ? "Transfer-Encoding: chunked\r\n"
                       : "Content-Length: " + std::to_string(bytes) + "\r\n";
  }
  headers += "\r\n";
  const auto deadline = clock_type::now() + 5s;
  send_http(curl.get(), headers, deadline);

  std::string response;
  while (response.find("\r\n") == std::string::npos) {
    char buffer[1024];
    size_t got = 0;
    const auto code = curl_easy_recv(curl.get(), buffer, sizeof(buffer), &got);
    if (code == CURLE_AGAIN) {
      CHECK(ready(fd, POLLIN, deadline));
      continue;
    }
    check_curl(code);
    CHECK(got && response.size() < sizeof(buffer));
    response.append(buffer, got);
  }
  const auto prefix = "HTTP/1.1 " + std::to_string(expected) + " ";
  if (response.compare(0, prefix.size(), prefix))
    throw std::runtime_error("Expected HTTP " + std::to_string(expected) +
                             ", received " +
                             response.substr(0, response.find("\r\n")));
  return curl;
}

void upload_admission(const char *url, const char *ca,
                      const std::string &token) {
  constexpr unsigned max_bytes = 8U * 1024 * 1024;
  expect_upload(url, ca, token, max_bytes + 1, 413);
  std::vector<curl_handle> active;
  active.push_back(expect_upload(url, ca, token, 0, 100, true));
  for (unsigned i = 0; i < 7; ++i)
    active.push_back(expect_upload(url, ca, token, max_bytes, 100));
  expect_upload(url, ca, token, 1, 503);
  expect_upload(url, ca, token, 0, 200);
  active.clear();
  for (unsigned i = 0; i < 16; ++i)
    active.push_back(expect_upload(url, ca, token, 1, 100));
  expect_upload(url, ca, token, 1, 503);
}

void disconnect_cold_speech(const char *url, const char *ca,
                            const std::string &token, bool reset) {
  const std::string body =
      R"({"model":"kokoro","voice":"alloy","input":"Hello."})";
  const auto request =
      "POST /v1/audio/speech HTTP/1.1\r\nHost: localhost\r\nAuthorization: "
      "Bearer " +
      token + "\r\nContent-Type: application/json\r\nContent-Length: " +
      std::to_string(body.size()) + "\r\n\r\n" + body;
  std::vector<curl_handle> active;
  for (unsigned i = 0; i < 6; ++i) {
    auto peer = connect_http(url, ca);
    send_http(peer.get(), request, clock_type::now() + 5s);
    active.push_back(std::move(peer));
  }
  std::this_thread::sleep_for(300ms);
  if (reset) {
    const linger abortive_close{1, 0};
    for (const auto &peer : active)
      CHECK(setsockopt(http_socket(peer.get()), SOL_SOCKET, SO_LINGER,
                       &abortive_close, sizeof(abortive_close)) == 0);
  }
  active.clear();
  expect_upload(url, ca, token, 0, 200);
}

struct frame {
  unsigned flags = 0;
  std::string bytes;
};

struct websocket {
  std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers{
      nullptr, curl_slist_free_all};
  curl_handle curl;
  curl_socket_t fd = CURL_SOCKET_BAD;
  frame partial;

  websocket(const char *url, const char *ca, const std::string &token,
            bool manual_ping = false)
      : curl(make_loopback_curl(url, ca, 8000L)) {
    headers.reset(
        curl_slist_append(nullptr, ("Authorization: Bearer " + token).c_str()));
    CHECK(headers);
    check_curl(curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get()));
    check_curl(curl_easy_setopt(curl.get(), CURLOPT_CONNECT_ONLY, 2L));
    if (manual_ping)
      check_curl(
          curl_easy_setopt(curl.get(), CURLOPT_WS_OPTIONS, CURLWS_NOAUTOPONG));
    check_curl(curl_easy_perform(curl.get()));
    check_curl(curl_easy_getinfo(curl.get(), CURLINFO_ACTIVESOCKET, &fd));
    CHECK(fd != CURL_SOCKET_BAD);
  }

  void send(std::string_view bytes, unsigned flags) {
    const auto deadline = clock_type::now() + 10s;
    do {
      size_t sent = 0;
      const auto code =
          curl_ws_send(curl.get(), bytes.data(), bytes.size(), &sent, 0, flags);
      CHECK(sent <= bytes.size());
      bytes.remove_prefix(sent);
      if (code == CURLE_AGAIN) {
        CHECK(ready(fd, POLLOUT, deadline));
      } else {
        check_curl(code);
        if (bytes.empty())
          return;
      }
    } while (clock_type::now() < deadline);
    throw std::runtime_error("WebSocket send timed out");
  }

  void text(std::string_view bytes) { send(bytes, CURLWS_TEXT); }

  std::optional<frame> receive(clock_type::time_point deadline) {
    std::array<char, 1024> bytes;
    for (;;) {
      size_t size = 0;
      const curl_ws_frame *meta = nullptr;
      const auto code =
          curl_ws_recv(curl.get(), bytes.data(), bytes.size(), &size, &meta);
      if (code == CURLE_AGAIN) {
        if (!ready(fd, POLLIN, deadline))
          return std::nullopt;
        continue;
      }
      check_curl(code);
      CHECK(meta &&
            meta->offset == static_cast<curl_off_t>(partial.bytes.size()));
      CHECK(!(meta->flags & CURLWS_CONT));
      partial.flags = static_cast<unsigned>(meta->flags);
      partial.bytes.append(bytes.data(), size);
      CHECK(partial.bytes.size() <= AILO_AUDIO_WS_MAX_EVENT_BYTES);
      if (!meta->bytesleft)
        return std::exchange(partial, {});
    }
  }

  frame receive() {
    auto incoming = receive(clock_type::now() + 25s);
    CHECK(incoming);
    return std::move(*incoming);
  }

  void close(const frame &incoming, unsigned code) {
    CHECK((incoming.flags & CURLWS_CLOSE) && incoming.bytes.size() >= 2 &&
          unsigned(static_cast<unsigned char>(incoming.bytes[0])) * 256 +
                  static_cast<unsigned char>(incoming.bytes[1]) ==
              code);
    send(incoming.bytes, CURLWS_CLOSE);
  }
};

bool has(const frame &message, std::string_view field) {
  return (message.flags & CURLWS_TEXT) &&
         message.bytes.find(field) != std::string::npos;
}

void flushed_audio(websocket &voice, unsigned sequence) {
  size_t pcm_bytes = 0;
  bool nonzero = false;
  for (;;) {
    const auto message = voice.receive();
    if (!(message.flags & CURLWS_BINARY)) {
      CHECK(has(message, R"("type":"Flushed","sequence_id":)" +
                             std::to_string(sequence) + "}"));
      break;
    }
    CHECK(message.bytes.size() % 2 == 0);
    pcm_bytes += message.bytes.size();
    nonzero = nonzero || std::any_of(message.bytes.begin(), message.bytes.end(),
                                     [](char value) { return value != 0; });
  }
  CHECK(nonzero && pcm_bytes > 1024);
}

void speak(websocket &voice) {
  auto message = voice.receive();
  CHECK(has(message, R"("type":"Metadata")") &&
        has(message, R"("sample_rate":24000)") &&
        has(message, R"("encoding":"linear16")"));
  voice.send(R"({"type":"Speak","te)", CURLWS_TEXT | CURLWS_CONT);
  voice.text(
      R"(xt":"The window is open. Please take a moment to listen carefully. "})");
  message = voice.receive();
  CHECK((message.flags & CURLWS_BINARY) && !message.bytes.empty() &&
        message.bytes.size() % 2 == 0);
  for (unsigned i = 0; i < 8; ++i)
    voice.text(R"({"type":"Speak","text":"Queued speech. "})");
  voice.text(R"({"type":"Cl\u0065ar"})");
  do {
    message = voice.receive();
    CHECK((message.flags & CURLWS_BINARY) ||
          has(message, R"("type":"Cleared")"));
  } while (message.flags & CURLWS_BINARY);
  CHECK(has(message, R"("sequence_id":0)"));
  voice.text(R"({"type":"Flush"})");
  CHECK(has(voice.receive(), R"("type":"Flushed","sequence_id":1)"));

  voice.text(R"({"type":"Speak","text":"Ready again"})");
  voice.text(R"({"type":"Flush"})");
  flushed_audio(voice, 2);
  voice.text(R"({"type":"Close"})");
  voice.close(voice.receive(), 1000);
}

template <class OnTranscript, class OnPacket>
void listen(websocket &speech, const char *path, OnTranscript on_transcript,
            OnPacket on_packet, bool punctuated = true) {
  auto metadata = speech.receive();
  CHECK(has(metadata, R"("type":"Metadata")") &&
        has(metadata, R"("encoding":"opus")") &&
        has(metadata, R"("sample_rate":16000)"));
  speech.text(R"({"type":"KeepAlive"})");
  const std::unique_ptr<FILE, decltype(&fclose)> audio(std::fopen(path, "rb"),
                                                       fclose);
  CHECK(audio);
  int result;
  const std::unique_ptr<OpusEncoder, decltype(&opus_encoder_destroy)> encoder(
      opus_encoder_create(AILO_SPEECH_SAMPLE_RATE, 1, OPUS_APPLICATION_VOIP,
                          &result),
      opus_encoder_destroy);
  CHECK(encoder && result == OPUS_OK);
  CHECK(opus_encoder_ctl(encoder.get(), OPUS_SET_BITRATE(24000)) == OPUS_OK);
  std::array<float, AILO_TRANSCRIPTION_FRAME_SAMPLES> samples;
  std::array<unsigned char, AILO_TRANSCRIPTION_MAX_PACKET_BYTES> packet;
  unsigned sent = 0, first = 0, last = 0, turn = 1, speakers = 0, fragments = 0;
  std::string transcript;
  const auto event = [&](const frame &message) {
    const std::string id = "\"turn_id\":" + std::to_string(turn) + ",";
    CHECK(has(message, id) || has(message, id.substr(0, id.size() - 1) + "}"));
    if (has(message, R"("type":"Transcript")")) {
      CHECK(!has(message, R"("speaker":)"));
      auto begin = message.bytes.find(R"("text":")");
      CHECK(begin != std::string::npos);
      begin += 8;
      const auto end = message.bytes.find(R"(","turn_id":)", begin);
      CHECK(end != std::string::npos && end > begin);
      transcript.append(" ").append(message.bytes, begin, end - begin);
      ++fragments;
      last = sent;
      const bool initial = first == 0;
      if (initial)
        first = sent;
      on_transcript(initial);
    } else if (has(message, R"("type":"Diarization")")) {
      CHECK(!has(message, R"("text":)") && has(message, R"("overlap":)"));
      if (has(message, R"("speaker":1,)"))
        speakers |= 1U;
      if (has(message, R"("speaker":2,)"))
        speakers |= 2U;
    } else {
      CHECK(has(message, R"("type":"TurnEnd")"));
      ++turn;
    }
  };
  size_t count;
  while ((count = fread(samples.data(), sizeof(float), samples.size(),
                        audio.get())) != 0) {
    std::fill(samples.begin() + count, samples.end(), 0.0f);
    const auto length =
        opus_encode_float(encoder.get(), samples.data(), samples.size(),
                          packet.data(), packet.size());
    CHECK(length > 1);
    const std::string_view encoded(
        reinterpret_cast<const char *>(packet.data()),
        static_cast<size_t>(length));
    if (sent == 0) {
      speech.send(encoded.substr(0, 1), CURLWS_BINARY | CURLWS_CONT);
      speech.send(encoded.substr(1), CURLWS_BINARY);
    } else {
      speech.send(encoded, CURLWS_BINARY);
    }
    ++sent;
    on_packet();
    const auto deadline = clock_type::now() + 20ms;
    while (auto message = speech.receive(deadline))
      event(*message);
  }
  CHECK(!ferror(audio.get()));
  CHECK(first && first < sent / 2 && last > sent / 2 && fragments > 4);
  speech.text(R"({"type":"CloseStream"})");
  for (;;) {
    auto message = speech.receive();
    if (message.flags & CURLWS_CLOSE) {
      speech.close(message, 1000);
      break;
    }
    event(message);
  }
  std::transform(transcript.begin(), transcript.end(), transcript.begin(),
                 [](unsigned char ch) { return std::tolower(ch); });
  CHECK(speakers == 3 && turn > 2 &&
        (!punctuated || transcript.find('.') != std::string::npos) &&
        transcript.find("quilter") != std::string::npos &&
        transcript.find("phoebe") != std::string::npos);
}

struct chat_interval {
  clock_type::time_point first_text, complete;
};

chat_interval stream_chat(const std::string &base, const char *ca,
                          const std::string &token, std::atomic<bool> &active) {
  static constexpr std::string_view text = R"("delta":{"content":")";
  static constexpr std::string_view terminal = "data: [DONE]\n\n";
  struct body {
    std::vector<char> bytes;
    size_t used = 0;
    clock_type::time_point first_text{}, complete{};
    std::atomic<bool> &active;
  } output{std::vector<char>(384 * 1024), 0, {}, {}, active};
  const std::string url = base + "/v1/chat/completions";
  const auto authorization = "Authorization: Bearer " + token;
  std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers{
      curl_slist_append(nullptr, authorization.c_str()), curl_slist_free_all};
  CHECK(headers);
  CHECK(curl_slist_append(headers.get(), "Content-Type: application/json"));
  // The packaged default runs cold and streams two choices on the CPU.
  auto curl = make_loopback_curl(url.c_str(), ca, 75000L);
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L));
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get()));
  check_curl(curl_easy_setopt(
      curl.get(), CURLOPT_POSTFIELDS,
      R"({"model":"ailo","messages":[{"role":"user","content":"List the integers from 1 to 200 in ascending order, with spaces between them and no other text."}],"stream":true,"max_tokens":384,"n":2,"temperature":0})"));
  check_curl(curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &output));
  check_curl(curl_easy_setopt(
      curl.get(), CURLOPT_WRITEFUNCTION,
      +[](char *data, size_t size, size_t count, void *user) -> size_t {
        auto &out = *static_cast<body *>(user);
        if (size != 1 || count > out.bytes.size() - out.used)
          return 0;
        const auto old_used = out.used;
        std::copy_n(data, count, out.bytes.data() + out.used);
        out.used += count;
        const std::string_view bytes(out.bytes.data(), out.used);
        if (out.first_text == clock_type::time_point{}) {
          const auto content = bytes.find(text);
          if (content != std::string_view::npos &&
              content + text.size() < bytes.size()) {
            out.first_text = clock_type::now();
            out.active.store(true);
          }
        }
        const auto search = old_used - std::min(old_used, terminal.size() - 1);
        if (bytes.find(terminal, search) != std::string_view::npos) {
          out.complete = clock_type::now();
          out.active.store(false);
        }
        return count;
      }));
  check_curl(curl_easy_perform(curl.get()));
  long status = 0;
  check_curl(curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status));
  CHECK(status == 200);
  const std::string_view events(output.bytes.data(), output.used);
  const auto delta = events.find(R"("object":"chat.completion.chunk")");
  const auto content = events.find(text);
  const auto done = events.find(terminal);
  CHECK(delta < content && content < done && done != std::string_view::npos);
  CHECK(events[content + text.size()] != '"');
  CHECK(output.first_text != clock_type::time_point{});
  CHECK(output.complete > output.first_text && !active.load());
  return {output.first_text, output.complete};
}

void concurrent(const std::string &base, const char *ca, const char *path,
                const std::string &asr, const std::string &tts,
                const std::string &llm, bool punctuated) {
  CHECK(base.rfind("https://", 0) == 0);
  CHECK(asr != tts && asr != llm && tts != llm);
  ipv6_loopback_listener peer;
  peer.listen_at(base.c_str(), ca);
  const auto wss = "wss:" + base.substr(6);
  websocket speech((wss + AILO_LISTEN_WS_PATH).c_str(), ca, asr);
  websocket voice((wss + AILO_SPEAK_WS_PATH).c_str(), ca, tts);
  CHECK(has(voice.receive(), R"("type":"Metadata")"));
  voice.text(R"({"type":"Speak","text":"Ready."})");
  voice.text(R"({"type":"Flush"})");
  flushed_audio(voice, 0);
  std::atomic<bool> chat_active{false};
  bool requested_speech = false;
  std::future<chat_interval> chat;
  std::vector<clock_type::time_point> opus_sent, pcm_received,
      transcript_received;
  listen(
      speech, path,
      [&](bool initial) {
        transcript_received.push_back(clock_type::now());
        if (!initial)
          return;
        chat = std::async(std::launch::async, [&] {
          return stream_chat(base, ca, llm, chat_active);
        });
      },
      [&] {
        if (!chat.valid())
          return;
        opus_sent.push_back(clock_type::now());
        if (!requested_speech && chat_active.load()) {
          // The previous Flush consumed all earlier PCM. Qualifying audio
          // must be synthesized from a command sent after Chat's first delta.
          voice.text(R"({"type":"Speak","text":"There is more to hear. "})");
          requested_speech = true;
        }
        // Consume one PCM frame per Opus packet, near playback speed. Do not
        // wait on Speak or Chat while continuing to send and receive Listen.
        if (const auto pcm = voice.receive(clock_type::now())) {
          CHECK((pcm->flags & CURLWS_BINARY) && !pcm->bytes.empty());
          pcm_received.push_back(clock_type::now());
        }
      },
      punctuated);
  CHECK(chat.valid());
  const auto window = chat.get();
  const auto during_chat = [&](const auto &time) {
    return window.first_text <= time && time < window.complete;
  };
  const auto packets =
      std::count_if(opus_sent.begin(), opus_sent.end(), during_chat);
  const auto chunks =
      std::count_if(pcm_received.begin(), pcm_received.end(), during_chat);
  const auto transcripts = std::count_if(
      transcript_received.begin(), transcript_received.end(), during_chat);
  std::printf("During streamed Chat, sent %td Opus packets and received %td "
              "PCM frames and %td transcript fragments across three Bearer "
              "clients\n",
              packets, chunks, transcripts);
  CHECK(requested_speech && packets > 0 && chunks > 0 && transcripts > 0);

  voice.text(R"({"type":"Clear"})");
  frame ack;
  do {
    ack = voice.receive();
  } while (ack.flags & CURLWS_BINARY);
  CHECK(has(ack, R"("type":"Cleared","sequence_id":1)"));
  // Clear fences old audio. Only the text below can satisfy the PCM check.
  voice.text(R"({"type":"Speak","text":"Ready again"})");
  voice.text(R"({"type":"Flush"})");
  flushed_audio(voice, 2);
  voice.text(R"({"type":"Close"})");
  voice.close(voice.receive(), 1000);
  std::puts("Three Bearer clients completed concurrent Chat, Speak and Listen");
}
} // namespace

int main(int argc, char **argv) {
  try {
    CHECK(argc == 4 || argc == 5);
    check_curl(curl_global_init(CURL_GLOBAL_DEFAULT));
    std::string token;
    CHECK(std::getline(std::cin, token) && !token.empty());
    const std::string_view mode(argv[1]);
    if (mode == "upload-admission") {
      upload_admission(argv[2], argv[3], token);
    } else if (mode == "concurrent" || mode == "concurrent-default") {
      std::string tts, llm;
      CHECK(argc == 5 && std::getline(std::cin, tts) && !tts.empty() &&
            std::getline(std::cin, llm) && !llm.empty());
      concurrent(argv[2], argv[3], argv[4], token, tts, llm,
                 mode == "concurrent");
    } else if (mode == "close-cold" || mode == "reset-cold") {
      disconnect_cold_speech(argv[2], argv[3], token, mode == "reset-cold");
    } else if (mode == "drop" || mode == "drop-cold") {
      // Exceed the server's admission bound over time. Each peer drops
      // without sending a close frame, including one active synthesis.
      for (unsigned i = 0; i < 9; ++i) {
        {
          websocket wire(argv[2], argv[3], token);
          if (mode == "drop-cold")
            std::this_thread::sleep_for(50ms);
          else {
            CHECK(has(wire.receive(), R"("type":"Metadata")"));
          }
          if (mode == "drop" && i == 0) {
            wire.text(
                R"({"type":"Speak","text":"The window is open. Please take a moment to listen carefully. "})");
            CHECK(wire.receive().flags & CURLWS_BINARY);
          }
        }
        std::this_thread::sleep_for(75ms);
      }
    } else {
      websocket wire(argv[2], argv[3], token, mode == "setup-timeout");
      if (mode == "speak") {
        speak(wire);
      } else if (mode == "setup-ready") {
        CHECK(has(wire.receive(), R"("type":"Metadata")"));
        // The server's one-second setup window has elapsed, including an
        // owner-loop timer turn. The ready engine can still accept commands.
        CHECK(!wire.receive(clock_type::now() + 2100ms));
        wire.text(R"({"type":"Clear"})");
        CHECK(has(wire.receive(), R"("type":"Cleared")"));
        wire.text(R"({"type":"Close"})");
        wire.close(wire.receive(), 1000);
      } else if (mode == "setup-timeout") {
        unsigned probes = 0;
        const auto deadline = clock_type::now() + 8s;
        for (;;) {
          const auto incoming = wire.receive(deadline);
          CHECK(incoming);
          if (incoming->flags & CURLWS_CLOSE) {
            CHECK(probes > 0 &&
                  incoming->bytes.substr(2) == "Audio setup timed out");
            wire.close(*incoming, 1013);
            break;
          }
          CHECK((incoming->flags & CURLWS_PING) && incoming->bytes == "setup");
          wire.send(incoming->bytes, CURLWS_PONG);
          ++probes;
        }
      } else if (mode == "speak-close-cold") {
        wire.text(R"({"type":"Close"})");
        const auto incoming = wire.receive();
        CHECK(incoming.flags & CURLWS_CLOSE);
        wire.close(incoming, 1000);
      } else if (mode == "overload") {
        CHECK(has(wire.receive(), R"("type":"Metadata")"));
        std::string text = R"({"type":"Speak","text":")";
        for (unsigned i = 0; i < 16; ++i)
          text +=
              "The window is open. Please take a moment to listen carefully. ";
        text += "\"}";
        wire.text(text);
        for (unsigned i = 0; i < 40; ++i)
          wire.text(R"({"type":"Speak","text":"Queued speech. "})");
        for (;;) {
          const auto incoming = wire.receive();
          if (incoming.flags & CURLWS_CLOSE) {
            wire.close(incoming, 1013);
            break;
          }
        }
      } else if (mode == "invalid") {
        CHECK(has(wire.receive(), R"("type":"Metadata")"));
        wire.text("{");
        wire.close(wire.receive(), 1007);
      } else {
        CHECK(mode == "listen" && argc == 5);
        listen(wire, argv[4], [](bool) {}, [] {});
      }
    }
    curl_global_cleanup();
    return 0;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "server audio fixture: %s\n", error.what());
    return 1;
  }
}
