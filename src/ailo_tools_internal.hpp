#ifndef AILO_TOOLS_INTERNAL_HPP
#define AILO_TOOLS_INTERNAL_HPP
#include "ailo_conversation_internal.hpp"
#include "ailo_tool_json_internal.hpp"

namespace ailo {
namespace client {
struct function_tool {
  std::string name, description, parameters, argument_schema;
  bool strict;
};
struct tool_plan {
  std::vector<function_tool> definitions;
  std::vector<std::string> names;
  std::string definitions_json = "[]";
  ailo_tool_choice choice;
  size_t limit;
  tool_json_format format;
  std::string open, close;
};
tool_plan prepare_tools(const ailo_request &request);
void qualify_tools(tool_plan &plan, const char *source,
                   const llama_vocab *vocab);
std::string tool_grammar(const tool_plan &plan, const ailo_request &request);

enum class tool_output_kind { text, begin, name, arguments, end };
enum class tool_output_mode { interleaved, structured };
struct tool_output_event {
  tool_output_kind kind;
  size_t index;
  const char *data;
  size_t size;
};
class tool_output_stream {
  const tool_plan &plan;
  tool_output_mode mode;
  size_t quota, calls = 0, closing = 0;
  bool call_ended = false;
  uint64_t next = 0, pending_start = 0, emitted = 0;
  std::string pending;
  std::function<void(const tool_output_event &)> sink;
  text_stream text;
  std::unique_ptr<tool_json_stream> json;
  enum class stage { text, answer, json, close } current;
  size_t scan_text(std::string_view input, uint64_t origin);
  void complete_call();

public:
  tool_output_stream(const tool_plan &plan, tool_output_mode mode,
                     size_t byte_quota,
                     std::function<void(const tool_output_event &)> sink);
  void push(const char *data, size_t size, uint64_t origin = no_offset);
  uint64_t output_offset() const { return emitted; }
  uint64_t pending_offset() const;
  /** Length may leave an unfinished call; stop must be complete. */
  void finish(bool truncated);
  size_t count() const { return calls; }
  bool between_calls() const {
    return current == stage::text || current == stage::answer;
  }
};
} // namespace client
} // namespace ailo
#endif
