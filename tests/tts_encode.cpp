/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_tts_encode_internal.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <pthread.h>
#include <string>
#include <thread>

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::fprintf(stderr, "%d: %s\n", __LINE__, #condition);                  \
      std::abort();                                                            \
    }                                                                          \
  } while (0)

namespace {
using namespace ailo::tts;
using encoder_ptr = std::unique_ptr<audio_encoder, decltype(&encoder_close)>;
struct close_file {
  void operator()(FILE *file) const { CHECK(std::fclose(file) == 0); }
};

constexpr std::array formats{"pcm", "wav", "flac", "mp3", "aac", "opus"};
constexpr size_t sample_count = 2 * AILO_TTS_SAMPLE_RATE + 37;

struct encoder_run {
  const audio_encoding *encoding;
  std::atomic<unsigned> *ready;
  std::string path;
  int accept;
  size_t bytes = 0;
  size_t writes = 0;
  FILE *output = nullptr;

  static int sink(void *user, const void *data, size_t size) {
    auto &run = *static_cast<encoder_run *>(user);
    CHECK(data && size > 0 && size <= 8192);
    run.bytes += size;
    ++run.writes;
    if (run.output)
      CHECK(std::fwrite(data, 1, size, run.output) == size);
    return run.accept;
  }
};

float sample(size_t index) {
  constexpr double tau = 6.283185307179586;
  const double seconds = static_cast<double>(index) / AILO_TTS_SAMPLE_RATE;
  const double gain = index % 3700 < 2000 ? 0.62 : 0.14;
  return static_cast<float>(
      gain * (0.7 * std::sin(tau * (400 * seconds + 45 * seconds * seconds)) +
              0.3 * std::sin(tau * 2150 * seconds)));
}

void *encode(void *opaque) {
  auto &run = *static_cast<encoder_run *>(opaque);
  std::unique_ptr<FILE, close_file> output;
  if (!run.path.empty()) {
    output.reset(std::fopen(run.path.c_str(), "wb"));
    CHECK(output);
    run.output = output.get();
  }
  if (run.ready) {
    run.ready->fetch_add(1);
    while (run.ready->load() != 2)
      std::this_thread::yield();
  }

  ailo_error error{};
  audio_encoder *raw = nullptr;
  const auto status =
      encoder_open(run.encoding->format, encoder_run::sink, &run, &raw, &error);
  if (status != AILO_OK)
    std::fprintf(stderr, "%s: %s\n", run.encoding->name, error.message);
  CHECK(status == AILO_OK);
  const encoder_ptr encoder(raw, encoder_close);
  CHECK(!run.writes && encoder_push(raw, nullptr, 0) > 0);

  std::array<float, 431> pcm;
  int accepted = 1;
  for (size_t offset = 0; offset < sample_count;) {
    const size_t count = std::min(pcm.size(), sample_count - offset);
    for (size_t i = 0; i < count; ++i)
      pcm[i] = sample(offset + i);
    accepted = encoder_push(raw, pcm.data(), count);
    if (accepted <= 0)
      break;
    offset += count;
    if (offset > AILO_TTS_SAMPLE_RATE / 3)
      CHECK(run.writes > 3 && run.bytes > 256);
  }

  if (run.accept > 0) {
    CHECK(accepted > 0 && encoder_finish(raw, &error) == AILO_OK);
    CHECK(encoder_finish(raw, &error) == AILO_INVALID_ARGUMENT);
    CHECK(run.bytes > 1000 && run.writes > 8);
  } else {
    CHECK(accepted == run.accept && run.writes == 1);
    const auto expected = run.accept == 0 ? AILO_CANCELLED : AILO_SINK_FAILED;
    CHECK(encoder_error(raw, &error) == expected);
    CHECK(encoder_finish(raw, &error) == expected);
    CHECK(run.writes == 1);
  }
  const auto writes = run.writes;
  CHECK(encoder_push(raw, pcm.data(), pcm.size()) < 0);
  CHECK(run.writes == writes);
  return nullptr;
}

void exercise(const audio_encoding *format, const char *directory) {
  std::string path;
  if (directory)
    path = std::string(directory) + "/fixture." + format->name;
  std::atomic<unsigned> ready{0};
  encoder_run first{format, &ready, path, 1};
  encoder_run second{format, &ready, {}, 1};
  pthread_attr_t attrs;
  pthread_t a, b;
  CHECK(pthread_attr_init(&attrs) == 0);
  CHECK(pthread_attr_setstacksize(&attrs, 128U * 1024U) == 0);
  CHECK(pthread_create(&a, &attrs, encode, &first) == 0);
  CHECK(pthread_create(&b, &attrs, encode, &second) == 0);
  CHECK(pthread_attr_destroy(&attrs) == 0);
  CHECK(pthread_join(a, nullptr) == 0);
  CHECK(pthread_join(b, nullptr) == 0);
  CHECK(first.bytes == second.bytes && first.writes == second.writes);
  encoder_run cancel{format, nullptr, {}, 0};
  encoder_run fail{format, nullptr, {}, -1};
  encode(&cancel);
  encode(&fail);
}
} // namespace

int main(int argc, char **argv) {
  CHECK(argc <= 2 && !find_encoding("mp4"));
  for (const char *name : formats) {
    const auto *encoding = find_encoding(name);
    CHECK(encoding);
    exercise(encoding, argc == 2 ? argv[1] : nullptr);
  }
}
