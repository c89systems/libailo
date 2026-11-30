/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_SERVING_INTERNAL_HPP
#define AILO_SERVING_INTERNAL_HPP
#include "ailo/cache.h"
#include "ailo/openai.h"
#include "ailo/roboflow.h"
#include <atomic>
#include <memory>

namespace ailo::client {
struct serving_model;
// Standalone server resource owner. Each client still has its own namespace
// and request state. The repository opens on its first storage operation.
class serving_resources {
  ailo_client_config model{};
  ailo_record_repository repository{};
  std::shared_ptr<void> repository_owner;
  std::shared_ptr<serving_model> shared_model;
  std::unique_ptr<ailo_cache, decltype(&ailo_cache_destroy)> cache{
      nullptr, ailo_cache_destroy};

public:
  // The executable owns the model settings and path strings for its lifetime.
  ailo_status configure(const ailo_client_config &, const char *, const char *,
                        ailo_error *);
  ailo_status open_client(const char *namespace_id,
                          const std::atomic<bool> *disconnected, ailo_client **,
                          ailo_error *) const;
};
} // namespace ailo::client

namespace ailo::roboflow {
// The standalone transport owns this cancellation flag until return.
ailo_status handle_request(ailo_roboflow_handler *, const ailo_http_request *,
                           const ailo_http_transport *, ailo_roboflow_info *,
                           ailo_error *, const std::atomic<bool> *);
} // namespace ailo::roboflow
#endif
