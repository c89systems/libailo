/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/audio_ws.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string_view>

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      std::fprintf(stderr, "%d: %s\n", __LINE__, #condition);                  \
      std::abort();                                                            \
    }                                                                          \
  } while (0)

namespace {
using work = std::function<void(int64_t, int64_t)>;
ailo_audio_ws *during_inference = nullptr;
unsigned completed_units = 0, pcm_frames = 0, cleared = 0;

int send(void *, ailo_audio_ws_kind kind, const void *bytes, size_t size) {
  if (kind == AILO_AUDIO_WS_BINARY)
    ++pcm_frames;
  else if (std::string_view(static_cast<const char *>(bytes), size)
               .find(R"("type":"Cleared")") != std::string_view::npos)
    ++cleared;
  return 1;
}

int close(void *) { return 1; }
} // namespace

// Wrap the private LP64 C++ symbol only in this static test. The original
// dispatcher still runs its real work on a single native inference thread.
extern "C" void run_work(int64_t, int64_t, const work &) asm(
    "__real__ZN3vox12parallel_forEllRKSt8functionIFvllEE");
extern "C" void track_work(int64_t, int64_t, const work &) asm(
    "__wrap__ZN3vox12parallel_forEllRKSt8functionIFvllEE");

extern "C" void track_work(int64_t total, int64_t grain, const work &task) {
  if (!during_inference) {
    run_work(total, grain, task);
    return;
  }
  run_work(total, grain, [&](int64_t first, int64_t end) {
    task(first, end);
    if (++completed_units == 1)
      during_inference->interrupt(during_inference);
  });
}

int main(int argc, char **argv) {
  CHECK(argc == 2);
  ailo_tts_model_config config{};
  config.source.local_path = argv[1];
  config.source.offline = 1;
  config.threads = 1;
  ailo_tts_model *model = nullptr;
  ailo_error error{};
  CHECK(ailo_tts_model_open(&config, &model, &error) == AILO_OK);
  ailo_speak_ws_config voice{};
  voice.model = model;
  const ailo_audio_ws_transport transport{nullptr, send, close};
  ailo_audio_ws *session = nullptr;
  CHECK(ailo_speak_ws_new(&voice, &transport, &session, &error) == AILO_OK);
  constexpr std::string_view speech =
      R"({"type":"Speak","text":"The window is open so we can hear the birds in the garden. "})";
  during_inference = session;
  CHECK(session->receive(session, AILO_AUDIO_WS_TEXT, speech.data(),
                         speech.size(), &error) == AILO_CANCELLED);
  during_inference = nullptr;
  CHECK(completed_units == 1 && pcm_frames == 0);
  constexpr std::string_view clear = R"({"type":"Clear"})";
  CHECK(session->receive(session, AILO_AUDIO_WS_TEXT, clear.data(),
                         clear.size(), &error) == AILO_OK);
  CHECK(cleared == 1);
  session->destroy(session);
  ailo_tts_model_close(model);
}
