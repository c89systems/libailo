#include "ailo_bounded_json_internal.hpp"
#include "ailo_cache_internal.hpp"
#include "ailo_compaction_internal.hpp"
#include "ailo_logging_internal.hpp"
#include "ailo_media_internal.hpp"
#include "ailo_openai_crypto_internal.hpp"
#include "ailo_openai_internal.hpp"
#include "ailo_reasoning_internal.hpp"
#include "ailo_tools_internal.hpp"
#include <algorithm>
#include <openssl/crypto.h>
#include <optional>
#include <set>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))
namespace ailo {
namespace client {
namespace {
[[noreturn]] void invalid() {
  throw failure(AILO_INVALID_ARGUMENT,
                "Responses compaction authentication or window binding failed");
}
sealed_summary seal(state &self, const std::vector<ailo_item> &items,
                    const std::vector<ailo_item> *output = nullptr,
                    const std::string &id = {}) {
  ailo_api_info identity{};
  if (id.empty())
    api_identity(identity, "cmp_");
  sealed_summary result{id.empty() ? identity.id : id, {}};
  result.encrypted_content = api_seal_item(self, api_item_purpose::compaction,
                                           result.id, [&](wire_json &out) {
                                             out.object();
                                             out.key("input");
                                             out.array();
                                             for (const auto &i : items)
                                               api_canonical_item(out, i);
                                             out.end_array();
                                             if (output) {
                                               out.key("ailo_automatic");
                                               out.boolean(true);
                                               out.key("output");
                                               out.array();
                                               for (const auto &i : *output)
                                                 api_canonical_item(out, i);
                                               out.end_array();
                                             }
                                             out.end_object();
                                           });
  return result;
}
void add(transcript &out, const ailo_item &item) {
  if (out.items.size() == 4096)
    throw failure(AILO_OUT_OF_RANGE, "Responses compaction exceeds 4096 items");
  out.items.push_back(std::make_shared<owned_item>(
      item, out.bytes, 64 * 1024 * 1024, out.parts));
}
size_t token_position(const std::vector<ailo_item> &items, bool required) {
  size_t position = items.size();
  for (size_t i = 0; i < items.size(); ++i)
    if (items[i].kind == AILO_ITEM_COMPACTION) {
      if (position != items.size())
        invalid();
      position = i;
    }
  if (required && position == items.size())
    invalid();
  return position;
}
class archived_tool_calls {
  std::set<std::string_view> calls;

public:
  void retain(const ailo_item &item) {
    if (item.kind == AILO_ITEM_FUNCTION_CALL && item.call_id)
      calls.insert(item.call_id);
    else if (item.kind == AILO_ITEM_FUNCTION_RESULT && item.call_id)
      calls.erase(item.call_id);
  }
  bool orphan(const ailo_item &item) const {
    return item.kind == AILO_ITEM_FUNCTION_RESULT && item.call_id &&
           !calls.count(item.call_id);
  }
};
void bind_request(openai_request &request, transcript &&input) {
  request.input = std::move(input);
  request.items = request.input.views();
  request.generation.items = request.items.data();
  request.generation.item_count = request.items.size();
}
void shift_sources(compaction_payload &payload, size_t prefix, bool remove,
                   size_t limit) {
  if (!prefix)
    return;
  const auto facts = parse_summary(payload.summary, payload.source_items);
  bounded_json out(limit);
  out.object();
  out.key("facts");
  out.array();
  for (const auto &fact : facts) {
    if (remove && fact.source < prefix)
      invalid();
    out.object();
    out.key("source");
    out.number(remove ? fact.source - prefix : fact.source + prefix);
    for (const auto &p :
         {std::pair<const char *, const std::string &>{"kind", fact.kind},
          {"role", fact.role},
          {"id", fact.id},
          {"call_id", fact.call_id},
          {"name", fact.name},
          {"category", fact.category},
          {"text", fact.text}}) {
      out.key(p.first);
      out.string(p.second);
    }
    if (!fact.media.empty()) {
      out.key("media");
      out.string(fact.media);
    }
    out.end_object();
  }
  out.end_array();
  out.end_object();
  auto summary = out.finish();
  OPENSSL_cleanse(payload.summary.data(), payload.summary.size());
  payload.summary = std::move(summary);
}
} // namespace

// Canonical wire windows exclude ephemeral top-level instructions. Native
// binding is authenticated before removing that prefix and resealing the token.
static transcript canonical_window(state &self,
                                   const std::vector<ailo_item> &items,
                                   size_t instructions) {
  if (instructions > items.size())
    invalid();
  transcript result;
  const size_t position = token_position(items, false);
  if (position == items.size()) {
    for (size_t i = instructions; i < items.size(); ++i)
      add(result, items[i]);
    return result;
  }
  if (position < instructions)
    invalid();
  self.ensure_loaded();
  identify_cache(self, true);
  auto payload = self.compactor->open(items[position].id,
                                      items[position].encrypted_content,
                                      self.conversation_identity, &self);
  verify_compaction_binding(*payload, items.data(), items.size(), position);
  if (payload->cut < instructions || payload->retained.size() < instructions ||
      payload->source_items < instructions)
    invalid();
  shift_sources(*payload, instructions, true, self.compactor->max_item_bytes);
  payload->retained.erase(payload->retained.begin(),
                          payload->retained.begin() +
                              static_cast<ptrdiff_t>(instructions));
  payload->cut -= instructions;
  payload->source_items -= instructions;
  const auto native =
      self.compactor->seal(*payload, self.conversation_identity, &self);
  std::vector<ailo_item> window(
      items.begin() + static_cast<ptrdiff_t>(instructions), items.end());
  const size_t cut = position - instructions;
  window[cut].id = native.id.c_str();
  window[cut].encrypted_content = native.encrypted_content.c_str();
  for (const auto &i : window)
    add(result, i);
  return result;
}
transcript api_compacted_window(state &self,
                                const std::vector<ailo_item> &items,
                                size_t instructions) {
  auto result = canonical_window(self, items, instructions);
  const auto window = result.views();
  const size_t cut = token_position(window, false);
  if (cut == window.size())
    return result;
  const auto wire = seal(self, window);
  auto token = window[cut];
  token.id = wire.id.c_str();
  token.encrypted_content = wire.encrypted_content.c_str();
  transcript replaced;
  for (size_t i = 0; i < window.size(); ++i)
    add(replaced, i == cut ? token : window[i]);
  return replaced;
}
sealed_summary api_automatic_window(state &self,
                                    const std::vector<ailo_item> &items,
                                    size_t instructions,
                                    const std::vector<ailo_item> &output,
                                    const std::string &id) {
  const auto window = canonical_window(self, items, instructions);
  return seal(self, window.views(), &output, id);
}
static void open_checkpoint(state &self, const ailo_item &item,
                            api_plaintext &plain) {
  self.ensure_loaded();
  identify_cache(self, true);
  api_open_item(self, api_item_purpose::compaction, item.id,
                item.encrypted_content, plain);
}

bool api_compaction_replaces_history(state &self, const ailo_item &item) {
  api_plaintext plain;
  open_checkpoint(self, item, plain);
  openai_request header(openai_protocol::responses, plain.bytes.data(),
                        plain.bytes.size(), self.id, "__header__");
  return header.record_automatic;
}

bool api_compaction_referenced_ids(state &self, const ailo_item &item,
                                   const std::string &model_identity,
                                   const removed_conversation_items &removed,
                                   removed_conversation_items &referenced) {
  api_plaintext plain;
  try {
    api_open_item(self, api_item_purpose::compaction, item.id,
                  item.encrypted_content, plain, &model_identity);
  } catch (const failure &problem) {
    if (problem.status != AILO_INVALID_ARGUMENT)
      throw;
    return false;
  }
  openai_request input(openai_protocol::responses, plain.bytes.data(),
                       plain.bytes.size(), self.id, "input");
  if (!input.record_automatic)
    return false;
  openai_request output(openai_protocol::responses, plain.bytes.data(),
                        plain.bytes.size(), self.id, "output");
  for (const auto *window : {&input.items, &output.items}) {
    for (const auto &row : *window) {
      // An embedded summary may carry deleted text with no matching row ID.
      if (row.kind == AILO_ITEM_COMPACTION)
        return false;
      if (!row.id)
        continue;
      const auto entry = removed.find(row.id);
      if (entry == removed.end())
        continue;
      if (entry->second.count(""))
        referenced[entry->first].insert("");
      if (!row.encrypted_content) {
        const auto fingerprint = conversation_item_fingerprint(row);
        if (entry->second.count(fingerprint))
          referenced[entry->first].insert(fingerprint);
      }
    }
  }
  return true;
}

bool api_expand_compaction(state &self, openai_request &request,
                           bool automatic_only,
                           const removed_conversation_items *removed,
                           size_t archived_end,
                           const archive_input_index &index_archive,
                           const archive_tool_deletions *deleted_tools) {
  const auto row_suppressed = [&](const ailo_item &item) {
    return deleted_tools && item.id && deleted_tools->rows.count(item.id);
  };
  const auto copied_call_suppressed = [&](const ailo_item &item) {
    if (!deleted_tools || !item.id || item.kind != AILO_ITEM_FUNCTION_CALL)
      return false;
    const auto &rows = deleted_tools->rows;
    const auto found = rows.find(item.id);
    return found != rows.end() && !found->second.empty() &&
           found->second == conversation_item_fingerprint(item);
  };
  size_t position = request.items.size();
  for (size_t i = 0; i < request.items.size(); ++i)
    if (request.items[i].kind == AILO_ITEM_COMPACTION)
      position = i;
  if (position == request.items.size()) {
    std::vector<size_t> omitted;
    archived_tool_calls calls;
    for (size_t i = request.instruction_items; i < archived_end; ++i) {
      if (row_suppressed(request.items[i]) || calls.orphan(request.items[i]))
        omitted.push_back(i);
      else
        calls.retain(request.items[i]);
    }
    if (index_archive)
      index_archive(omitted);
    if (!omitted.empty()) {
      transcript surviving;
      for (size_t i = 0; i < request.items.size(); ++i)
        if (!std::binary_search(omitted.begin(), omitted.end(), i))
          add(surviving, request.items[i]);
      bind_request(request, std::move(surviving));
    }
    return false;
  }
  api_plaintext plain;
  open_checkpoint(self, request.items[position], plain);
  openai_request decoded(openai_protocol::responses, plain.bytes.data(),
                         plain.bytes.size(), self.id, "input");
  if (automatic_only && !decoded.record_automatic) {
    if (index_archive)
      index_archive({});
    return false;
  }
  const size_t cut = token_position(decoded.items, false),
               count = decoded.items.size(), prefix = request.instruction_items;
  // An automatic checkpoint of a small window may carry only original items.
  if (cut == count && !decoded.record_automatic)
    invalid();
  const bool archived = position < archived_end;
  const auto *checkpoint_calls = [&]() -> const std::set<std::string> * {
    if (!archived || !deleted_tools || !request.items[position].id)
      return nullptr;
    const auto &calls = deleted_tools->checkpoint_calls;
    const auto found = calls.find(request.items[position].id);
    return found == calls.end() ? nullptr : &found->second;
  }();
  const auto checkpoint_suppressed = [&](const ailo_item &item) {
    return checkpoint_calls && item.call_id &&
           (item.kind == AILO_ITEM_FUNCTION_CALL ||
            item.kind == AILO_ITEM_FUNCTION_RESULT) &&
           checkpoint_calls->count(item.call_id);
  };
  const bool has_removals = removed && !removed->empty();
  const auto matches_removed = [&](const ailo_item &item) {
    if (!has_removals || !item.id)
      return false;
    const auto entry = removed->find(item.id);
    if (entry == removed->end())
      return false;
    if (!item.encrypted_content && item.kind != AILO_ITEM_COMPACTION &&
        entry->second.count(conversation_item_fingerprint(item)))
      return true;
    if (!entry->second.count(""))
      return false;
    if (decoded.record_automatic && !archived)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Replacement reuses a deleted item ID without a "
                    "comparable fingerprint");
    return true;
  };
  std::optional<openai_request> automatic_output;
  std::set<std::string_view> copied_calls_with_deleted_results;
  if (decoded.record_automatic) {
    automatic_output.emplace(openai_protocol::responses, plain.bytes.data(),
                             plain.bytes.size(), self.id, "output");
    if (has_removals) {
      // Recompaction can copy a completed pair into a different checkpoint.
      // A deleted result identifies its call in this window only.
      for (const auto *window : {&decoded.items, &automatic_output->items})
        for (const auto &item : *window)
          if (item.kind == AILO_ITEM_FUNCTION_RESULT && item.call_id &&
              matches_removed(item))
            copied_calls_with_deleted_results.insert(item.call_id);
    }
  }
  size_t suffix = position + 1;
  std::vector<bool> omitted(count);
  std::vector<const char *> assigned;
  std::vector<size_t> archive_rows;
  if (!decoded.record_automatic) {
    assigned.resize(count);
    archive_rows.resize(count, SIZE_MAX);
    (void)token_position(request.items, false);
    const bool archive = archived && has_removals;
    const size_t end = archive ? archived_end : request.items.size();
    std::map<std::string_view, size_t> anonymous_deletions;
    if (archive) {
      std::set<std::string_view> named;
      for (const auto &item : decoded.items)
        if (item.id)
          named.insert(item.id);
      for (const auto &item : *removed)
        if (!named.count(item.first))
          for (const auto &fingerprint : item.second)
            if (!fingerprint.empty())
              ++anonymous_deletions[fingerprint];
    }
    // Match surviving archive rows in order. Only a recorded deletion may
    // account for an absent row, and freshly posted windows match in full.
    size_t offset = prefix;
    for (size_t i = 0; i < count; ++i) {
      const auto &expected = decoded.items[i];
      if (i == cut) {
        if (offset++ != position)
          invalid();
        continue;
      }
      if (archive && matches_removed(expected)) {
        omitted[i] = true;
        continue;
      }
      if (offset < end && offset != position) {
        const auto &stored = request.items[offset];
        auto supplied = stored;
        if (!expected.id)
          supplied.id = nullptr; // The archive assigns IDs to anonymous items.
        // A live row carrying a deleted anonymous item's assigned ID can
        // belong to the suffix even when it copies the original content.
        if (fingerprint(expected) == fingerprint(supplied) &&
            (!archive || expected.id || !matches_removed(stored))) {
          if (!expected.id)
            assigned[i] = stored.id;
          if (offset < archived_end)
            archive_rows[i] = offset;
          ++offset;
          continue;
        }
      }
      if (archive && !expected.id) {
        const auto deletion =
            anonymous_deletions.find(conversation_item_fingerprint(expected));
        if (deletion != anonymous_deletions.end() && deletion->second) {
          --deletion->second;
          omitted[i] = true;
          continue;
        }
      }
      invalid();
    }
    suffix = offset;
  }
  const bool keep_summary =
      !has_removals && (!checkpoint_calls || checkpoint_calls->empty()) &&
      !std::any_of(decoded.items.begin(), decoded.items.end(),
                   copied_call_suppressed);
  sealed_summary native;
  if (cut < count) {
    auto payload = self.compactor->open(decoded.items[cut].id,
                                        decoded.items[cut].encrypted_content,
                                        self.conversation_identity, &self);
    verify_compaction_binding(*payload, decoded.items.data(), count, cut);
    // A summary may contain deleted source text without its original ID.
    // Authenticate the old window, then restore only its surviving items.
    if (keep_summary) {
      if (prefix > 4096 - payload->source_items)
        throw failure(
            AILO_OUT_OF_RANGE,
            "Responses instruction prefix exceeds its compaction item budget");
      shift_sources(*payload, prefix, false, self.compactor->max_item_bytes);
      // The portable token authenticated anonymous items. The resealed
      // checkpoint binds those same items to their assigned archive IDs.
      for (size_t i = 0; i < assigned.size(); ++i) {
        const size_t retained_index = i - (i > cut);
        if (assigned[i] && retained_index < payload->retained.size()) {
          auto item = decoded.items[i];
          item.id = assigned[i];
          payload->retained[retained_index] = fingerprint(item);
        }
      }
      std::vector<compaction_digest> retained;
      for (size_t i = 0; i < prefix; ++i)
        retained.push_back(fingerprint(request.items[i]));
      retained.insert(retained.end(), payload->retained.begin(),
                      payload->retained.end());
      payload->retained = std::move(retained);
      payload->cut += prefix;
      payload->source_items += prefix;
      native =
          self.compactor->seal(*payload, self.conversation_identity, &self);
    }
  }
  transcript expanded;
  std::set<std::string_view> removed_calls;
  archived_tool_calls archived_calls;
  std::vector<size_t> omitted_archive;
  const bool filter_archived_results = archived;
  const auto append = [&](const ailo_item &item) {
    add(expanded, item);
    // The decoded output window is destroyed before replay reaches the suffix.
    if (filter_archived_results)
      archived_calls.retain(expanded.items.back()->view());
  };
  const auto restore = [&](const ailo_item &item, bool deleted = false,
                           size_t archive_row = SIZE_MAX) {
    if (checkpoint_suppressed(item) ||
        (archive_row != SIZE_MAX && row_suppressed(item))) {
      if (index_archive && archive_row != SIZE_MAX)
        omitted_archive.push_back(archive_row);
      return;
    }
    if (deleted || matches_removed(item) || copied_call_suppressed(item) ||
        (item.kind == AILO_ITEM_FUNCTION_CALL && item.call_id &&
         copied_calls_with_deleted_results.count(item.call_id))) {
      if (item.kind == AILO_ITEM_FUNCTION_CALL && item.call_id)
        removed_calls.insert(item.call_id);
      return;
    }
    if (item.kind == AILO_ITEM_FUNCTION_RESULT && item.call_id &&
        removed_calls.count(item.call_id)) {
      if (index_archive && archive_row != SIZE_MAX)
        omitted_archive.push_back(archive_row);
      return;
    }
    if (item.kind == AILO_ITEM_FUNCTION_CALL && item.call_id)
      removed_calls.erase(item.call_id);
    append(item);
  };
  for (size_t i = 0; i < prefix; ++i)
    add(expanded, request.items[i]);
  for (size_t i = 0; i < count; ++i) {
    auto item = decoded.items[i];
    if (i == cut) {
      if (!keep_summary)
        continue;
      item.id = native.id.c_str();
      item.encrypted_content = native.encrypted_content.c_str();
    } else if (!assigned.empty() && assigned[i])
      item.id = assigned[i];
    restore(item, omitted[i],
            archive_rows.empty() ? SIZE_MAX : archive_rows[i]);
  }
  if (automatic_output)
    for (const auto &i : automatic_output->items)
      restore(i);
  for (size_t i = suffix; i < request.items.size(); ++i) {
    const auto &item = request.items[i];
    // The repository admitted these results with a call. A deletion can remove
    // that call from the opaque window or from its archived suffix. Validate
    // fresh input normally, including any result whose call is now missing.
    if (filter_archived_results && i < archived_end &&
        (row_suppressed(item) || archived_calls.orphan(item))) {
      if (index_archive)
        omitted_archive.push_back(i);
      continue;
    }
    append(item);
  }
  // Index the wire checkpoint and surviving archive rows before replacing the
  // request with the authenticated contents of the checkpoint.
  if (index_archive)
    index_archive(omitted_archive);
  bind_request(request, std::move(expanded));
  return decoded.record_automatic;
}
} // namespace client
} // namespace ailo

