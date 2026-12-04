/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/model.h"
#include "ailo/tts.h"
#include "ailo_model_defaults.hpp"

#include <cstdio>
#include <initializer_list>

int main() {
  using namespace ailo::model;
  for (const auto *pin : {&text_default, &recognizer_default, &vad_default,
                          &diarization_default, &rfdetr_default}) {
    const auto source = with_default({}, *pin);
    char *path = nullptr;
    ailo_error error{};
    if (ailo_model_acquire(&source, &path, &error) != AILO_OK) {
      std::fprintf(stderr, "%s: %s\n", pin->file, error.message);
      return 1;
    }
    // Text and speech resolve their pins from the cache. The server requires
    // an explicit path to register the optional vision route.
    if (pin == &rfdetr_default)
      std::puts(path);
    ailo_string_free(path);
  }
  const ailo_tts_model_config voice{};
  char *path = nullptr;
  ailo_error error{};
  if (ailo_tts_model_acquire(&voice, &path, &error) != AILO_OK) {
    std::fprintf(stderr, "Kokoro: %s\n", error.message);
    return 1;
  }
  ailo_string_free(path);
  return std::fflush(stdout) != 0;
}
