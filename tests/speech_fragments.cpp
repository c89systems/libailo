/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/audio_ws.h"
#include "ailo_audio_capture_internal.h"
#include "ailo_speech_diarization.hpp"
#include "ailo_speech_text_internal.hpp"
#include <FLAC/stream_encoder.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <glint/glint.h>
#include <memory>
#include <opus.h>
#include <string>
#include <type_traits>
#include <unistd.h>
#include <vector>

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::fprintf(stderr, "%d: %s\n", __LINE__, #condition);                  \
      std::abort();                                                            \
    }                                                                          \
  } while (0)

namespace {
struct snapshot {
  const char *text;
  unsigned flags = 0;
};
struct recognizer {
  ailo_speech_turn_sink sink = nullptr;
  void *user = nullptr;
  std::vector<snapshot> interim;
  snapshot final;
  size_t position = 0;
} scripted;

struct wire {
  std::vector<std::string> events;
  bool closed = false;
  static int send(void *user, ailo_audio_ws_kind kind, const void *bytes,
                  size_t size) {
    auto &self = *static_cast<wire *>(user);
    CHECK(kind == AILO_AUDIO_WS_TEXT && !self.closed);
    try {
      self.events.emplace_back(static_cast<const char *>(bytes), size);
      return 1;
    } catch (...) {
      return -1;
    }
  }
  static int close(void *user) {
    static_cast<wire *>(user)->closed = true;
    return 1;
  }
  bool saw(size_t index, const char *expected) const {
    return index < events.size() &&
           events[index].find(expected) != std::string::npos;
  }
};

struct session {
  wire output;
  ailo_audio_ws *handle = nullptr;
  ailo_error error{};
  std::array<unsigned char, AILO_TRANSCRIPTION_MAX_PACKET_BYTES> opus;
  size_t length = 0;
  session(const char *fixture, bool diarize, bool punctuate = false) {
    int status = OPUS_OK;
    const std::unique_ptr<OpusEncoder, decltype(&opus_encoder_destroy)> encoder(
        opus_encoder_create(AILO_SPEECH_SAMPLE_RATE, 1, OPUS_APPLICATION_VOIP,
                            &status),
        opus_encoder_destroy);
    CHECK(status == OPUS_OK && encoder);
    const std::array<opus_int16, AILO_TRANSCRIPTION_FRAME_SAMPLES> silence{};
    const auto bytes = opus_encode(encoder.get(), silence.data(),
                                   silence.size(), opus.data(), opus.size());
    CHECK(bytes > 0);
    length = static_cast<size_t>(bytes);
    ailo_artifact_source source{};
    source.local_path = fixture;
    ailo_speech_receiver_config config{};
    config.recognizer = &source;
    config.enable_diarization = diarize;
    config.diarization = &source;
    config.enable_punctuation = punctuate;
    config.punctuation_model = config.punctuation_vocabulary = &source;
    const ailo_audio_ws_transport transport{&output, wire::send, wire::close};
    CHECK(ailo_listen_ws_new(&config, &transport, &handle, &error) == AILO_OK);
    CHECK(output.saw(0, "\"type\":\"Metadata\""));
  }
  ~session() { handle->destroy(handle); }
  void packet() {
    CHECK(handle->receive(handle, AILO_AUDIO_WS_BINARY, opus.data(), length,
                          &error) == AILO_OK);
  }
  ailo_status clock() {
    constexpr char message[] =
        R"({"type":"AudioClock","epoch_ms":100000,"pre_skip_ms":1})";
    return handle->receive(handle, AILO_AUDIO_WS_TEXT, message,
                           sizeof(message) - 1, &error);
  }
  void finish() {
    constexpr char close[] = "{\"type\":\"CloseStream\"}";
    CHECK(handle->receive(handle, AILO_AUDIO_WS_TEXT, close, sizeof(close) - 1,
                          &error) == AILO_OK);
    CHECK(output.closed);
  }
};

void check_timed_pieces() {
  const std::vector<std::string> vocab{"▁hello", "▁你", "好", "世", "界"};
  const std::vector<pk::TokenInfo> tokens{
      {0, 0, 1, 2}, {1, 2, 1, 1}, {2, 3, 1, 1}, {3, 4, 1, 1}, {4, 5, 1, 1}};
  const auto groups = ailo::speech::group_speech_tokens(tokens, vocab, false);
  CHECK(groups.size() == 5 && groups[0].word.text == "hello" &&
        groups[1].word.text == "你" && !groups[1].joined &&
        groups[2].word.text == "好" && groups[2].joined &&
        groups[2].word.start == 3 && groups[2].word.end == 4 &&
        groups[4].word.text == "界" && groups[4].joined);
  const auto held =
      ailo::speech::group_speech_tokens({tokens[4]}, vocab, groups[4].joined);
  CHECK(held.size() == 1 && held[0].word.text == "界" && held[0].joined);
  const auto punctuated = ailo::speech::group_speech_tokens(
      {{0, 0, 1, 1}, {1, 1, 1, 1}, {2, 2, 1, 1}, {3, 3, 1, 1}},
      {"▁你", "好", "_", "!"}, false);
  CHECK(punctuated.size() == 2 && punctuated[0].word.text == "你" &&
        punctuated[1].joined && punctuated[1].word.text == "好!");
  const auto internal_punctuation = ailo::speech::group_speech_tokens(
      {{0, 0, 1, 1}, {1, 1, 1, 1}, {2, 2, 1, 1}, {3, 3, 1, 1}},
      {"▁你", "_", "!", "好"}, false);
  CHECK(internal_punctuation.size() == 2 &&
        internal_punctuation[0].word.text == "你!" &&
        internal_punctuation[0].word.end == 1 &&
        internal_punctuation[1].joined &&
        internal_punctuation[1].word.text == "好" &&
        internal_punctuation[1].word.start == 3);
}

void check_file_peaks(const char *fixture) {
  auto path =
      (std::filesystem::path(fixture).parent_path() / "peaks.XXXXXX").string();
  const int fd = mkstemp(path.data());
  CHECK(fd >= 0);
  auto *file = fdopen(fd, "wb");
  CHECK(file);
  // IEEE float WAV with a normal 20 ms block followed by four hot samples.
  constexpr std::array<unsigned char, 44> header{
      'R', 'I', 'F',  'F',  0x34, 0x05, 0,   0,    'W',  'A', 'V',
      'E', 'f', 'm',  't',  ' ',  16,   0,   0,    0,    3,   0,
      1,   0,   0x80, 0x3e, 0,    0,    0,   0xfa, 0,    0,   4,
      0,   32,  0,    'd',  'a',  't',  'a', 0x10, 0x05, 0,   0};
  std::array<float, 324> pcm;
  pcm.fill(0.75f);
  pcm[320] = 1.125f;
  pcm[321] = 1.5f;
  pcm[322] = -1.125f;
  pcm[323] = -1.5f;
  CHECK(fwrite(header.data(), 1, header.size(), file) == header.size());
  CHECK(fwrite(pcm.data(), sizeof(float), pcm.size(), file) == pcm.size());
  CHECK(fclose(file) == 0);

  ailo_error error{};
  std::vector<float> decoded;
  const auto status = ailo::client::decode_audio_file(
      path.c_str(),
      [&](const float *samples, size_t count) {
        decoded.insert(decoded.end(), samples, samples + count);
        return AILO_OK;
      },
      &error);
  CHECK(unlink(path.c_str()) == 0);
  CHECK(status == AILO_OK && decoded.size() == pcm.size());
  for (size_t i = 0; i < pcm.size(); ++i)
    CHECK(std::abs(decoded[i] - (i < 320 ? pcm[i] : pcm[i] / 1.5f)) < 0.00001f);
}

void check_mp3_peaks(const char *fixture) {
  auto path = (std::filesystem::path(fixture).parent_path() / "mp3-peak.XXXXXX")
                  .string();
  const int fd = mkstemp(path.data());
  CHECK(fd >= 0);
  auto *file = fdopen(fd, "wb");
  CHECK(file);
  glint_config config{};
  config.sample_rate = AILO_SPEECH_SAMPLE_RATE;
  config.num_channels = 1;
  config.mode = GLINT_MONO;
  config.bitrate = 64;
  config.quality = GLINT_QUALITY_NORMAL;
  const std::unique_ptr<std::remove_pointer_t<glint_t>,
                        decltype(&glint_destroy)>
      encoder(glint_create(&config), glint_destroy);
  CHECK(encoder);
  std::vector<int16_t> pcm(glint_samples_per_frame(encoder.get()));
  const int16_t *input = pcm.data();
  for (size_t frame = 0; frame < 10; ++frame) {
    // Transitions at full scale ring past full scale in MP3 synthesis.
    for (size_t i = 0; i < pcm.size(); ++i)
      pcm[i] = ((frame * pcm.size() + i) / 17) % 2 ? 32767 : -32768;
    int bytes = 0;
    const auto *packet = glint_encode(encoder.get(), &input, &bytes);
    CHECK(bytes >= 0);
    if (bytes)
      CHECK(fwrite(packet, 1, bytes, file) == size_t(bytes));
  }
  int bytes = 0;
  const auto *tail = glint_flush(encoder.get(), &bytes);
  if (bytes > 0)
    CHECK(fwrite(tail, 1, bytes, file) == size_t(bytes));
  CHECK(fclose(file) == 0);

  ailo_error error{};
  unsigned normalized_blocks = 0, repeated_ceiling = 0;
  const auto status = ailo::client::decode_audio_file(
      path.c_str(),
      [&](const float *samples, size_t count) {
        bool normalized = false;
        for (size_t i = 0; i < count; ++i) {
          const auto sample = samples[i];
          CHECK(std::isfinite(sample) && std::abs(sample) <= 1.0f);
          normalized |= std::abs(sample) == 1.0f;
          if (i && sample == samples[i - 1] && std::abs(sample) >= 0.999f)
            ++repeated_ceiling;
        }
        normalized_blocks += normalized;
        return AILO_OK;
      },
      &error);
  CHECK(unlink(path.c_str()) == 0);
  CHECK(status == AILO_OK && normalized_blocks && !repeated_ceiling);
}

void check_flac_length(const char *fixture) {
  auto path =
      (std::filesystem::path(fixture).parent_path() / "flac-count.XXXXXX")
          .string();
  const int fd = mkstemp(path.data());
  CHECK(fd >= 0 && close(fd) == 0);
  const std::unique_ptr<FLAC__StreamEncoder,
                        decltype(&FLAC__stream_encoder_delete)>
      encoder(FLAC__stream_encoder_new(), FLAC__stream_encoder_delete);
  CHECK(encoder && FLAC__stream_encoder_set_channels(encoder.get(), 1) &&
        FLAC__stream_encoder_set_bits_per_sample(encoder.get(), 16) &&
        FLAC__stream_encoder_set_sample_rate(encoder.get(), 44100) &&
        FLAC__stream_encoder_set_blocksize(encoder.get(), 1024));
  CHECK(FLAC__stream_encoder_init_file(encoder.get(), path.c_str(), nullptr,
                                       nullptr) ==
        FLAC__STREAM_ENCODER_INIT_STATUS_OK);
  std::array<FLAC__int32, 4096> pcm;
  for (size_t i = 0; i < pcm.size(); ++i)
    pcm[i] = (int(i % 51) - 25) * 1000;
  CHECK(FLAC__stream_encoder_process_interleaved(encoder.get(), pcm.data(),
                                                 pcm.size()));
  CHECK(FLAC__stream_encoder_finish(encoder.get()));

  ailo_error error{};
  auto sink = [](const float *, size_t) { return AILO_OK; };
  CHECK(ailo::client::decode_audio_file(path.c_str(), sink, &error) == AILO_OK);
  const auto size = std::filesystem::file_size(path);
  CHECK(size > 32 && truncate(path.c_str(), size - 10) == 0);
  CHECK(ailo::client::decode_audio_file(path.c_str(), sink, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(unlink(path.c_str()) == 0);
}
} // namespace

// Supply exactly the recognizer snapshots needed to test text and metadata.
// The production receiver, Opus decoder, and WebSocket adapter stay in use.
extern "C" ailo_status
__wrap_ailo_speech_model_open(const ailo_speech_model_config *,
                              ailo_speech_model **out, ailo_error *) {
  *out = reinterpret_cast<ailo_speech_model *>(&scripted);
  return AILO_OK;
}
extern "C" void __wrap_ailo_speech_model_close(ailo_speech_model *) {}
extern "C" ailo_status
__wrap_ailo_speech_stream_open_turns(ailo_speech_model *,
                                     const ailo_speech_turn_config *,
                                     ailo_speech_turn_sink sink, void *user,
                                     ailo_speech_stream **out, ailo_error *) {
  scripted.sink = sink;
  scripted.user = user;
  *out = reinterpret_cast<ailo_speech_stream *>(&scripted);
  return AILO_OK;
}
extern "C" ailo_status __wrap_ailo_speech_stream_push(ailo_speech_stream *,
                                                      const float *, size_t,
                                                      ailo_error *) {
  CHECK(scripted.position < scripted.interim.size());
  const auto &step = scripted.interim[scripted.position++];
  CHECK(scripted.sink(scripted.user, AILO_SPEECH_INTERIM, 1, step.flags,
                      step.text,
                      std::char_traits<char>::length(step.text)) > 0);
  return AILO_OK;
}
extern "C" ailo_status __wrap_ailo_speech_stream_finish(ailo_speech_stream *,
                                                        ailo_error *) {
  const auto &step = scripted.final;
  CHECK(scripted.sink(scripted.user, AILO_SPEECH_FINAL, 1, step.flags,
                      step.text,
                      std::char_traits<char>::length(step.text)) > 0);
  return AILO_OK;
}
extern "C" void __wrap_ailo_speech_stream_close(ailo_speech_stream *) {}
extern "C" void __wrap_ailo_speech_stream_enable_timing(ailo_speech_stream *) {}
extern "C" uint64_t
__wrap_ailo_speech_stream_sample_at(const ailo_speech_stream *, size_t offset) {
  return uint64_t(offset) * (AILO_SPEECH_SAMPLE_RATE / 1000);
}
extern "C" ailo_status __wrap_ailo_speech_punctuation_open(
    const char *, const char *, ailo_speech_punctuation **out, ailo_error *) {
  *out = reinterpret_cast<ailo_speech_punctuation *>(&scripted);
  return AILO_OK;
}
extern "C" void
__wrap_ailo_speech_punctuation_close(ailo_speech_punctuation *) {}

int main(int argc, char **argv) {
  CHECK(argc == 2);
  check_timed_pieces();
  check_file_peaks(argv[1]);
  check_mp3_peaks(argv[1]);
  check_flac_length(argv[1]);
  // The buffer was queued 70 ms ago. Graph delay is 45 ms at 48 kHz,
  // plus 10 ms in the resampler at the 16 kHz capture rate.
  const auto delay = ailo_audio_capture_latency_ns(2160, 1, 48000, 160);
  CHECK(ailo_audio_frame_epoch_ms(2000000000, 999900000, 1000100000, 930000000,
                                  delay) == 1875);
  CHECK(ailo_audio_frame_epoch_ms(2000000000, 999900000, 1020100000, 930000000,
                                  delay) == 0);
  for (const bool punctuate : {false, true}) {
    scripted = {};
    scripted.interim = {{"你好世界"}, {"你好世界你好"}};
    scripted.final = {"你好世界你好"};
    session listen(argv[1], false, punctuate);
    if (punctuate) {
      CHECK(listen.clock() == AILO_OK);
      CHECK(listen.clock() == AILO_INVALID_ARGUMENT);
    }
    listen.packet();
    CHECK(listen.output.events.size() == 2 &&
          listen.output.saw(1, "\"text\":\"你好世\"") &&
          listen.output.saw(1, punctuate ? "\"timestamp_ms\":100000"
                                         : "\"timestamp_ms\":0") &&
          listen.output.saw(1, punctuate ? "\"timestamp_clock\":\"unix\""
                                         : "\"timestamp_clock\":\"audio\"") &&
          !listen.output.saw(1, "join_previous"));
    listen.packet();
    CHECK(listen.output.events.size() == 3 &&
          listen.output.saw(2, "\"text\":\"界你\"") &&
          listen.output.saw(2, punctuate ? "\"timestamp_ms\":100008"
                                         : "\"timestamp_ms\":9") &&
          listen.output.saw(2, "\"join_previous\":true"));
    listen.finish();
    CHECK(listen.output.events.size() == 5 &&
          listen.output.saw(3, "\"text\":\"好\"") &&
          listen.output.saw(3, "\"join_previous\":true") &&
          listen.output.saw(4, "\"type\":\"TurnEnd\""));
  }
  {
    scripted = {};
    scripted.interim = {{"hello 世"}, {"hello 世界"}};
    scripted.final = {"hello 世界"};
    session listen(argv[1], false);
    listen.packet();
    CHECK(listen.output.saw(1, "\"text\":\"hello\""));
    listen.packet();
    CHECK(listen.output.saw(2, "\"text\":\"世\"") &&
          !listen.output.saw(2, "join_previous"));
    listen.finish();
    CHECK(listen.output.saw(3, "\"text\":\"界\"") &&
          listen.output.saw(3, "\"join_previous\":true"));
  }
  {
    scripted = {};
    scripted.interim = {{"first second"},
                        {"first second", AILO_SPEECH_TURN_OVERLAP}};
    scripted.final = {"first second", AILO_SPEECH_TURN_OVERLAP};
    session listen(argv[1], true);
    listen.packet();
    CHECK(listen.output.events.size() == 3 &&
          listen.output.saw(1, "\"overlap\":false") &&
          listen.output.saw(2, "\"text\":\"first\""));
    listen.packet();
    CHECK(listen.output.events.size() == 4 &&
          listen.output.saw(3, "\"type\":\"Diarization\"") &&
          listen.output.saw(3, "\"overlap\":true") &&
          !listen.output.saw(3, "\"text\""));
    listen.finish();
    CHECK(listen.output.events.size() == 6 &&
          listen.output.saw(4, "\"text\":\"second\"") &&
          !listen.output.saw(4, "join_previous") &&
          listen.output.saw(5, "\"type\":\"TurnEnd\""));
  }
}