AILO_PUBLIC ailo_status ailo_client_response_compact(
    ailo_client *client, const void *json, size_t size, ailo_output_sink sink,
    void *user, ailo_api_info *info, ailo_error *error) {
  using namespace ailo::client;
  if (info)
    *info = {};
  if (!sink || !info) {
    if (info)
      info->http_status = 400;
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "API sink and output info are required");
  }
  const auto status = boundary(error, [&] {
    operation call(client);
    auto &self = call.self;
    openai_request request(openai_protocol::compact, json, size, self.id);
    resolve_media(self, request);
    // Compaction itself is stateless. Only an explicit prior-response read
    // needs a durable repository; no record is reserved or published here.
    request.store = 0;
    (void)resolve_retention(request, self.openai->policy, api_now());
    self.ensure_replay_compactor();
    api_prior_input(self, request);
    api_expand_compaction(self, request);
    api_expand_reasoning(self, request);
    self.ensure_loaded();
    identify_cache(self, true);
    log_scope logs(self.logging.get(), log_phase::compact);
    auto tools = prepare_tools(request.generation);
    const auto input = prepare_replay(self, request.generation, true, true);
    const auto prompt =
        render_prompt(self, input, tools, request.generation).prompt;
    if ((input.media.empty() ? prompt_token_count(self, prompt)
                             : media_token_count(self, input, prompt)) >
        llama_n_ctx(self.context.get()))
      throw failure(
          AILO_CONTEXT_LIMIT,
          "Standalone Responses compaction input exceeds the model context");
    ailo_compaction_info compact{};
    ailo_usage work{};
    compaction_task task{};
    task.allow_unanswered_reasoning = true;
    task.instructions =
        request.instructions.empty() ? nullptr : request.instructions.c_str();
    task.usage = &work;
    std::unique_ptr<ailo_continuation, decltype(&ailo_continuation_destroy)>
        window(compact_window(self, request.generation, self.openai->compaction,
                              compact, nullptr, &task),
               ailo_continuation_destroy);
    const auto canonical = api_compacted_window(
        self, get_continuation(window.get()).current->views(),
        request.instruction_items);
    if (canonical.bytes > self.openai->memory_limit)
      throw failure(AILO_OUT_OF_RANGE,
                    "Responses compaction output exceeds its memory limit");
    info->content_type = "application/json";
    api_identity(*info, "resp_");
    info->run.actual_backend = self.actual;
    info->run.usage = work;
    info->run.usage.compaction_prompt_tokens = compact.summary_prompt_tokens;
    info->run.usage.compaction_completion_tokens =
        compact.summary_completion_tokens;
    info->run.usage.compaction_passes = compact.summary_passes;
    wire_json out(api_sink(self, sink, user, *info));
    out.object();
    out.key("id");
    out.string(info->id);
    out.key("object");
    out.string("response.compaction");
    out.key("created_at");
    out.number(api_now());
    out.key("output");
    out.array();
    for (const auto &i : canonical.items)
      api_canonical_item(out, i->view());
    out.end_array();
    out.key("usage");
    out.object();
    const auto input_tokens =
                   ailo::detail::to_native(compact.summary_prompt_tokens),
               output_tokens =
                   ailo::detail::to_native(compact.summary_completion_tokens);
    out.key("input_tokens");
    out.number(input_tokens);
    out.key("output_tokens");
    out.number(output_tokens);
    out.key("total_tokens");
    out.number(input_tokens + output_tokens);
    out.key("input_tokens_details");
    out.object();
    out.key("cached_tokens");
    out.number(0);
    out.key("cache_write_tokens");
    out.number(0);
    out.end_object();
    out.key("output_tokens_details");
    out.object();
    out.key("reasoning_tokens");
    out.number(ailo::detail::to_native(work.reasoning_tokens));
    out.end_object();
    out.end_object();
    out.end_object();
    out.finish();
  });
  if (!info->started)
    info->http_status = api_http_status(status);
  return status;
}
