/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_WIRE_JSON_INTERNAL_HPP
#define AILO_WIRE_JSON_INTERNAL_HPP
#include <cstdint>
#include <exception>
#include <functional>
#include <lonejson.h>
#include <memory>
#include <string>
namespace ailo {
namespace client {
using byte_sink = std::function<void(const void *, size_t)>;
// Direct lonejson sink writer. No output collector, including per SSE frame.
class wire_json {
  std::unique_ptr<lonejson, decltype(&lonejson_free)> runtime{nullptr,
                                                              lonejson_free};
  lonejson_writer writer{};
  byte_sink sink;
  size_t remaining;
  std::exception_ptr problem;
  static lonejson_status forward(void *, const void *, size_t,
                                 lonejson_error *) noexcept;
  void check(lonejson_status);

public:
  static constexpr size_t default_limit = 64 * 1024 * 1024;
  explicit wire_json(byte_sink, size_t limit = default_limit);
  ~wire_json();
  wire_json(const wire_json &) = delete;
  void object();
  void end_object();
  void array();
  void end_array();
  void key(const char *);
  void key(const std::string &);
  void string(const std::string &);
  void string(const void *, size_t);
  void string_begin();
  void string_chunk(const void *, size_t);
  void string_end();
  void number_text(const std::string &);
  void number(uint64_t);
  void real(double);
  void boolean(bool);
  void null();
  void value(const std::string &);
  void finish();
};
} // namespace client
} // namespace ailo
#endif
