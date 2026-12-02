/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_client_internal.hpp"
#include "ailo_wire_json_internal.hpp"
#include <cstring>
namespace ailo {
namespace client {
lonejson_status wire_json::forward(void *user, const void *data, size_t size,
                                   lonejson_error *) noexcept {
  auto &self = *static_cast<wire_json *>(user);
  try {
    // The sink writer does not enforce the runtime's buffered output limit.
    if (size > self.remaining)
      throw failure(AILO_OUT_OF_RANGE, "API JSON exceeds its byte limit");
    self.sink(data, size);
    self.remaining -= size;
    return LONEJSON_STATUS_OK;
  } catch (...) {
    self.problem = std::current_exception();
    return LONEJSON_STATUS_IO_ERROR;
  }
}
void wire_json::check(lonejson_status status) {
  if (problem)
    std::rethrow_exception(problem);
  if (status != LONEJSON_STATUS_OK)
    throw failure(status == LONEJSON_STATUS_ALLOCATION_FAILED
                      ? AILO_NO_MEMORY
                      : AILO_OUT_OF_RANGE,
                  "API JSON exceeds its serialization limits");
}
wire_json::wire_json(byte_sink output, size_t limit)
    : sink(std::move(output)), remaining(limit) {
  auto config = lonejson_default_config();
  config.write_max_output_bytes = limit;
  // Nested values are validated incrementally. Apply the enclosing byte
  // budget to their strings too, including retained text and base64 media.
  config.json_value_max_total_bytes = config.json_value_max_string_bytes =
      limit;
  runtime.reset(lonejson_new(&config, nullptr));
  if (!runtime)
    throw std::bad_alloc();
  try {
    check(lonejson_writer_init_sink(runtime.get(), &writer, forward, this,
                                    nullptr));
  } catch (...) {
    lonejson_writer_cleanup(&writer);
    throw;
  }
}
wire_json::~wire_json() { lonejson_writer_cleanup(&writer); }
void wire_json::object() { check(writer.begin_object(&writer, nullptr)); }
void wire_json::end_object() { check(writer.end_object(&writer, nullptr)); }
void wire_json::array() { check(writer.begin_array(&writer, nullptr)); }
void wire_json::end_array() { check(writer.end_array(&writer, nullptr)); }
void wire_json::key(const char *key) {
  check(writer.key(&writer, key, std::strlen(key), nullptr));
}
void wire_json::key(const std::string &key) {
  check(writer.key(&writer, key.data(), key.size(), nullptr));
}
void wire_json::string(const std::string &value) {
  string(value.data(), value.size());
}
void wire_json::string(const void *value, size_t size) {
  check(writer.string(&writer, value, size, nullptr));
}
void wire_json::string_begin() { check(writer.string_begin(&writer, nullptr)); }
void wire_json::string_chunk(const void *p, size_t n) {
  check(writer.string_chunk(&writer, p, n, nullptr));
}
void wire_json::string_end() { check(writer.string_end(&writer, nullptr)); }
void wire_json::number_text(const std::string &n) {
  check(writer.number_text(&writer, n.data(), n.size(), nullptr));
}
void wire_json::number(uint64_t n) { check(writer.u64(&writer, n, nullptr)); }
void wire_json::real(double n) { check(writer.f64(&writer, n, nullptr)); }
void wire_json::boolean(bool v) { check(writer.bool_fn(&writer, v, nullptr)); }
void wire_json::null() { check(writer.null_fn(&writer, nullptr)); }
void wire_json::value(const std::string &json) {
  check(lonejson_writer_json_value_buffer(&writer, json.data(), json.size(),
                                          nullptr));
}
void wire_json::finish() { check(writer.finish(&writer, nullptr)); }
} // namespace client
} // namespace ailo
