/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/model.h"
#include "ailo/tts.h"
#include "ailo_model_defaults.hpp"

#include <cstdio>
#include <initializer_list>

int main() {
  using namespace ailo::model;
  for (const auto *pin : {&server_text_default, &recognizer_default, &vad_default,
                          &diarization_default, &rfdetr_default}) {
    const auto source = with_default({}, *pin);
    char *path = nullptr;
    ailo_error error{};
    if (ailo_model_acquire(&source, &path, &error) != AILO_OK) {
      std::fprintf(stderr, "%s: %s\n", pin->file, error.message);
      return 1;
    }
    // Export the pinned recognizer for trained TTS checks and the explicit
    // model path required to register this optional vision route.
    if (pin == &recognizer_default)
      std::printf("recognizer=%s\n", path);
    if (pin == &rfdetr_default)
      std::printf("vision=%s\n", path);
    ailo_string_free(path);
  }
  const ailo_tts_model_config voice{};
  char *path = nullptr;
  ailo_error error{};
  if (ailo_tts_model_acquire(&voice, &path, &error) != AILO_OK) {
    std::fprintf(stderr, "Kokoro: %s\n", error.message);
    return 1;
  }
  std::printf("voice=%s\n", path);
  ailo_string_free(path);
  return std::fflush(stdout) != 0;
}
