#include "ailo_cache_internal.hpp"
#include "ailo_compaction_internal.hpp"
#include "ailo_conversation_internal.hpp"
#include "ailo_json_stream_internal.hpp"
#include "ailo_media_internal.hpp"
#include "ailo_openai_internal.hpp"
#include <algorithm>
#include <cstring>
#include <exception>
#include <limits>
#include <set>
#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))
namespace ailo {
namespace client {
namespace {
void required(openai_state &owner, const char *id) {
  if (!owner.policy.conversation_writable || owner.policy.namespace_id.empty())
    throw failure(AILO_UNSUPPORTED, "A conversation repository is required");
  if (!id || !*id || strnlen(id, 257) > 256)
    throw failure(AILO_INVALID_ARGUMENT, "A conversation/item ID is required");
  require_utf8(id, std::strlen(id));
}
byte_sink collect(std::string &out, size_t limit) {
  return [&out, limit](const void *p, size_t n) {
    if (n > limit - out.size())
      throw failure(AILO_OUT_OF_RANGE,
                    "Conversation context exceeds its input budget");
    out.append(static_cast<const char *>(p), n);
  };
}
void add(transcript &out, const ailo_item &item) {
  if (out.items.size() == openai_item_limit)
    throw failure(AILO_OUT_OF_RANGE, "Conversation context exceeds 4096 items");
  out.items.push_back(std::make_shared<owned_item>(
      item, out.bytes, openai_replay_limit, out.parts));
}
void validate_replayable_item(const ailo_item &item) {
  const std::string_view arguments = item.arguments ? item.arguments : "";
  size_t remaining = conversation_text_limit;
  const auto charge = [&](size_t bytes) {
    if (bytes > remaining)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Conversation item text and arguments exceed 4 MiB");
    remaining -= bytes;
  };
  if (item.kind == AILO_ITEM_FUNCTION_CALL) {
    charge(arguments.size());
    validate_arguments(arguments);
  }
  for (size_t i = 0; i < item.content_count; ++i) {
    const auto &part = item.content[i];
    if (part.kind == AILO_CONTENT_TEXT && part.size) {
      charge(part.size);
      validate_conversation_text(
          {static_cast<const char *>(part.data), part.size});
    }
  }
}
void incoming(const openai_request &request, conversation_snapshot &snapshot,
              const std::vector<ailo_item> *resolved = nullptr) {
  std::set<std::string> ids;
  size_t native = request.instruction_items;
  for (size_t i = request.instruction_items; i < request.items.size(); ++i) {
    const bool replayable = api_input_replayable(request, i);
    auto item =
        resolved && replayable ? resolved->at(native++) : request.items[i];
    if (replayable)
      validate_replayable_item(item);
    ailo_api_info identity{};
    const bool missing = !item.id;
    if (missing) {
      api_identity(identity, item.kind == AILO_ITEM_FUNCTION_CALL     ? "fc_"
                             : item.kind == AILO_ITEM_FUNCTION_RESULT ? "fco_"
                             : item.kind == AILO_ITEM_REASONING       ? "rs_"
                                                                      : "msg_");
      item.id = identity.id;
    }
    if (!ids.insert(item.id).second)
      throw failure(AILO_INVALID_ARGUMENT, "Duplicate conversation input ID");
    if (replayable && item.kind == AILO_ITEM_COMPACTION)
      snapshot.archive_checkpoint = item.id;
    add(snapshot.incoming, item);
    const size_t row = i - request.instruction_items;
    const bool captured = row < request.wire_items.size();
    const auto *status = captured && !request.wire_status[row].empty()
                             ? request.wire_status[row].c_str()
                             : nullptr;
    std::string wire;
    if (captured && !request.wire_simple[row]) {
      wire_json out([&](const void *p, size_t n) {
        if (n > 8 * 1024 * 1024 - wire.size())
          throw failure(AILO_OUT_OF_RANGE,
                        "Conversation input item exceeds its wire budget");
        wire.append(static_cast<const char *>(p), n);
      });
      api_input_wire(out, request, snapshot.incoming.items.back()->view(),
                     request.wire_items[row], status != nullptr);
      out.finish();
    } else {
      wire_json out([&](const void *p, size_t n) {
        wire.append(static_cast<const char *>(p), n);
      });
      api_canonical_item(out, snapshot.incoming.items.back()->view(),
                         status ? status : "completed");
      out.finish();
    }
    snapshot.wire_items.push_back({std::move(wire), replayable});
  }
  for (const auto &item : snapshot.incoming.items)
    snapshot.input_ids.push_back(item->id.c_str());
}
void bind(openai_request &request, transcript &&input) {
  request.input = std::move(input);
  request.items = request.input.views();
  request.generation.items = request.items.data();
  request.generation.item_count = request.items.size();
}
bool compacted(const std::vector<ailo_item> &items) {
  return std::any_of(items.begin(), items.end(), [](const ailo_item &i) {
    return i.kind == AILO_ITEM_COMPACTION;
  });
}
void state_header(wire_json &out, const conversation_snapshot &snapshot) {
  out.key("ailo_revision");
  out.number(snapshot.revision + 1);
  out.key("ailo_deleted");
  out.boolean(snapshot.deleted);
  out.key("ailo_rebuild");
  out.boolean(snapshot.rebuild);
}
ailo_conversation_change change(openai_state &owner,
                                const conversation_snapshot &s,
                                ailo_conversation_action action,
                                const char *item = nullptr) {
  return {owner.policy.namespace_id.c_str(),
          s.id.c_str(),
          action,
          detail::from_unsigned(s.revision),
          owner.record_limit,
          nullptr,
          item,
          s.input_ids.data(),
          s.input_ids.size()};
}
void write_state(state &self, record_transaction &tx, openai_state &owner,
                 const conversation_snapshot &s,
                 const std::vector<ailo_item> &items, bool replaced_window) {
  wire_json out(tx.section(AILO_RECORD_CONVERSATION_STATE),
                std::min(owner.record_limit, openai_replay_limit));
  out.object();
  state_header(out, s);
  transcript portable;
  const bool has_compaction = compacted(items);
  if (has_compaction)
    portable = api_compacted_window(self, items, 0);
  const auto &identity = has_compaction || replaced_window
                             ? self.conversation_identity
                             : s.record_identity;
  if (!identity.empty()) {
    out.key("ailo_model_identity");
    out.string(identity);
  }
  if (replaced_window) {
    out.key("ailo_automatic");
    out.boolean(true);
  }
  out.key("input");
  out.array();
  for (const auto &i : has_compaction ? portable.views() : items)
    api_canonical_item(out, i);
  out.end_array();
  api_write_conversation_replay_state(out, s);
  out.key("output");
  out.array();
  out.end_array();
  out.end_object();
  out.finish();
}
void write_saved_state(record_transaction &tx, openai_state &owner,
                       const conversation_snapshot &s,
                       const openai_request &input,
                       const openai_request &output,
                       const std::vector<ailo_item> &appended) {
  wire_json saved(tx.section(AILO_RECORD_CONVERSATION_STATE),
                  std::min(owner.record_limit, openai_replay_limit));
  saved.object();
  state_header(saved, s);
  if (!input.record_identity.empty()) {
    saved.key("ailo_model_identity");
    saved.string(input.record_identity);
  }
  if (input.record_automatic) {
    saved.key("ailo_automatic");
    saved.boolean(true);
  }
  saved.key("input");
  saved.array();
  for (const auto &i : input.items)
    api_canonical_item(saved, i);
  saved.end_array();
  api_write_conversation_replay_state(saved, s);
  saved.key("output");
  saved.array();
  for (const auto &i : output.items)
    api_canonical_item(saved, i);
  for (const auto &i : appended)
    api_canonical_item(saved, i);
  saved.end_array();
  saved.end_object();
  saved.finish();
}
enum class conversation_read { active, allow_deleted, header };
std::unique_ptr<conversation_snapshot>
load_conversation(openai_state &owner, const char *id,
                  conversation_read mode = conversation_read::active) {
  required(owner, id);
  const bool header_only = mode == conversation_read::header;
  auto s = std::make_unique<conversation_snapshot>();
  s->id = id;
  std::string header;
  read_conversation_snapshot(owner, id,
                             collect(s->state_json, openai_replay_limit),
                             collect(header, 65536), header_only);
  openai_request state(openai_protocol::responses, s->state_json.data(),
                       s->state_json.size(), "", "__header__");
  s->revision = state.record_revision;
  s->deleted = state.record_deleted;
  s->rebuild = state.record_rebuild;
  s->record_identity = std::move(state.record_identity);
  s->archive_checkpoint = std::move(state.record_archive_checkpoint);
  s->removed_items = std::move(state.record_removed_items);
  s->tool_deletions = std::move(state.record_tool_deletions);
  if (!s->revision || s->revision == std::numeric_limits<uint64_t>::max())
    throw failure(AILO_OUT_OF_RANGE,
                  "Invalid or exhausted conversation revision");
  if (s->deleted && mode != conversation_read::allow_deleted)
    throw failure(AILO_NOT_FOUND, "Conversation was deleted");
  openai_request parsed(openai_protocol::responses, header.data(),
                        header.size(), "", "__header__");
  if (parsed.record_id != id)
    throw failure(AILO_IO_FAILED,
                  "Conversation repository returned a different ID");
  s->created = parsed.record_created;
  s->metadata = std::move(parsed.metadata);
  return s;
}
std::string read_replay_page(openai_state &owner,
                             const conversation_snapshot &snapshot,
                             size_t available, const char *after = nullptr,
                             const char *item_id = nullptr) {
  std::string bytes = "{\"input\":";
  const ailo_conversation_query query{owner.policy.namespace_id.c_str(),
                                      snapshot.id.c_str(),
                                      item_id,
                                      after,
                                      std::max(size_t(1), available),
                                      0,
                                      1};
  query_conversation(
      owner, query,
      [&](const void *p, size_t n) {
        if (n > openai_replay_limit - bytes.size() - 1)
          throw failure(AILO_OUT_OF_RANGE,
                        "Conversation history exceeds its context "
                        "reconstruction budget");
        bytes.append(static_cast<const char *>(p), n);
      },
      openai_replay_limit);
  bytes += '}';
  return bytes;
}
transcript read_replay_archive(state &, const conversation_snapshot &, size_t);

std::shared_ptr<const owned_item>
canonical_deleted_item(state &self, const conversation_snapshot &s,
                       const char *id, bool *replacement = nullptr) {
  std::string bytes;
  try {
    bytes = read_replay_page(*self.openai, s, 1, nullptr, id);
  } catch (const failure &problem) {
    if (problem.status != AILO_NOT_FOUND)
      throw;
    return {}; // Non-replayable items have no canonical record.
  }
  openai_request item(openai_protocol::responses, bytes.data(), bytes.size(),
                      self.id, "input");
  if (item.items.empty())
    return {};
  if (item.items.size() != 1 || !item.items.front().id ||
      std::strcmp(item.items.front().id, id))
    throw failure(AILO_IO_FAILED, "Invalid archived conversation item");
  if (replacement)
    *replacement = item.record_replacement_item;
  return item.input.items.front();
}
} // namespace
void api_write_conversation_replay_state(wire_json &out,
                                         const conversation_snapshot &s) {
  if (s.archive_checkpoint) {
    out.key("ailo_archive_checkpoint");
    out.string(*s.archive_checkpoint);
  }
  if (!s.tool_deletions.rows.empty()) {
    out.key("ailo_suppressed_tool_rows");
    out.object();
    for (const auto &row : s.tool_deletions.rows) {
      out.key(row.first);
      out.string(row.second);
    }
    out.end_object();
  }
  if (!s.tool_deletions.checkpoint_calls.empty()) {
    out.key("ailo_suppressed_checkpoint_calls");
    out.object();
    for (const auto &window : s.tool_deletions.checkpoint_calls) {
      out.key(window.first);
      out.array();
      for (const auto &call : window.second)
        out.string(call);
      out.end_array();
    }
    out.end_object();
  }
  if (s.removed_items.empty())
    return;
  out.key("ailo_removed_items");
  out.object();
  for (const auto &item : s.removed_items) {
    out.key(item.first);
    if (item.second.size() == 1) {
      out.string(*item.second.begin());
    } else {
      out.array();
      for (const auto &fingerprint : item.second)
        out.string(fingerprint);
      out.end_array();
    }
  }
  out.end_object();
}

void api_conversation_header(wire_json &out, const conversation_snapshot &s) {
  out.object();
  out.key("id");
  out.string(s.id);
  out.key("object");
  out.string("conversation");
  out.key("created_at");
  out.number(s.created);
  out.key("metadata");
  out.object();
  for (const auto &p : s.metadata) {
    out.key(p.first);
    out.string(p.second);
  }
  out.end_object();
  out.end_object();
}
void api_conversation_items(wire_json &out, const conversation_snapshot &s,
                            const std::vector<ailo_item> &canonical) {
  // Item rows contain both the original wire object and the durable native
  // view. The latter never depends on an expiring public reasoning token.
  for (size_t n = 0; n < s.incoming.items.size(); ++n) {
    auto item = s.incoming.items[n]->view();
    for (const auto &candidate : canonical)
      if (candidate.id && !std::strcmp(candidate.id, item.id)) {
        item = candidate;
        break;
      }
    out.object();
    out.key("id");
    out.string(item.id);
    out.key("wire");
    out.value(s.wire_items[n].json);
    out.key("canonical");
    if (s.wire_items[n].replayable)
      api_canonical_item(out, item, nullptr, s.imported_replacement);
    else
      out.null();
    out.end_object();
  }
}
std::unique_ptr<conversation_snapshot>
api_read_conversation_input(state &self, const openai_request &request) {
  if (request.conversation_id.empty())
    return nullptr;
  auto s = load_conversation(*self.openai, request.conversation_id.c_str());
  openai_request posted(openai_protocol::responses, request.raw_json,
                        request.raw_size, self.id, nullptr, true);
  // Match executable items to the resolved input. The original decode still
  // carries wire-only rows such as interrupted function calls.
  incoming(posted, *s, &request.items);
  return s;
}

void api_replay_conversation(state &self, openai_request &request,
                             conversation_snapshot &snapshot,
                             bool posted_only) {
  transcript merged;
  for (size_t i = 0; i < request.instruction_items; ++i)
    add(merged, request.items[i]);
  if (!posted_only) {
    openai_request prior(openai_protocol::responses, snapshot.state_json.data(),
                         snapshot.state_json.size(), self.id, "input");
    if (prior.record_automatic || compacted(prior.items)) {
      self.ensure_loaded();
      identify_cache(self, true);
      snapshot.rebuild |= prior.record_identity != self.conversation_identity;
    }
    snapshot.replacement_checkpoint =
        !snapshot.rebuild && prior.record_automatic;
    if (snapshot.rebuild) {
      if (request.items.size() > openai_item_limit)
        throw failure(AILO_OUT_OF_RANGE,
                      "Conversation context exceeds 4096 items");
      const size_t available = openai_item_limit - request.items.size();
      const auto rebuilt = read_replay_archive(self, snapshot, available);
      for (const auto &item : rebuilt.views())
        add(merged, item);
      snapshot.archived_end = merged.items.size();
    } else {
      openai_request output(openai_protocol::responses,
                            snapshot.state_json.data(),
                            snapshot.state_json.size(), self.id, "output");
      for (const auto &i : prior.items)
        add(merged, i);
      for (const auto &i : output.items)
        add(merged, i);
    }
  }
  for (size_t i = 0; i < snapshot.incoming.items.size(); ++i)
    if (snapshot.wire_items[i].replayable)
      add(merged, snapshot.incoming.items[i]->view());
  bind(request, std::move(merged));
}

// Streaming item query projection lives separately from bounded context loads.
void api_conversation_query_output(state &, const char *, const char *,
                                   const void *, size_t, ailo_output_sink,
                                   void *, ailo_api_info &);
namespace {
struct history_item {
  std::string id, type, role, call_id, name;
  bool replacement = false;

