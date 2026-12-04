/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/tts.h"
#include "ailo_model_internal.hpp"
#include <cfenv>
#include <cstdio>

int main(int argc, char **argv) {
  if ((argc != 2 && argc != 4) || std::fesetround(FE_UPWARD) ||
      std::feraiseexcept(FE_INEXACT))
    return 2;
  const int exceptions = std::fetestexcept(FE_ALL_EXCEPT);
  ailo_tts_model_config config{};
  config.source.cache_root = argv[1];
  if (argc == 2) {
    config.source.offline = 1;
    char *file = nullptr;
    ailo_error error{};
    if (ailo_tts_model_acquire(&config, &file, &error) != AILO_OK) {
      std::fprintf(stderr, "%s\n", error.message);
      return 1;
    }
    std::puts(file);
    ailo_string_free(file);
  } else {
    try {
      const auto file = ailo::model::prepare_kokoro(
          config.source, {argv[2], argv[3]},
          {argv[2], argv[3], "/misaki-0.9.4-py3-none-any.whl"});
      std::puts(file.c_str());
    } catch (const std::exception &error) {
      std::fprintf(stderr, "%s\n", error.what());
      return 1;
    }
  }
  return std::fegetround() != FE_UPWARD ||
         std::fetestexcept(FE_ALL_EXCEPT) != exceptions;
}
