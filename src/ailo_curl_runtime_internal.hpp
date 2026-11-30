/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_CURL_RUNTIME_INTERNAL_HPP
#define AILO_CURL_RUNTIME_INTERNAL_HPP
#include <curl/curl.h>
#include <mutex>

namespace ailo {
// Artifact transfers and live sockets can overlap. Keep the process runtime
// retained through destruction of every easy handle.
class curl_runtime {
  inline static std::mutex mutex;
  inline static unsigned users = 0;
  CURLcode result = CURLE_OK;

public:
  curl_runtime() {
    std::lock_guard<std::mutex> lock(mutex);
    if (!users)
      result = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (result == CURLE_OK)
      ++users;
  }
  ~curl_runtime() {
    std::lock_guard<std::mutex> lock(mutex);
    if (result == CURLE_OK && !--users)
      curl_global_cleanup();
  }
  curl_runtime(const curl_runtime &) = delete;
  curl_runtime &operator=(const curl_runtime &) = delete;
  CURLcode status() const { return result; }
};
} // namespace ailo
#endif
