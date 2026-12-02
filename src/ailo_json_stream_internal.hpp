#ifndef AILO_JSON_STREAM_INTERNAL_HPP
#define AILO_JSON_STREAM_INTERNAL_HPP

#include "ailo_client_internal.hpp"
#include <exception>
#include <lonejson.h>

namespace ailo {
namespace client {
// Compose public lonejson push parsing and a mapped JSON_VALUE visitor. The
// synthetic one-item wrapper is constant framing, never a captured JSON value.
class json_stream {
  struct record {
    lonejson_json_value value;
  } item{};
  std::unique_ptr<lonejson, decltype(&lonejson_free)> runtime{nullptr,
                                                              lonejson_free};
  lonejson_array_stream *stream = nullptr;
  size_t bytes = 0, limit;
  unsigned completed = 0;
  bool seen = false, finished = false;
  lonejson_path_value_visitor visitor{}, proxy{};
  void *user;
  std::exception_ptr callback_error;
  template <auto Member, typename... Args>
  static lonejson_status forward(void *data, const lonejson_value_path *path,
                                 Args... args) noexcept {
    auto &self = *static_cast<json_stream *>(data);
    if (!path->segment_count)
      return LONEJSON_STATUS_OK; // The synthetic array itself is internal.
    const auto &index = path->segments[0];
    if (index.len != 1 || index.data[0] != '0')
      return LONEJSON_STATUS_OVERFLOW;
    self.seen = true;
    const lonejson_value_path root{path->segments + 1, path->segment_count - 1};
    try {
      const auto callback = self.visitor.*Member;
      return callback ? callback(self.user, &root, args...)
                      : LONEJSON_STATUS_OK;
    } catch (...) {
      self.callback_error = std::current_exception();
      return LONEJSON_STATUS_IO_ERROR;
    }
  }
  static const lonejson_map &map();
  static lonejson_status complete(void *user, void *);
  void feed(const void *data, size_t size);

public:
  json_stream(const lonejson_path_value_visitor &visitor, void *user,
              size_t max_bytes);
  ~json_stream();
  json_stream(const json_stream &) = delete;
  json_stream &operator=(const json_stream &) = delete;
  void push(const char *data, size_t size);
  void finish();
};
} // namespace client
} // namespace ailo
#endif