  void validate(tool_history &history) const {
    if (type == "message" || type == "compaction")
      history.message(role == "assistant" || type == "compaction");
    else if (type == "reasoning")
      history.reasoning();
    else if (type == "function_call")
      history.call(call_id, name);
    else if (type == "function_call_output")
      history.result(call_id, name);
  }
};

struct history_projection {
  bool checkpoint;
  const std::function<void(const history_item &)> &receive;
  history_item item;

  bool item_path(const lonejson_value_path *path, size_t suffix) const {
    if (path->segment_count != (checkpoint ? 2 : 1) + suffix)
      return false;
    if (!checkpoint)
      return true;
    const auto &segment = path->segments[0];
    const std::string_view field(segment.data, segment.len);
    return field == "input" || field == "output";
  }

  void read(size_t limit, const std::function<void(byte_sink)> &source) {
    auto visit = lonejson_default_path_value_visitor();
    visit.object_begin = [](void *user, const lonejson_value_path *path,
                            lonejson_error *) {
      auto &self = *static_cast<history_projection *>(user);
      if (self.item_path(path, 0))
        self.item = {};
      return LONEJSON_STATUS_OK;
    };
    visit.string_chunk = [](void *user, const lonejson_value_path *path,
                            const char *p, size_t n, lonejson_error *) {
      auto &self = *static_cast<history_projection *>(user);
      if (!self.item_path(path, 1))
        return LONEJSON_STATUS_OK;
      const auto &segment = path->segments[path->segment_count - 1];
      const std::string_view field(segment.data, segment.len);
      auto &item = self.item;
      std::string *out = field == "id"        ? &item.id
                         : field == "type"    ? &item.type
                         : field == "role"    ? &item.role
                         : field == "call_id" ? &item.call_id
                         : field == "name"    ? &item.name
                                              : nullptr;
      if (out) {
        if (n > 256 - out->size())
          throw failure(AILO_IO_FAILED, "Invalid stored tool history fields");
        out->append(p, n);
      }
      return LONEJSON_STATUS_OK;
    };
    visit.boolean_value = [](void *user, const lonejson_value_path *path,
                             int value, lonejson_error *) {
      auto &self = *static_cast<history_projection *>(user);
      if (self.item_path(path, 1)) {
        const auto &segment = path->segments[path->segment_count - 1];
        if (std::string_view(segment.data, segment.len) == "ailo_replacement")
          self.item.replacement = value != 0;
      }
      return LONEJSON_STATUS_OK;
    };
    visit.object_end = [](void *user, const lonejson_value_path *path,
                          lonejson_error *) {
      auto &self = *static_cast<history_projection *>(user);
      if (self.item_path(path, 0))
        self.receive(self.item);
      return LONEJSON_STATUS_OK;
    };
    json_stream stream(visit, this, limit);
    source([&](const void *bytes, size_t size) {
      stream.push(static_cast<const char *>(bytes), size);
    });
    stream.finish();
  }
};

void query_history(openai_state &owner, const conversation_snapshot &snapshot,
                   const char *after, size_t limit, bool descending,
                   const std::function<void(const history_item &)> &receive) {
  const ailo_conversation_query query{owner.policy.namespace_id.c_str(),
                                      snapshot.id.c_str(),
                                      nullptr,
                                      after,
                                      limit,
                                      descending,
                                      1};
  const auto max_bytes = api_page_bytes(owner.record_limit, limit + 1);
  history_projection projection{false, receive, {}};
  projection.read(max_bytes, [&](byte_sink sink) {
    query_conversation(owner, query, std::move(sink), max_bytes);
  });
}

enum class archive_search { skip, found, stop };

template <class Select>
std::string find_archive_item(openai_state &owner,
                              const conversation_snapshot &s, size_t limit,
                              const char *after, Select select,
                              bool descending = true) {
  std::string cursor = after ? after : "", match;
  size_t inspected = 0;
  struct search_complete {};
  while (inspected < limit) {
    std::string last;
    const size_t page = std::min(size_t(64), limit - inspected);
    try {
      query_history(owner, s, cursor.empty() ? nullptr : cursor.c_str(), page,
                    descending, [&](const auto &item) {
                      if (inspected++ < limit) {
                        const auto decision = select(item);
                        if (decision != archive_search::skip) {
                          if (decision == archive_search::found)
                            match = item.id;
                          throw search_complete{};
                        }
                      }
                      last = item.id;
                    });
    } catch (const search_complete &) {
      break;
    }
    if (last.empty())
      break;
    if (last == cursor)
      throw failure(AILO_IO_FAILED, "Conversation cursor did not advance");
    cursor = std::move(last);
  }
  return match;
}

std::string find_archive_checkpoint(openai_state &owner,
                                    const conversation_snapshot &s,
                                    size_t limit, const char *except = nullptr,
                                    const char *before = nullptr) {
  return find_archive_item(owner, s, limit, before, [&](const auto &item) {
    return item.type == "compaction" && (!except || item.id != except)
               ? archive_search::found
               : archive_search::skip;
  });
}

std::shared_ptr<const owned_item>
read_archived_checkpoint(state &self, const conversation_snapshot &s,
                         const std::string &id) {
  const auto bytes = read_replay_page(*self.openai, s, 1, nullptr, id.c_str());
  openai_request token(openai_protocol::responses, bytes.data(), bytes.size(),
                       self.id, "input");
  if (token.items.size() != 1 ||
      token.items.front().kind != AILO_ITEM_COMPACTION ||
      !token.items.front().id || id != token.items.front().id)
    throw failure(AILO_IO_FAILED, "Invalid archived compaction item");
  return token.input.items.front();
}

void suppress_result_call(state &self, conversation_snapshot &s,
                          const ailo_item &result) {
  // A result belongs to a preceding call or to the automatic checkpoint
  // that supplied it. A newer window can reuse both item and call IDs.
  bool replacement = false;
  auto match = find_archive_item(
      *self.openai, s, SIZE_MAX, result.id, [&](const auto &item) {
        if (item.type == "compaction") {
          replacement = item.replacement;
          return replacement ? archive_search::found : archive_search::skip;
        }
        if ((item.type == "message" && item.role != "assistant") ||
            item.type == "reasoning")
          return archive_search::stop;
        if (item.call_id != result.call_id ||
            s.tool_deletions.rows.count(item.id))
          return archive_search::skip;
        return item.type == "function_call" ? archive_search::found
                                            : archive_search::stop;
      });
  if (replacement) {
    s.tool_deletions.checkpoint_calls[match].insert(result.call_id);
  } else if (!match.empty()) {
    const auto call = canonical_deleted_item(self, s, match.c_str());
    if (!call)
      throw failure(AILO_NOT_FOUND, "Archived function call disappeared");
    s.tool_deletions.rows.emplace(std::move(match),
                                  conversation_item_fingerprint(call->view()));
  }
}

void suppress_checkpoint_results(openai_state &owner, conversation_snapshot &s,
                                 const char *checkpoint) {
  s.tool_deletions.checkpoint_calls.erase(checkpoint);
  // A surviving result remains readable, but it cannot attach to a call
  // from before the removed replacement window.
  std::set<std::string> calls;
  find_archive_item(
      owner, s, SIZE_MAX, checkpoint,
      [&](const auto &item) {
        if (item.type == "compaction")
          return archive_search::stop;
        if (item.type == "function_call")
          calls.insert(item.call_id);
        if (item.type == "function_call_output" && !calls.erase(item.call_id))
          s.tool_deletions.rows.try_emplace(item.id);
        return archive_search::skip;
      },
      false);
}

bool prune_unreferenced_deletions(state &self, conversation_snapshot &s,
                                  std::string checkpoint,
                                  const char *deleted_id) {
  const auto &identity = s.record_identity.empty() ? self.conversation_identity
                                                   : s.record_identity;
  if (identity.empty() || checkpoint.empty())
    return false;
  auto &owner = *self.openai;
  removed_conversation_items referenced;
  do {
    const auto token = read_archived_checkpoint(self, s, checkpoint);
    if (!api_compaction_referenced_ids(self, token->view(), identity,
                                       s.removed_items, referenced) ||
        referenced == s.removed_items)
      return false;
    checkpoint = find_archive_checkpoint(owner, s, SIZE_MAX, deleted_id,
                                         checkpoint.c_str());
  } while (!checkpoint.empty());
  s.removed_items = std::move(referenced);
  return true;
}

transcript read_replay_archive(state &self, const conversation_snapshot &s,
                               size_t available) {
  auto &owner = *self.openai;
  // Only a checkpoint within the replayable suffix can replace older rows.
  const auto checkpoint = find_archive_checkpoint(owner, s, available);
  transcript rebuilt;
  const char *after = nullptr;
  if (!checkpoint.empty()) {
    const auto token = read_archived_checkpoint(self, s, checkpoint);
    if (api_compaction_replaces_history(self, token->view())) {
      add(rebuilt, token->view());
      after = checkpoint.c_str();
      --available;
    }
  }
  const auto bytes = read_replay_page(owner, s, available, after);
  openai_request rows(openai_protocol::responses, bytes.data(), bytes.size(),
                      self.id, "input");
  if (rows.items.size() > available)
    throw failure(AILO_OUT_OF_RANGE, "Conversation context exceeds 4096 items");
  for (const auto &item : rows.items)
    add(rebuilt, item);
  return rebuilt;
}

void validate_tool_items(tool_history &history,
                         const std::vector<ailo_item> &items) {
  for (const auto &item : items) {
    if (item.kind == AILO_ITEM_MESSAGE || item.kind == AILO_ITEM_COMPACTION)
      history.message(item.role == AILO_ROLE_ASSISTANT ||
                      item.kind == AILO_ITEM_COMPACTION);
    else if (item.kind == AILO_ITEM_REASONING)
      history.reasoning();
    else if (item.kind == AILO_ITEM_FUNCTION_CALL)
      history.call(item.call_id, item.name);
    else if (item.kind == AILO_ITEM_FUNCTION_RESULT)
      history.result(item.call_id, item.name ? item.name : "");
  }
}

void validate_history(state &self, const conversation_snapshot &snapshot,
                      const std::vector<ailo_item> &items, bool appending,
                      bool explicit_ids) {
  auto &owner = *self.openai;
  tool_history history;
  std::set<std::string_view> ids;
  const auto duplicate_id = [] {
    throw failure(AILO_INVALID_ARGUMENT,
                  "Conversation item IDs must be unique");
  };
  for (const auto &item : items)
    if (item.id && *item.id && !ids.insert(item.id).second)
      duplicate_id();
  const std::function<void(const history_item &)> validate =
      [&](const auto &item) { item.validate(history); };
  if (appending && !items.empty()) {
    if (!snapshot.rebuild) {
      const std::function<void(const history_item &)> validate_state =
          [&](const auto &item) {
            if (ids.count(item.id))
              duplicate_id();
            validate(item);
          };
      history_projection projection{true, validate_state, {}};
      projection.read(snapshot.state_json.size(), [&](byte_sink sink) {
        sink(snapshot.state_json.data(), snapshot.state_json.size());
      });
    } else {
      const bool adds_call =
          std::any_of(items.begin(), items.end(), [](const ailo_item &item) {
            return item.kind == AILO_ITEM_FUNCTION_CALL;
          });
      bool scan = true;
      if (!adds_call && !explicit_ids) {
        // A non-assistant message cannot follow an unresolved call. Most
        // ordinary appends can check the latest row and skip older history.
        bool first = true;
        query_history(owner, snapshot, nullptr, 1, true, [&](const auto &item) {
          if (first)
            scan = item.type != "message" || item.role == "assistant";
          first = false;
        });
        scan = scan && !first;
      }
      if (scan) {
        constexpr size_t page = 64;
        std::string after;
        bool archived_checkpoint = false;
        std::exception_ptr invalid_history;
        for (;;) {
          std::string last;
          query_history(
              owner, snapshot, after.empty() ? nullptr : after.c_str(), page,
              false, [&](const auto &item) {
                archived_checkpoint |= item.type == "compaction";
                if (!archived_checkpoint && !invalid_history) {
                  try {
                    // A result admitted by the repository can lose
                    // its call through an explicit archive deletion.
                    if (!snapshot.tool_deletions.rows.count(item.id) &&
                        (item.type != "function_call_output" ||
                         history.has_call(item.call_id)))
                      validate(item);
                  } catch (const failure &problem) {
                    if (problem.status != AILO_INVALID_ARGUMENT)
                      throw;
                    // A later checkpoint may supersede these rows.
                    invalid_history = std::current_exception();
                  }
                }
                last = item.id;
              });
          if (archived_checkpoint || last.empty())
            break;
          if (last == after)
            throw failure(AILO_IO_FAILED,
                          "Conversation cursor did not advance");
          after = std::move(last);
        }
        if (archived_checkpoint) {
          // An opaque imported window can contain calls unseen by the row
          // projection. Reuse bounded inference replay for this archive.
          auto archive = read_replay_archive(self, snapshot, openai_item_limit);
          const std::string empty = R"({"input":[]})";
          openai_request replay(openai_protocol::responses, empty.data(),
                                empty.size(), self.id, "input");
          bind(replay, std::move(archive));
          api_expand_compaction(self, replay, false, &snapshot.removed_items,
                                replay.items.size(), {},
                                &snapshot.tool_deletions);
          history = {};
          for (const auto &item : replay.items)
            if (item.id && ids.count(item.id))
              duplicate_id();
          validate_tool_items(history, replay.items);
        } else if (invalid_history)
          std::rethrow_exception(invalid_history);
      }
    }
  }
  validate_tool_items(history, items);
}

void manage(state &self, ailo_conversation_action action, const char *id,
            const char *item_id, const void *json, size_t size,
            ailo_output_sink sink, void *user, ailo_api_info &info) {
  auto &owner = *self.openai;
  if ((action == AILO_CONVERSATION_UPDATE ||
       action == AILO_CONVERSATION_APPEND) &&
      (!json || !size))
    throw failure(AILO_INVALID_ARGUMENT,
                  "Conversation mutation requires request JSON");
  std::unique_ptr<conversation_snapshot> s;
  if (action == AILO_CONVERSATION_CREATE) {
    required(owner, "new");
    s = std::make_unique<conversation_snapshot>();
    s->archive_checkpoint.emplace();
    api_identity(info, "conv_");
    s->id = info.id;
    s->created = api_now();
  } else
    s = load_conversation(owner, id,
                          action == AILO_CONVERSATION_DELETE_ITEM
                              ? conversation_read::allow_deleted
                              : conversation_read::active);
  if (action == AILO_CONVERSATION_DELETE_ITEM)
    required(owner, item_id);
  const bool appending = action == AILO_CONVERSATION_APPEND;
  const bool additions = action == AILO_CONVERSATION_CREATE || appending;
  bool imported_checkpoint = false;
  bool replaced_window = false;
  openai_request request(additions ? (action == AILO_CONVERSATION_CREATE
                                          ? openai_protocol::conversation
                                          : openai_protocol::conversation_items)
                                   : openai_protocol::conversation_update,
                         json ? json : "{\"metadata\":null}", json ? size : 17,
                         self.id, nullptr, additions);
  if (additions)
    resolve_media(self, request);
  if (action == AILO_CONVERSATION_UPDATE || action == AILO_CONVERSATION_CREATE)
    s->metadata = request.metadata;
  if (additions) {
    const bool explicit_ids =
        std::any_of(request.items.begin(), request.items.end(),
                    [](const auto &item) { return item.id && *item.id; });
    incoming(request, *s);
    transcript assigned;
    for (size_t i = 0; i < s->incoming.items.size(); ++i) {
      if (!s->wire_items[i].replayable)
        continue;
      add(assigned, s->incoming.items[i]->view());
    }
    bind(request, std::move(assigned));
    validate_retained_media(self, request.items);
    imported_checkpoint = compacted(request.items);
    if (imported_checkpoint)
      api_require_replay_storage(self, true);
    replaced_window = api_expand_compaction(
        self, request, false, &s->removed_items, 0, {}, &s->tool_deletions);
    s->imported_replacement = replaced_window;
    if (appending && imported_checkpoint && !replaced_window) {
      // This complete standalone window was authenticated at its supplied
      // offsets. Any archived canonical prefix would shift its bound positions.
      query_history(owner, *s, nullptr, 1, false, [](const auto &) {
        throw failure(AILO_INVALID_ARGUMENT,
                      "Standalone compaction cannot follow archived input");
      });
    }
    api_expand_reasoning(self, request);
    // Validate the restored calls. An automatic window supersedes the saved
    // prefix.
    validate_history(self, *s, request.items, appending && !replaced_window,
                     explicit_ids);
  }
  if (action == AILO_CONVERSATION_DELETE) {
    s->deleted = true;
    s->metadata.clear();
    s->record_identity.clear();
    s->archive_checkpoint.reset();
    s->removed_items.clear();
    s->tool_deletions = {};
  }
  std::string surviving_checkpoint;
  bool preserve_checkpoint_on_delete = false;
  if (action == AILO_CONVERSATION_DELETE_ITEM && !s->deleted) {
    bool replacement = false;
    if (const auto stored =
            canonical_deleted_item(self, *s, item_id, &replacement)) {
      // Only a surviving opaque window can restore a removed source row.
      if (!s->archive_checkpoint || *s->archive_checkpoint == item_id) {
        s->archive_checkpoint =
            find_archive_checkpoint(owner, *s, SIZE_MAX, item_id);
      }
      surviving_checkpoint = *s->archive_checkpoint;
      if (surviving_checkpoint.empty())
        s->removed_items.clear();
      const auto item = stored->view();
      const bool suppressed = s->tool_deletions.rows.erase(item_id) != 0;
      if (item.kind == AILO_ITEM_FUNCTION_RESULT && item.call_id && !suppressed)
        suppress_result_call(self, *s, item);
      if (replacement)
        suppress_checkpoint_results(owner, *s, item_id);
      if (!surviving_checkpoint.empty())
        s->removed_items[item_id].insert(
            item.kind == AILO_ITEM_COMPACTION || item.encrypted_content
                ? std::string()
                : conversation_item_fingerprint(item));
    } else
      // A wire-only row never contributed to the saved inference context.
      preserve_checkpoint_on_delete = !s->rebuild;
  }
  std::unique_ptr<openai_request> saved_input;
  std::unique_ptr<openai_request> saved_output;
  if (action == AILO_CONVERSATION_UPDATE || preserve_checkpoint_on_delete ||
      (appending && !imported_checkpoint &&
       (request.items.empty() || !s->rebuild))) {
    saved_input = std::make_unique<openai_request>(
        openai_protocol::responses, s->state_json.data(), s->state_json.size(),
        self.id, "input");
    // Keep an authenticated compacted prefix and append ordinary items after
    // its bound window. Uncompacted archives can still grow independently of
    // the inference checkpoint's byte budget.
    if (appending && !request.items.empty() && !saved_input->record_automatic &&
        !compacted(saved_input->items))
      saved_input.reset();
  }
  if (saved_input) {
    saved_output = std::make_unique<openai_request>(
        openai_protocol::responses, s->state_json.data(), s->state_json.size(),
        self.id, "output");
    // Archive mutations can outgrow the compacted inference checkpoint.
    // Invalidate it before writing a prefix that replay cannot load.
    const auto &extra = request.input;
    const auto &input = saved_input->input;
    const auto &output = saved_output->input;
    if (input.items.size() + output.items.size() + extra.items.size() >
            openai_item_limit ||
        input.parts + output.parts + extra.parts > openai_item_limit ||
        input.bytes + output.bytes + extra.bytes > openai_replay_limit) {
      saved_input.reset();
      s->rebuild = true;
    }
  }
  if (appending && imported_checkpoint)
    s->rebuild = false;
  else if ((appending && !saved_input) ||
           (action == AILO_CONVERSATION_DELETE_ITEM &&
            !preserve_checkpoint_on_delete))
    s->rebuild = true;
  const std::vector<ailo_item> empty;
  const auto reserve = [&] {
    return std::make_unique<record_transaction>(
        owner, change(owner, *s, action, item_id));
  };
  const auto stage = [&](record_transaction &tx, bool keep_checkpoint) {
    {
      wire_json object(tx.section(AILO_RECORD_OUTPUT), owner.record_limit);
      api_conversation_header(object, *s);
      object.finish();
    }
    if (keep_checkpoint && saved_input)
      write_saved_state(tx, owner, *s, *saved_input, *saved_output,
                        appending ? request.items : empty);
    else
      write_state(self, tx, owner, *s, keep_checkpoint ? request.items : empty,
                  replaced_window);
    if (additions) {
      wire_json rows(tx.section(AILO_RECORD_CONVERSATION_ITEMS),
                     owner.record_limit);
      rows.array();
      api_conversation_items(rows, *s, request.items);
      rows.end_array();
      rows.finish();
    }
  };
  const bool keep_checkpoint =
      saved_input ||
      ((action == AILO_CONVERSATION_CREATE || imported_checkpoint) &&
       !request.items.empty());
  auto tx = reserve();
  try {
    stage(*tx, keep_checkpoint);
  } catch (const failure &problem) {
    if (problem.status != AILO_OUT_OF_RANGE)
      throw;
    tx.reset();
    if (action == AILO_CONVERSATION_DELETE_ITEM) {
      // Reclaim space only when every surviving window proves which deleted
      // IDs it can restore. Retry against the same conversation revision.
      if (preserve_checkpoint_on_delete ||
          !prune_unreferenced_deletions(self, *s, surviving_checkpoint,
                                        item_id))
        throw;
    } else if (!keep_checkpoint || imported_checkpoint)
      throw;
    // Retry with an empty checkpoint, streaming the archive to its sink.
    s->rebuild = true;
    tx = reserve();
    stage(*tx, false);
  }
  tx->commit(self);
  info.stored = 1;
  wire_json out(api_sink(self, sink, user, info));
  if (action == AILO_CONVERSATION_DELETE) {
    out.object();
    out.key("id");
    out.string(s->id);
    out.key("object");
    out.string("conversation.deleted");
    out.key("deleted");
    out.boolean(true);
    out.end_object();
  } else if (action == AILO_CONVERSATION_APPEND) {
    out.object();
    out.key("object");
    out.string("list");
    out.key("data");
    out.array();
    for (const auto &wire : s->wire_items)
      out.value(wire.json);
    out.end_array();
    for (const char *name : {"first_id", "last_id"}) {
      out.key(name);
      if (s->incoming.items.empty())
        out.null();
      else
        out.string(std::string(name) == "first_id"
                       ? s->incoming.items.front()->id
                       : s->incoming.items.back()->id);
    }
    out.key("has_more");
    out.boolean(false);
    out.end_object();
  } else
    api_conversation_header(out, *s);
  out.finish();
}
ailo_status operation_call(ailo_client *client, int mode, const char *id,
                           const char *item, const void *json, size_t size,
                           ailo_output_sink sink, void *user,
                           ailo_api_info *info, ailo_error *error) {
  if (info)
    *info = {};
  if (!sink || !info) {
    if (info)
      info->http_status = 400;
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "API sink and info are required");
  }
  const auto status = boundary(error, [&] {
    operation call(client);
    info->content_type = "application/json";
    if (mode == 5 || mode == 6) {
      required(*call.self.openai, id);
      if (mode == 5)
        required(*call.self.openai, item);
      api_conversation_query_output(call.self, id, mode == 5 ? item : nullptr,
                                    json, size, sink, user, *info);
    } else if (mode == 7) {
      const auto snapshot =
          load_conversation(*call.self.openai, id, conversation_read::header);
      wire_json out(api_sink(call.self, sink, user, *info));
      api_conversation_header(out, *snapshot);
      out.finish();
      info->stored = 1;
    } else
      manage(call.self, static_cast<ailo_conversation_action>(mode), id, item,
             json, size, sink, user, *info);
  });
  if (!info->started)
    info->http_status = api_http_status(status);
  return status;
}
} // namespace
} // namespace client
} // namespace ailo
#define CONVERSATION_CALL(mode, id, item, json, size)                          \
  return ailo::client::operation_call(client, mode, id, item, json, size,      \
                                      sink, user, info, error)
