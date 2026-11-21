/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "worker_stack.hpp"
#include <cstdio>

extern "C" int ailo_mnn_contract();

int main() {
  try {
    int status = 1;
    ailo_test::on_small_worker([&] { status = ailo_mnn_contract(); });
    return status;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 1;
  }
}
