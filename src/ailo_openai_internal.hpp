#ifndef AILO_OPENAI_INTERNAL_HPP
#define AILO_OPENAI_INTERNAL_HPP
#include "ailo/compaction.h"
#include "ailo/openai.h"
#include "ailo_openai_retention_internal.hpp"
#include "ailo_wire_json_internal.hpp"
#include <functional>
#include <lonejson.h>

namespace ailo {
namespace client {
struct openai_state {
  openai_retention_policy policy;
  ailo_record_repository repository{};
  std::shared_ptr<void> local_repository;
  size_t memory_limit = 32 * 1024 * 1024, record_limit = 64 * 1024 * 1024;
  size_t wire_limit = wire_json::default_limit;
  ailo_compaction_policy compaction = ailo_compaction_default_policy();
  explicit openai_state(const ailo_openai_config *);
};
uint64_t api_now();
void api_identity(ailo_api_info &, const char *prefix);
void api_check(ailo_status, const ailo_error * = nullptr);
int api_http_status(ailo_status);
byte_sink api_sink(state &, ailo_output_sink, void *, ailo_api_info &);
void read_record(openai_state &, ailo_record_protocol, const char *,
                 ailo_record_section, byte_sink);
void erase_record(state &, ailo_record_protocol, const char *);
void query_conversation(openai_state &, const ailo_conversation_query &,
                        byte_sink, size_t limit);
size_t api_page_bytes(size_t record_limit, size_t rows);
void query_records(openai_state &, const ailo_record_query &, byte_sink,
                   size_t limit);
void read_record_handle(openai_state &, void *, ailo_record_section, byte_sink,
                        size_t limit);
void read_conversation_snapshot(openai_state &, const char *, byte_sink state,
                                byte_sink header, bool header_only);
void api_canonical_item(wire_json &, const ailo_item &,
                        const char *status = nullptr, bool replacement = false);
void api_prior_input(state &, openai_request &);
using archive_input_index = std::function<void(const std::vector<size_t> &)>;
// True when the authenticated window supersedes earlier conversation items.
// With automatic_only, leave standalone windows untouched until history is
// bound.
bool api_expand_compaction(state &, openai_request &,
                           bool automatic_only = false,
                           const removed_conversation_items * = nullptr,
                           size_t archived_end = 0,
                           const archive_input_index & = {},
                           const archive_tool_deletions * = nullptr);
bool api_compaction_replaces_history(state &, const ailo_item &);
bool api_compaction_referenced_ids(state &, const ailo_item &,
                                   const std::string &model_identity,
                                   const removed_conversation_items &,
                                   removed_conversation_items &);
void api_expand_reasoning(state &, openai_request &);
void api_prepare_reasoning(state &, const openai_request &, bool store,
                           bool forever = false);
void api_require_replay_storage(state &, bool forever = false);
std::string api_seal_reasoning(state &, const std::string &id,
                               const std::string &text);
struct sealed_summary;
transcript api_compacted_window(state &, const std::vector<ailo_item> &,
                                size_t instructions);
sealed_summary api_automatic_window(state &, const std::vector<ailo_item> &,
                                    size_t instructions,
                                    const std::vector<ailo_item> &output,
                                    const std::string &id);
class record_transaction {
  openai_state &owner;
  void *transaction = nullptr;
  size_t bytes = 0;

public:
  record_transaction(openai_state &, const ailo_record_metadata &);
  record_transaction(openai_state &, const ailo_conversation_change &);
  record_transaction(openai_state &, const ailo_record_edit &, void **reader);
  ~record_transaction();
  byte_sink section(ailo_record_section);
  size_t remaining_bytes() const { return owner.record_limit - bytes; }
  void commit(const state &);
};
struct conversation_snapshot {
  struct wire_item {
    std::string json;
    bool replayable;
  };
  std::string id;
  uint64_t created = 0, revision = 0;
  bool deleted = false, rebuild = false, replacement_checkpoint = false;
  bool imported_replacement = false;
  size_t archived_end = 0;
  // An absent hint needs discovery. An empty ID records an ordinary archive.
  std::optional<std::string> archive_checkpoint;
  removed_conversation_items removed_items;
  archive_tool_deletions tool_deletions;
  std::map<std::string, std::string> metadata;
  std::string state_json, record_identity;
  transcript incoming;
  std::vector<wire_item> wire_items;
  std::vector<const char *> input_ids;
};
std::unique_ptr<conversation_snapshot>
api_read_conversation_input(state &, const openai_request &);
void api_replay_conversation(state &, openai_request &, conversation_snapshot &,
                             bool posted_only = false);
void api_conversation_header(wire_json &, const conversation_snapshot &);
void api_write_conversation_replay_state(wire_json &,
                                         const conversation_snapshot &);
void api_conversation_items(wire_json &, const conversation_snapshot &,
                            const std::vector<ailo_item> &canonical);
void api_project_items(const openai_request &, const char *, byte_sink, size_t,
                       const std::function<void(byte_sink)> &);
inline bool api_input_replayable(const openai_request &request, size_t index) {
  const size_t raw = index - request.instruction_items;
  return request.items[index].kind != AILO_ITEM_FUNCTION_CALL ||
         raw >= request.wire_status.size() ||
         request.wire_status[raw] != "incomplete";
}
void api_response_input_page(state &, openai_request &, record_transaction &,
                             const conversation_snapshot *, bool posted_only,
                             const std::vector<size_t> &omitted);
void api_input_wire(wire_json &, const openai_request &, const ailo_item &,
                    const std::string &, bool has_status);
} // namespace client
} // namespace ailo
#endif