AILO_PUBLIC ailo_status ailo_client_conversation_create(
    ailo_client *client, const void *json, size_t size, ailo_output_sink sink,
    void *user, ailo_api_info *info, ailo_error *error) {
  CONVERSATION_CALL(0, nullptr, nullptr, json, size);
}
AILO_PUBLIC ailo_status ailo_client_conversation_retrieve(
    ailo_client *client, const char *id, ailo_output_sink sink, void *user,
    ailo_api_info *info, ailo_error *error) {
  CONVERSATION_CALL(7, id, nullptr, nullptr, 0);
}
AILO_PUBLIC ailo_status ailo_client_conversation_update(
    ailo_client *client, const char *id, const void *json, size_t size,
    ailo_output_sink sink, void *user, ailo_api_info *info, ailo_error *error) {
  CONVERSATION_CALL(1, id, nullptr, json, size);
}
AILO_PUBLIC ailo_status ailo_client_conversation_delete(
    ailo_client *client, const char *id, ailo_output_sink sink, void *user,
    ailo_api_info *info, ailo_error *error) {
  CONVERSATION_CALL(2, id, nullptr, nullptr, 0);
}
AILO_PUBLIC ailo_status ailo_client_conversation_items_create(
    ailo_client *client, const char *id, const void *json, size_t size,
    ailo_output_sink sink, void *user, ailo_api_info *info, ailo_error *error) {
  CONVERSATION_CALL(3, id, nullptr, json, size);
}
AILO_PUBLIC ailo_status ailo_client_conversation_item_delete(
    ailo_client *client, const char *id, const char *item,
    ailo_output_sink sink, void *user, ailo_api_info *info, ailo_error *error) {
  CONVERSATION_CALL(4, id, item, nullptr, 0);
}
AILO_PUBLIC ailo_status ailo_client_conversation_item_retrieve(
    ailo_client *client, const char *id, const char *item, const void *json,
    size_t size, ailo_output_sink sink, void *user, ailo_api_info *info,
    ailo_error *error) {
  CONVERSATION_CALL(5, id, item, json, size);
}
AILO_PUBLIC ailo_status ailo_client_conversation_items_list(
    ailo_client *client, const char *id, const void *json, size_t size,
    ailo_output_sink sink, void *user, ailo_api_info *info, ailo_error *error) {
  CONVERSATION_CALL(6, id, nullptr, json, size);
}
