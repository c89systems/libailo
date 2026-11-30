/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_SERVING_INTERNAL_HPP
#define AILO_SERVING_INTERNAL_HPP
#include "ailo/openai.h"
#include <memory>

namespace ailo::client {
// Standalone server resource owner. Each client still has its own namespace
// and request state. The repository opens on its first storage operation.
struct serving_resources {
  ailo_record_repository repository{};
  std::shared_ptr<void> repository_owner;
  ailo_status configure(const char *, const char *, ailo_error *);
  ailo_status open_client(const ailo_client_config &, ailo_client **,
                          ailo_error *) const;
};
} // namespace ailo::client
#endif
