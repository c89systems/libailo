#ifndef AILO_SCHEMA_INTERNAL_HPP
#define AILO_SCHEMA_INTERNAL_HPP
#include "ailo_client_internal.hpp"
#include <lonejson.h>

namespace ailo {
namespace client {
inline constexpr size_t schema_byte_limit = 4 * 1024 * 1024;

std::string output_grammar(const ailo_request &request,
                           size_t grammar_bytes = schema_byte_limit);
std::string schema_document(const char *source, bool normalize,
                            size_t expansion_bytes = schema_byte_limit);
// API-specific strict defaults/closed-object validation, using the existing
// bounded private schema helper. strict=-1 is unspecified, 0/1 explicit.
std::string openai_tool_parameters(const char *source, int strict,
                                   bool responses, bool &effective_strict);

// Push-fed lonejson validation with a discard sink. No output is retained.
class json_validation {
  std::unique_ptr<lonejson, decltype(&lonejson_free)> runtime{nullptr,
                                                              lonejson_free};
  lonejson_writer writer{};
  lonejson_writer_value_stream stream{};

public:
  explicit json_validation(size_t limit);
  ~json_validation();
  void push(const char *data, size_t size);
  void finish();
};
} // namespace client
} // namespace ailo
#endif
