#ifndef AILO_OPENAI_REQUEST_INTERNAL_HPP
#define AILO_OPENAI_REQUEST_INTERNAL_HPP
#include "ailo_continuation_internal.hpp"
#include <map>
#include <optional>
#include <set>

namespace ailo {
namespace client {
inline constexpr size_t openai_item_limit = 4096;
inline constexpr size_t openai_replay_limit = 64 * 1024 * 1024;
using removed_conversation_items =
    std::map<std::string, std::set<std::string>, std::less<>>;
struct archive_tool_deletions {
  // Live archive rows omitted from replay. The IDs are released with their
  // rows.
  // Calls carry their fingerprint to suppress exact copies inside checkpoints.
  std::map<std::string, std::string, std::less<>> rows;
  // Calls suppressed inside individual replacement checkpoints.
  removed_conversation_items checkpoint_calls;
};
enum class openai_protocol {
  chat,
  responses,
  compact,
  conversation,
  conversation_update,
  conversation_items,
  conversation_query,
  chat_list,
  chat_update,
  chat_messages,
  response_input_items
};
struct openai_function {
  std::string type, name, description, parameters;
  bool strict = false;
  int requested_strict = -1;
};
// Owned, bounded INPUT only. Wire output and record admission are separate.
// Construct once, then keep alive and unchanged throughout generation.
struct openai_request {
  struct chat_message_range {
    size_t end;
    std::string name;
    bool null_content;
  };
  const openai_protocol protocol;
  ailo_request generation = ailo_request_default();
  bool streaming = false, include_usage = false, include_obfuscation = true;
  int store = -1; // -1: omitted/null; resolved by trusted retention policy
  bool automatic_compaction = false;
  bool compaction_trigger = false;
  std::string compaction_trigger_id;
  // Authenticated automatic payload or active replacement conversation state.
  bool record_automatic = false;
  bool record_replacement_item = false;
  bool record_deleted = false, record_rebuild = false,
       include_reasoning = false;
  uint64_t record_revision = 0, record_created = 0;
  std::string record_id, after;
  std::optional<std::string> record_archive_checkpoint;
  removed_conversation_items record_removed_items;
  archive_tool_deletions record_tool_deletions;
  size_t page_limit = 20;
  bool descending = true;
  bool capture_wire = false;
  const void *raw_json = nullptr;
  size_t raw_size = 0;
  std::vector<std::string> wire_items;
  std::vector<std::string> wire_status;
  std::vector<bool> wire_simple;
  std::vector<chat_message_range> chat_messages;
  size_t compact_threshold = 0;
  size_t max_builtin_tool_calls = 0;
  std::string model, previous_response_id, conversation_id, instructions;
  std::string user, safety_identifier, service_tier = "default";
  std::string record_identity;
  std::string schema, schema_name, schema_description, tool_name, cache_key,
      effort;
  bool schema_strict = false;
  std::map<std::string, std::string> metadata;
  transcript input;
  // Leading top-level Responses instructions affect this request only. Exclude
  // them when persisting input lineage for previous_response_id chaining.
  size_t instruction_items = 0;
  std::vector<ailo_item> items;
  std::vector<openai_function> functions;
  std::vector<ailo_function_tool> tools;
  std::vector<ailo_logit_bias> biases;
  std::vector<std::string> stops, allowed;
  std::vector<const char *> stop_views, allowed_views;
  openai_request(openai_protocol, const void *, size_t,
                 const std::string &served_model,
                 const char *selected_items = nullptr,
                 bool capture_wire = false);
  openai_request(const openai_request &) = delete;
  openai_request &operator=(const openai_request &) = delete;
};
} // namespace client
} // namespace ailo
#endif
