/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_ROBOFLOW_INTERNAL_HPP
#define AILO_ROBOFLOW_INTERNAL_HPP
#include "ailo/roboflow.h"
#include "ailo_client_internal.hpp"
#include "ailo_store_internal.hpp"
#include "ailo_wire_json_internal.hpp"
#include <chrono>
#include <cstdint>
#include <map>
namespace ailo {
namespace roboflow {
using client::wire_json;
using client::storage::value;
using clock = std::chrono::steady_clock;
struct rejection : client::failure {
  int http;
  rejection(int h, ailo_status s, const std::string &message)
      : failure(s, message), http(h) {}
};
[[noreturn]] void invalid(const char *message);
std::string uuid();
std::string decode_component(std::string_view, bool form = false);
std::string media_type(const char *);
std::map<std::string, std::string> query(std::string_view);
value parse(const void *, size_t, size_t);
const value *field(const value &, const char *);
std::string text(const value &, const char *);
double real(const value &);
bool boolean(const value &);
struct input_image {
  bool url = false;
  std::string bytes;
};
struct inference_request {
  std::string model, id;
  std::vector<input_image> images;
  std::vector<std::string> classes;
  ailo_vision_rfdetr_options options{};
  uint32_t max_candidates = 3000;
  bool batch = false, rle = false;
  inference_request();
};
inference_request request_json(const value &, size_t);
inference_request request_legacy(const ailo_http_request &,
                                 const std::string &model,
                                 const std::map<std::string, std::string> &);
std::string base64(std::string_view, const std::function<void()> &);
void mask_rle(wire_json &, const ailo_vision_detection &,
              const std::function<void()> &);
void mask_polygon(wire_json &, const ailo_vision_detection &, size_t,
                  const std::function<void()> &);
} // namespace roboflow
} // namespace ailo
#endif
