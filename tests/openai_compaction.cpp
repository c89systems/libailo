#include "ailo_cache_internal.hpp"
#include "ailo_compaction_internal.hpp"
#include "ailo_openai_internal.hpp"
#include "ailo_store_internal.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <thread>
using namespace ailo::client;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c))                                                                  \
      throw std::runtime_error(std::string(#c) + " at " +                      \
                               std::to_string(__LINE__));                      \
  } while (0)
ailo_error error{};
using client_owner =
    std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)>;
using key_owner =
    std::unique_ptr<ailo_compactor, decltype(&ailo_compactor_destroy)>;
const char *plain =
    "{% for m in messages %}{{m.role}}:{{m.content}}|{% endfor %}";
const char *tool_template =
    R"({% if tools %}{{tools | tojson}}{% endif %}{% for m in messages %}{{m.role}}:{{m.content}}{% if m.tool_calls is defined %}{% for c in m.tool_calls %}<call>{"name":{{c.function.name | tojson}},"arguments":{% if c.function.arguments is string %}{{c.function.arguments}}{% else %}{{c.function.arguments | tojson}}{% endif %}}</call>{% endfor %}{% endif %}|{% endfor %}{% if add_generation_prompt %}assistant:{% endif %})";
key_owner keys(const std::string &key, unsigned ttl = 0,
               size_t limit = 1024 * 1024, const std::string *old = nullptr) {
  auto config = ailo_compactor_default_config();
  config.namespace_id = "key-domain";
  config.current_key = {old ? "new" : "one", key.data(), key.size()};
  config.ttl_seconds = ttl;
  config.max_item_bytes = limit;
  ailo_compaction_key prior{"one", old ? old->data() : nullptr,
                            old ? old->size() : 0};
  if (old) {
    config.old_keys = &prior;
    config.old_key_count = 1;
  }
  ailo_compactor *result = nullptr;
  CHECK(ailo_compactor_new(&config, &result, &error) == AILO_OK);
  return {result, ailo_compactor_destroy};
}
client_owner create(const std::string &path, const ailo_openai_config &profile,
                    ailo_compactor *owner = nullptr, const char *source = plain,
                    bool lazy = false) {
  auto config = ailo_client_default_config();
  config.source.local_path = path.c_str();
  config.backend = AILO_BACKEND_CPU;
  config.threads = 1;
  config.context_tokens = 4096;
  config.chat_template = source;
  config.openai = &profile;
  config.compactor = owner;
  config.lazy = lazy;
  ailo_client *result = nullptr;
  CHECK(ailo_client_new(&config, &result, &error) == AILO_OK);
  return {result, ailo_client_destroy};
}
struct output {
  std::string bytes;
  int action = 1;
  ailo_client *receiver = nullptr;
  bool busy = false;
  ailo_api_info *info = nullptr;
  size_t boundary = 0, first_delta = SIZE_MAX, control_at = SIZE_MAX;
  size_t first_reasoning = SIZE_MAX, reasoning_done = SIZE_MAX;
  int control_action = 1;
  static int send(void *u, const void *p, size_t n) {
    auto &out = *static_cast<output *>(u);
    out.bytes.append(static_cast<const char *>(p), n);
    size_t end;
    while ((end = out.bytes.find("\n\n", out.boundary)) != std::string::npos) {
      const auto frame = out.bytes.substr(out.boundary, end - out.boundary);
      out.boundary = end + 2;
      if (out.info && frame.find("event: response.reasoning_text.delta") == 0 &&
          out.first_reasoning == SIZE_MAX)
        out.first_reasoning = out.info->run.usage.completion_tokens.lo;
      if (out.info && frame.find("event: response.output_item.done") == 0 &&
          frame.find("\"type\":\"reasoning\"") != std::string::npos)
        out.reasoning_done = out.info->run.usage.completion_tokens.lo;
      if (out.info && frame.find("event: response.output_text.delta") == 0 &&
          frame.find("\"delta\":\"\"") == std::string::npos &&
          out.first_delta == SIZE_MAX)
        out.first_delta = out.info->run.usage.completion_tokens.lo;
      if (frame.find("event: response.output_item.added") == 0 &&
          frame.find("\"type\":\"compaction\"") != std::string::npos) {
        if (out.info)
          out.control_at = out.info->run.usage.completion_tokens.lo;
        if (out.control_action != 1)
          return out.control_action;
      }
    }
    if (out.receiver) {
      char *text = nullptr;
      out.busy = out.receiver->capabilities(out.receiver, &text, nullptr) ==
                     AILO_BUSY &&
                 !text;
    }
    return out.action;
  }
};
struct history {
  std::vector<std::string> text{"Finish ticket T-1. " + std::string(1000, 'x'),
                                "old answer",
                                "older",
                                "answer",
                                "recent",
                                "answer",
                                "newest",
                                "answer",
                                "current"};
  std::vector<ailo_content> parts;
  std::vector<ailo_item> items;
  history() {
    for (const auto &s : text)
      parts.push_back({AILO_CONTENT_TEXT, s.data(), s.size(), nullptr});
    for (size_t i = 0; i < parts.size(); ++i) {
      ailo_item item{};
      item.role = i % 2 ? AILO_ROLE_ASSISTANT : AILO_ROLE_USER;
      item.content = &parts[i];
      item.content_count = 1;
      items.push_back(item);
    }
  }
};
std::string request(const std::vector<ailo_item> &items,
                    const char *instructions, bool compact = false) {
  std::string bytes;
  wire_json out([&](const void *p, size_t n) {
    bytes.append(static_cast<const char *>(p), n);
  });
  out.object();
  out.key("model");
  out.string("local-model");
  out.key("input");
  out.array();
  for (const auto &i : items)
    api_canonical_item(out, i);
  out.end_array();
  if (instructions) {
    out.key("instructions");
    out.string(instructions);
  }
  if (!compact) {
    out.key("store");
    out.boolean(false);
    out.key("stream");
    out.boolean(true);
    out.key("max_output_tokens");
    out.number(2);
    out.key("temperature");
    out.real(0);
    out.key("stream_options");
    out.object();
    out.key("include_obfuscation");
    out.boolean(false);
    out.end_object();
  }
  out.end_object();
  out.finish();
  return bytes;
}
ailo_status generate(ailo_client *client, const std::string &json, output &seen,
                     ailo_api_info &info) {
  return client->responses(client, json.data(), json.size(), output::send,
                           &seen, &info, &error);
}
std::string terminal(const std::string &frames) {
  const auto event = frames.rfind("event: response.");
  CHECK(event != std::string::npos);
  const auto begin = frames.find("\"response\":", event);
  CHECK(begin != std::string::npos);
  const auto end = frames.find("\n\n", begin);
  CHECK(end != std::string::npos && frames[end - 1] == '}');
  return frames.substr(begin + 11, end - begin - 12);
}
std::string automatic(std::string body, size_t threshold) {
  CHECK(body.back() == '}');
  body.pop_back();
  return body +
         ",\"context_management\":[{\"type\":\"compaction\","
         "\"compact_threshold\":" +
         std::to_string(threshold) + "}]}";
}
void truncated_automatic_call(const std::string &path,
                              const ailo_openai_config &profile,
                              ailo_compactor *owner) {
  auto receiver = create(path, profile, owner, tool_template);
  history source;
  auto body = request(source.items, "Only this automatic request");
  const auto count = body.find("\"max_output_tokens\":2");
  CHECK(count != std::string::npos);
  body[count + std::strlen("\"max_output_tokens\":")] = '3';
  body.pop_back();
  body +=
      R"(,"tools":[{"type":"function","name":"lookup","strict":true,"parameters":{"type":"object","properties":{"text":{"const":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}},"required":["text"],"additionalProperties":false}}],"tool_choice":{"type":"function","name":"lookup"},"parallel_tool_calls":false})";
  ailo_api_info info{};
  output seen;
  CHECK(generate(receiver.get(), body, seen, info) == AILO_OK);
  const auto prompt_tokens = info.run.usage.prompt_tokens.lo;
  auto bracketed_source = std::string(tool_template);
  bracketed_source.replace(bracketed_source.find("<call>"), 6, "[0]");
  auto bracketed = create(path, profile, owner, bracketed_source.c_str());
  auto invalid_grammar = body;
  const std::string named_tool =
      R"("tool_choice":{"type":"function","name":"lookup"})";
  invalid_grammar.replace(invalid_grammar.find(named_tool), named_tool.size(),
                          R"("tool_choice":"auto")");
  invalid_grammar.insert(invalid_grammar.size() - 1,
                         R"(,"text":{"format":{"type":"json_object"}})");
  seen = {};
  CHECK(generate(bracketed.get(), automatic(invalid_grammar, prompt_tokens),
                 seen, info) == AILO_UNSUPPORTED);
  CHECK(!info.started && seen.bytes.empty() &&
        !info.run.usage.compaction_passes &&
        std::strstr(error.message, "ambiguous with a JSON answer"));
  const auto preflight = automatic(body, prompt_tokens);
  const auto inflight = automatic(body, prompt_tokens + 2);
  seen = {};
  seen.info = &info;
  CHECK(generate(receiver.get(), inflight, seen, info) == AILO_OK &&
        info.run.usage.compaction_passes == 1 && seen.control_at == 2);
  const auto json = terminal(seen.bytes);
  openai_request result(openai_protocol::responses, json.data(), json.size(),
                        "local-model", "output");
  CHECK(result.items.size() == 2 &&
        result.items[0].kind == AILO_ITEM_FUNCTION_CALL &&
        result.items[1].kind == AILO_ITEM_COMPACTION &&
        json.find("\"type\":\"function_call\",\"status\":\"incomplete\"") !=
            std::string::npos);
  seen = {};
  CHECK(generate(receiver.get(),
                 request({result.items[1], source.items.back()}, nullptr), seen,
                 info) == AILO_OK);
  seen = {};
  seen.info = &info;
  CHECK(generate(receiver.get(), preflight, seen, info) == AILO_OK &&
        info.run.usage.compaction_passes == 1 && seen.control_at == 0);
  const auto before_call = terminal(seen.bytes);
  const size_t first = before_call.find("\"output\":[");
  CHECK(first != std::string::npos);
  const size_t end = before_call.find("],\"parallel_tool_calls\":", first);
  CHECK(end != std::string::npos);
  CHECK(before_call.find("\"type\":\"function_call\",\"status\":\"incomplete\"",
                         first) < end);
  auto replay_history = std::string(R"({"model":"local-model","input":)") +
                        before_call.substr(first + 9, end - first - 9) +
                        R"(,{"role":"user","content":"Continue"}])";
  seen = {};
  CHECK(generate(receiver.get(),
                 replay_history +
                     R"(,"store":false,"temperature":0,"max_output_tokens":2})",
                 seen, info) == AILO_OK);
  // Truncation may happen before the model supplies any function name.
  const std::string name = R"("name":"lookup")";
  const auto named = replay_history.find(name);
  CHECK(named != std::string::npos);
  replay_history.replace(named, name.size(), R"("name":"")");
  seen = {};
  CHECK(generate(receiver.get(),
                 replay_history +
                     R"(,"store":false,"temperature":0,"max_output_tokens":2})",
                 seen, info) == AILO_OK);
  const auto compact = replay_history + "}";
  seen = {};
  CHECK(receiver->response_compact(receiver.get(), compact.data(),
                                   compact.size(), output::send, &seen, &info,
                                   &error) == AILO_OK);
}
void media_provenance_after_rebase(ailo_client *client) {
  auto &self = *static_cast<state *>(client->state);
  self.ensure_loaded();
  identify_cache(self, true);
  const std::string body =
      R"({"instructions":"Old policy","input":"Continue"})";
  openai_request original(openai_protocol::responses, body.data(), body.size(),
                          self.id);
  CHECK(original.instruction_items == 1 && original.items.size() == 2);
  compaction_payload payload;
  const std::string media =
      std::string(64, 'a') + ':' + std::string(64, 'b') + ':';
  payload.summary =
      R"({"facts":[{"source":1,"kind":"message","role":"user","id":"photo","call_id":"","name":"","category":"finding","text":"Recorded provenance","media":")" +
      media + R"("}]})";
  payload.cut = 1;
  payload.source_items = 3;
  payload.removed_items = 1;
  for (const auto &item : original.items)
    payload.retained.push_back(fingerprint(item));
  const auto sealed = self.compactor->seal(payload, self.conversation_identity);
  ailo_item control{};
  control.kind = AILO_ITEM_COMPACTION;
  control.id = sealed.id.c_str();
  control.encrypted_content = sealed.encrypted_content.c_str();
  original.items.insert(original.items.begin() + 1, control);
  const auto portable = api_compacted_window(self, original.items, 1);
  const auto replay = request(portable.views(), "Replacement policy");
  openai_request rebased(openai_protocol::responses, replay.data(),
                         replay.size(), self.id);
  api_expand_compaction(self, rebased);
  CHECK(rebased.items.size() == 3 &&
        rebased.items[1].kind == AILO_ITEM_COMPACTION);
  const auto &native = rebased.items[1];
  const auto opened = self.compactor->open(native.id, native.encrypted_content,
                                           self.conversation_identity);
  verify_compaction_binding(*opened, rebased.items.data(), rebased.items.size(),
                            1);
  const removed_conversation_items removed{{"photo", {""}}};
  openai_request filtered(openai_protocol::responses, replay.data(),
                          replay.size(), self.id);
  CHECK(!api_expand_compaction(self, filtered, false, &removed));
  CHECK(filtered.items.size() == 2 && filtered.instruction_items == 1 &&
        filtered.items[1].kind == AILO_ITEM_MESSAGE &&
        filtered.items[1].content_count == 1 &&
        std::string_view(
            static_cast<const char *>(filtered.items[1].content[0].data),
            filtered.items[1].content[0].size) == "Continue");
  const auto facts = parse_summary(opened->summary, opened->source_items);
  CHECK(facts.size() == 1 && facts[0].media == media && facts[0].source == 1);
}
void automatic_cases(const std::string &path, ailo_openai_config profile,
                     ailo_compactor *owner) {
  auto receiver = create(path, profile, owner);
  history source;
  auto body = request(source.items, "Only this automatic request");
  const auto count = body.find("\"max_output_tokens\":2");
  CHECK(count != std::string::npos);
  body.replace(count, std::strlen("\"max_output_tokens\":2"),
               "\"max_output_tokens\":128,\"text\":{\"format\":{"
               "\"type\":\"json_schema\",\"name\":\"answer\",\"strict\":true,"
               "\"schema\":{\"const\":{\"text\":\"" +
                   std::string(32, 'a') + "\"}}}}");
  body.pop_back();
  body += ",\"include\":[\"message.output_text.logprobs\"],\"top_logprobs\":2}";
  ailo_api_info info{};
  output baseline;
  CHECK(generate(receiver.get(), body, baseline, info) == AILO_OK);
  const auto prompt = info.run.usage.prompt_tokens.lo;
  auto baseline_json = terminal(baseline.bytes);
  openai_request reference(openai_protocol::responses, baseline_json.data(),
                           baseline_json.size(), "local-model", "output");
  const std::string expected = "{\"text\":\"" + std::string(32, 'a') + "\"}";
  CHECK(reference.items.size() == 1 &&
        reference.items[0].content[0].size == expected.size() &&
        std::memcmp(reference.items[0].content[0].data, expected.data(),
                    expected.size()) == 0);
  const auto completion_tokens = info.run.usage.completion_tokens.lo;
  // The same active message spans the in-flight rebuild without replacing its
  // ID or replaying already delivered bytes. Its completed opaque item also
  // preserves that whole message if a caller prunes everything before it.
  const auto inflight = automatic(body, prompt + 3);
  output seen;
  seen.info = &info;
  CHECK(generate(receiver.get(), inflight, seen, info) == AILO_OK &&
        seen.first_delta == 1 && seen.control_at == 3 &&
        info.run.usage.compaction_passes == 1 &&
        info.run.usage.context_replay_tokens.lo &&
        info.run.usage.completion_tokens.lo == completion_tokens);
  auto json = terminal(seen.bytes);
  CHECK(json.find("\"logprobs\":[{") != std::string::npos);
  openai_request result(openai_protocol::responses, json.data(), json.size(),
                        "local-model", "output");
  CHECK(result.items.size() == 2 && result.items[0].kind == AILO_ITEM_MESSAGE &&
        result.items[1].kind == AILO_ITEM_COMPACTION &&
        result.items[0].content[0].size == expected.size() &&
        std::memcmp(result.items[0].content[0].data,
                    reference.items[0].content[0].data, expected.size()) == 0);
  auto full = source.items;
  full.insert(full.end(), result.items.begin(), result.items.end());
  std::vector<ailo_item> pruned{result.items.back()};
  ailo_content next{AILO_CONTENT_TEXT, "Continue", 8, nullptr};
  ailo_item user{};
  user.role = AILO_ROLE_USER;
  user.content = &next;
  user.content_count = 1;
  full.push_back(user);
  pruned.push_back(user);
  seen = {};
  CHECK(generate(receiver.get(), request(full, "Replacement instructions"),
                 seen, info) == AILO_OK);
  const auto full_usage = info.run.usage.prompt_tokens.lo;
  const auto full_json = terminal(seen.bytes);
  seen = {};
  CHECK(generate(receiver.get(), request(pruned, "Replacement instructions"),
                 seen, info) == AILO_OK &&
        info.run.usage.prompt_tokens.lo == full_usage);
  const auto replay_json = terminal(seen.bytes);
  openai_request replay(openai_protocol::responses, replay_json.data(),
                        replay_json.size(), "local-model", "output");
  openai_request original(openai_protocol::responses, full_json.data(),
                          full_json.size(), "local-model", "output");
  CHECK(replay.items[0].content[0].size == original.items[0].content[0].size &&
        std::memcmp(replay.items[0].content[0].data,
                    original.items[0].content[0].data,
                    replay.items[0].content[0].size) == 0);
  // Compare with an independently compacted canonical input followed by the
  // COMPLETE active output, not merely the three-byte prefix at the checkpoint.
  const auto compact_body =
      request(source.items, "Only this automatic request", true);
  seen = {};
  CHECK(receiver->response_compact(receiver.get(), compact_body.data(),
                                   compact_body.size(), output::send, &seen,
                                   &info, &error) == AILO_OK);
  openai_request compacted(openai_protocol::responses, seen.bytes.data(),
                           seen.bytes.size(), "local-model", "output");
  auto equivalent = compacted.items;
  equivalent.push_back(result.items[0]);
  equivalent.push_back(user);
  seen = {};
  CHECK(generate(receiver.get(),
                 request(equivalent, "Replacement instructions"), seen,
                 info) == AILO_OK &&
        info.run.usage.prompt_tokens.lo == full_usage);
  auto corrupted = std::string(pruned[0].encrypted_content);
  corrupted[corrupted.size() / 2] =
      corrupted[corrupted.size() / 2] == 'A' ? 'B' : 'A';
  auto wrong = pruned;
  wrong[0].encrypted_content = corrupted.c_str();
  seen = {};
  CHECK(generate(receiver.get(), request(wrong, nullptr), seen, info) ==
            AILO_INVALID_ARGUMENT &&
        !info.started);
  // Compaction envelopes remain usable after reconstructing the client.
  receiver = create(path, profile, owner);
  seen = {};
  CHECK(generate(receiver.get(), request(pruned, "Replacement instructions"),
                 seen, info) == AILO_OK);
  for (size_t threshold : {size_t(900), size_t(0)}) {
    // Zero chooses the native default trigger and does not compact this input.
    const auto before =
        threshold ? automatic(body, threshold)
                  : body.substr(0, body.size() - 1) +
                        ",\"context_management\":[{\"type\":\"compaction\"}]}";
    seen = {};
    seen.info = &info;
    CHECK(generate(receiver.get(), before, seen, info) == AILO_OK);
    CHECK(threshold ? seen.control_at == 0 : seen.control_at == SIZE_MAX);
  }
  for (int action : {0, -1}) {
    seen = {};
    seen.control_action = action;
    CHECK(generate(receiver.get(), inflight, seen, info) ==
          (action ? AILO_SINK_FAILED : AILO_CANCELLED));
    CHECK(seen.bytes.find("event: response.incomplete") == std::string::npos &&
          seen.bytes.find("event: response.completed") == std::string::npos &&
          seen.bytes.find("event: response.failed") == std::string::npos);
  }
  seen = {};
  CHECK(generate(receiver.get(), automatic(body, 64), seen, info) ==
            AILO_INVALID_ARGUMENT &&
        !info.started);
  auto failed_policy = *profile.compaction;
  failed_policy.summary_tokens = 1;
  profile.compaction = &failed_policy;
  auto failed = create(path, profile, owner);
  seen = {};
  CHECK(generate(failed.get(), inflight, seen, info) == AILO_MODEL_FAILED &&
        seen.bytes.find("event: response.failed") != std::string::npos &&
        seen.bytes.find("event: response.completed") == std::string::npos &&
        seen.bytes.find("event: response.incomplete") == std::string::npos);
  profile.compaction = nullptr;
  profile.max_output_memory_bytes = 1024;
  auto quota = create(path, profile, owner);
  seen = {};
  CHECK(generate(quota.get(), inflight, seen, info) == AILO_OUT_OF_RANGE &&
        seen.bytes.find("event: response.failed") != std::string::npos &&
        seen.bytes.find("event: response.completed") == std::string::npos &&
        seen.bytes.find("event: response.incomplete") == std::string::npos);
  seen = {};
  CHECK(generate(receiver.get(), inflight, seen, info) == AILO_OK);
}
void reasoning_cases(const std::string &base, ailo_openai_config profile,
                     ailo_compactor *owner) {
  const char *thinking =
      "{% for m in messages %}{{m.role}}:{% if m.reasoning_content is defined "
      "%}<think>{{m.reasoning_content}}</think>{% endif %}{{m.content}}|{% "
      "endfor %}{% if add_generation_prompt %}assistant:{% if "
      "enable_thinking %}<think>{% endif %}{% endif %}";
  const std::string path = base + "-auto-compaction-reasoning";
  auto receiver = create(path, profile, owner, thinking);
  const std::string body =
      R"({"input":"Hi","store":false,"stream":true,"max_output_tokens":32,"temperature":0,"text":{"format":{"type":"json_schema","name":"answer","schema":{"const":{}}}},"stream_options":{"include_obfuscation":false}})";
  output seen;
  ailo_api_info info{};
  seen.info = &info;
  CHECK(generate(receiver.get(), body, seen, info) == AILO_OK);
  CHECK(seen.first_reasoning == 1 && seen.reasoning_done == 1 &&
        seen.reasoning_done < info.run.usage.completion_tokens.lo);
  const auto json = terminal(seen.bytes);
  openai_request result(openai_protocol::responses, json.data(), json.size(),
                        "local-model", "output");
  CHECK(result.items.size() == 2 &&
        result.items[0].kind == AILO_ITEM_REASONING &&
        result.items[0].encrypted_content &&
        std::strlen(result.items[0].encrypted_content) > 120 &&
        result.items[0].content_count == 1 &&
        result.items[0].content[0].size == 1 &&
        *static_cast<const char *>(result.items[0].content[0].data) == 'r');
  CHECK(seen.bytes.find("event: response.reasoning_text.delta") <
        seen.bytes.find("event: response.output_item.done"));
  const auto opaque = std::string(result.items[0].encrypted_content);
  auto replay = result.items;
  ailo_content next{AILO_CONTENT_TEXT, "Next", 4, nullptr};
  ailo_item user{};
  user.role = AILO_ROLE_USER;
  user.content = &next;
  user.content_count = 1;
  replay.push_back(user);
  seen = {};
  CHECK(generate(receiver.get(), request(replay, "New policy"), seen, info) ==
        AILO_OK);
  const auto full_prompt = info.run.usage.prompt_tokens.lo;
  replay[0].content = nullptr;
  replay[0].content_count = 0;
  seen = {};
  CHECK(generate(receiver.get(), request(replay, "New policy"), seen, info) ==
            AILO_OK &&
        info.run.usage.prompt_tokens.lo == full_prompt);
  auto plain_replay = result.items;
  plain_replay[0].encrypted_content = nullptr;
  plain_replay.push_back(user);
  seen = {};
  CHECK(generate(receiver.get(), request(plain_replay, "New policy"), seen,
                 info) == AILO_OK &&
        info.run.usage.prompt_tokens.lo == full_prompt);
  receiver = create(path, profile, owner, thinking);
  seen = {};
  CHECK(generate(receiver.get(), request(replay, "New policy"), seen, info) ==
        AILO_OK);
  auto bad = [&](const std::vector<ailo_item> &items) {
    seen = {};
    CHECK(generate(receiver.get(), request(items, nullptr), seen, info) ==
              AILO_INVALID_ARGUMENT &&
          !info.started && seen.bytes.empty());
  };
  auto changed = replay;
  changed[0].id = "rs_changed";
  bad(changed);
  auto corrupt = opaque;
  corrupt[corrupt.size() / 2] = corrupt[corrupt.size() / 2] == 'A' ? 'B' : 'A';
  changed = replay;
  changed[0].encrypted_content = corrupt.c_str();
  bad(changed);
  ailo_content substitution{AILO_CONTENT_TEXT, "different", 9, nullptr};
  changed = replay;
  changed[0].content = &substitution;
  changed[0].content_count = 1;
  bad(changed);
  // Same ID, model, key and namespace, but a different encrypted-item purpose.
  changed = replay;
  changed[0].kind = AILO_ITEM_COMPACTION;
  bad(changed);
  const std::string key(32, 'k'), other_key(32, 'q');
  auto wrong_key = keys(other_key);
  auto other = create(path, profile, wrong_key.get(), thinking);
  seen = {};
  CHECK(generate(other.get(), request(replay, nullptr), seen, info) ==
            AILO_INVALID_ARGUMENT &&
        !info.started);
  auto isolated = profile;
  isolated.namespace_id = "other-tenant";
  other = create(path, isolated, owner, thinking);
  seen = {};
  CHECK(generate(other.get(), request(replay, nullptr), seen, info) ==
            AILO_INVALID_ARGUMENT &&
        !info.started);
  auto rotated = keys(other_key, 0, 1024 * 1024, &key);
  other = create(path, profile, rotated.get(), thinking);
  seen = {};
  CHECK(generate(other.get(), request(replay, nullptr), seen, info) == AILO_OK);
  // A reasoning-only incomplete response can be replayed without inventing
  // visible answer output, including with no plaintext content supplied.
  auto partial = create(base + "-reasoning", profile, owner, thinking);
  const std::string short_body =
      R"({"input":"Hi","store":false,"max_output_tokens":2,"temperature":0})";
  seen = {};
  CHECK(generate(partial.get(), short_body, seen, info) == AILO_OK);
  openai_request unfinished(openai_protocol::responses, seen.bytes.data(),
                            seen.bytes.size(), "local-model", "output");
  CHECK(unfinished.items.size() == 1 &&
        unfinished.items[0].kind == AILO_ITEM_REASONING &&
        unfinished.items[0].encrypted_content);
  auto incomplete = unfinished.items;
  incomplete[0].content = nullptr;
  incomplete[0].content_count = 0;
  incomplete.push_back(user);
  seen = {};
  CHECK(generate(partial.get(), request(incomplete, nullptr), seen, info) ==
        AILO_OK);
  auto keep = request(incomplete, nullptr);
  const auto store = keep.find("\"store\":false");
  CHECK(store != std::string::npos);
  keep.replace(store, std::strlen("\"store\":false"), "\"store\":true");
  seen = {};
  CHECK(generate(partial.get(), keep, seen, info) == AILO_OK && info.stored);
  const auto child =
      std::string(R"({"previous_response_id":")") + info.id +
      R"(","input":"Continue.","store":true,"max_output_tokens":2,"temperature":0})";
  seen = {};
  CHECK(generate(partial.get(), child, seen, info) == AILO_OK && info.stored);
  const std::string child_id = info.id;
  seen = {};
  const std::string query = R"({"order":"asc"})";
  CHECK(ailo_client_response_input_items_list(
            partial.get(), child_id.c_str(), query.data(), query.size(),
            output::send, &seen, &info, &error) == AILO_OK);
  openai_request page(openai_protocol::responses, seen.bytes.data(),
                      seen.bytes.size(), "local-model", "data");
  CHECK(page.items.size() >= 3 &&
        page.items.front().kind == AILO_ITEM_REASONING &&
        page.items[1].role == AILO_ROLE_USER &&
        page.items.back().role == AILO_ROLE_USER);
  for (const auto &item : page.items)
    CHECK(item.kind != AILO_ITEM_MESSAGE || item.role != AILO_ROLE_ASSISTANT ||
          item.content_count != 0);
  seen = {};
  CHECK(generate(receiver.get(), request(incomplete, nullptr), seen, info) ==
            AILO_INVALID_ARGUMENT &&
        !info.started);
  // Encrypted reasoning is the default; legacy include remains accepted.
  auto legacy = body;
  legacy.pop_back();
  legacy += ",\"include\":[\"reasoning.encrypted_content\"]}";
  seen = {};
  CHECK(generate(receiver.get(), legacy, seen, info) == AILO_OK &&
        seen.bytes.find("\"encrypted_content\":\"") != std::string::npos);
}
void import_checkpoint_conversation(const std::string &path,
                                    ailo_openai_config profile,
                                    ailo_compactor *owner,
                                    const ailo_item &checkpoint) {
  std::string work = path + "-conversation.XXXXXX";
  CHECK(mkdtemp(work.data()));
  struct directory {
    const std::string &path;
    ~directory() {
      std::error_code error;
      std::filesystem::remove_all(path, error);
    }
  } cleanup{work};
  std::string store, key;
  const auto use_store = [&](const std::string &name) {
    store = work + "/" + name;
    CHECK(std::filesystem::create_directory(store));
    std::filesystem::permissions(store, std::filesystem::perms::owner_all);
    key = store + "/pouch.key";
    profile.state_directory = store.c_str();
    profile.encryption_key_file = key.c_str();
    return create(path, profile, owner, tool_template);
  };
  auto receiver = use_store("initial");
  const auto encode_token = [](const ailo_item &token) {
    std::string encoded;
    wire_json writer([&](const void *bytes, size_t size) {
      encoded.append(static_cast<const char *>(bytes), size);
    });
    api_canonical_item(writer, token);
    writer.finish();
    return encoded;
  };
  const auto encoded = encode_token(checkpoint);
  {
    auto &self = *static_cast<state *>(receiver->state);
    const auto json = "{\"input\":[" + encoded + "]}";
    openai_request replacement(openai_protocol::responses, json.data(),
                               json.size(), self.id);
    const removed_conversation_items different{
        {"embedded_call", {std::string(64, '0')}}};
    CHECK(api_expand_compaction(self, replacement, true, &different));
    CHECK(std::any_of(replacement.items.begin(), replacement.items.end(),
                      [](const auto &item) {
                        return item.id &&
                               std::strcmp(item.id, "embedded_call") == 0;
                      }));
    openai_request unknown(openai_protocol::responses, json.data(), json.size(),
                           self.id);
    const removed_conversation_items unbound{{"embedded_call", {""}}};
    try {
      api_expand_compaction(self, unknown, true, &unbound);
      CHECK(false);
    } catch (const failure &problem) {
      CHECK(problem.status == AILO_INVALID_ARGUMENT &&
            std::strstr(problem.what(), "comparable fingerprint"));
    }
  }
  output seen;
  ailo_api_info info{};
  const auto import = [&](const char *id) {
    seen = {};
    const auto json = "{\"items\":[" + encoded +
                      R"(,{"type":"function_call_output","call_id":")" + id +
                      R"(","output":"ok"}]})";
    return ailo_client_conversation_create(receiver.get(), json.data(),
                                           json.size(), output::send, &seen,
                                           &info, &error);
  };
  CHECK(import("unknown") == AILO_INVALID_ARGUMENT && !info.stored &&
        !info.started);
  CHECK(import("call_pending") == AILO_OK && info.stored && info.started);
  const std::string id = info.id;
  const char duplicate[] =
      R"({"items":[{"id":"embedded_user","role":"assistant","content":"Duplicate ID."}]})";
  seen = {};
  CHECK(ailo_client_conversation_items_create(
            receiver.get(), id.c_str(), duplicate, sizeof(duplicate) - 1,
            output::send, &seen, &info, &error) == AILO_INVALID_ARGUMENT &&
        !info.stored && !info.started);
  for (const char *json :
       {R"({"items":[{"role":"assistant","content":"The tool returned."}]})",
        R"({"items":[{"role":"user","content":"What happened next?"}]})"}) {
    seen = {};
    CHECK(ailo_client_conversation_items_create(
              receiver.get(), id.c_str(), json, std::strlen(json), output::send,
              &seen, &info, &error) == AILO_OK &&
          info.stored);
  }
  receiver = create(path, profile, owner, tool_template);
  seen = {};
  CHECK(generate(
            receiver.get(),
            "{\"conversation\":\"" + id +
                R"(","input":"Continue.","store":false,"max_output_tokens":2})",
            seen, info) == AILO_OK);

  const auto handle = [&](const char *method, const std::string &target,
                          const std::string &json) {
    seen = {};
    return ailo_client_handle(receiver.get(), method, target.c_str(),
                              json.empty() ? nullptr : json.data(), json.size(),
                              output::send, &seen, &info, &error);
  };
  const auto default_record_limit = profile.max_record_bytes;
  profile.max_record_bytes = 4096;
  receiver = use_store("ordinary-deletions");
  CHECK(handle("POST", "/v1/conversations", "{}") == AILO_OK);
  const auto ordinary_path = std::string("/v1/conversations/") + info.id;
  const auto ordinary_items = ordinary_path + "/items";
  const auto append_notes = [&](const std::string &items) {
    std::vector<std::string> ids;
    for (size_t i = 0; i < 20; ++i) {
      ids.push_back("item_" + std::string(220, 'a') + std::to_string(i));
      CHECK(handle("POST", items,
                   "{\"items\":[{\"id\":\"" + ids.back() +
                       R"(","role":"user","content":"Saved note."}]})") ==
            AILO_OK);
    }
    return ids;
  };
  const auto delete_notes = [&](const std::string &items, const auto &ids) {
    for (const auto &id : ids) {
      CHECK(handle("DELETE", items + "/" + id, {}) == AILO_OK);
      CHECK(handle("GET", items + "/" + id, {}) == AILO_NOT_FOUND);
    }
  };
  const auto ordinary_ids = append_notes(ordinary_items);
  static decltype(ailo_record_repository::query) query;
  static size_t archive_queries;
  auto &repository = static_cast<state *>(receiver->state)->openai->repository;
  query = repository.query;
  archive_queries = 0;
  repository.query = [](void *user, const ailo_conversation_query *request,
                        void **handle, ailo_error *problem) {
    if (request->canonical && !request->item_id)
      ++archive_queries;
    return query(user, request, handle, problem);
  };
  delete_notes(ordinary_items, ordinary_ids);
  CHECK(archive_queries == 0);
  repository.query = query;
  CHECK(handle("GET", ordinary_items, {}) == AILO_OK &&
        storage::parse(seen.bytes, 4096).at("data").elements.empty());

  receiver = use_store("imported-deletion-quota");
  CHECK(
      handle(
          "POST", "/v1/conversations",
          R"({"items":[{"role":"user","content":"Original note."},{"type":"function_call","id":"embedded_call","call_id":"call_pending","name":"lookup","arguments":"{}"}]})") ==
      AILO_OK);
  const auto imported_id = std::string(info.id);
  const auto imported_items = "/v1/conversations/" + imported_id + "/items";
  CHECK(handle("POST", imported_items, "{\"items\":[" + encoded + "]}") ==
        AILO_OK);
  CHECK(handle("DELETE", imported_items + "/embedded_call", {}) == AILO_OK);
  const auto later_ids = append_notes(imported_items);
  receiver = create(path, profile, owner, tool_template, true);
  delete_notes(imported_items, later_ids);
  CHECK(!static_cast<state *>(receiver->state)->model);
  CHECK(handle("GET", imported_items + "/" + checkpoint.id, {}) == AILO_OK);
  CHECK(
      handle(
          "POST", imported_items,
          R"({"items":[{"type":"function_call_output","call_id":"call_pending","output":"stale output"}]})") ==
          AILO_INVALID_ARGUMENT &&
      !info.stored && !info.started && std::strstr(error.message, "orphaned"));
  CHECK(
      handle(
          "POST", "/v1/responses",
          "{\"conversation\":\"" + imported_id +
              R"(","input":"Continue.","store":false,"max_output_tokens":2})") ==
      AILO_OK);

  profile.max_record_bytes = default_record_limit;
  receiver = use_store("superseded");
  CHECK(
      handle(
          "POST", "/v1/conversations",
          R"({"items":[{"role":"user","content":"Old tool."},{"type":"function_call","id":"embedded_call","call_id":"call_pending","name":"lookup","arguments":"{\"old\":true}"},{"type":"function_call_output","id":"old_result","call_id":"call_pending","output":"old result"}]})") ==
      AILO_OK);
  const std::string path_items =
      std::string("/v1/conversations/") + info.id + "/items";
  history standalone_source;
  const auto compact = request(standalone_source.items, nullptr, true);
  CHECK(handle("POST", "/v1/responses/compact", compact) == AILO_OK);
  openai_request standalone(openai_protocol::responses, seen.bytes.data(),
                            seen.bytes.size(), "local-model", "output");
  CHECK(!standalone.items.empty() &&
        standalone.items.front().kind == AILO_ITEM_COMPACTION);
  std::string standalone_append;
  wire_json standalone_json([&](const void *bytes, size_t size) {
    standalone_append.append(static_cast<const char *>(bytes), size);
  });
  standalone_json.object();
  standalone_json.key("items");
  standalone_json.array();
  for (const auto &item : standalone.items)
    api_canonical_item(standalone_json, item);
  standalone_json.end_array();
  standalone_json.end_object();
  standalone_json.finish();
  CHECK(handle("POST", path_items, standalone_append) ==
            AILO_INVALID_ARGUMENT &&
        !info.stored && !info.started);
  CHECK(handle("POST", "/v1/conversations", "{}") == AILO_OK);
  const std::string empty_id = info.id;
  CHECK(handle("POST", "/v1/conversations/" + empty_id + "/items",
               standalone_append) == AILO_OK);
  CHECK(
      handle(
          "POST", "/v1/responses",
          "{\"conversation\":\"" + empty_id +
              R"(","input":"Continue.","store":false,"max_output_tokens":2})") ==
      AILO_OK);
  const auto standalone_path = "/v1/conversations/" + empty_id;
  const auto standalone_items_path = standalone_path + "/items";
  CHECK(handle("GET", standalone_items_path + "?order=asc", {}) == AILO_OK);
  const auto stored = storage::parse(seen.bytes, 128 * 1024);
  const auto delete_id = stored.at("data").elements.at(1).at("id").str();
  CHECK(handle("DELETE", standalone_items_path + "/" + delete_id, {}) ==
        AILO_OK);
  CHECK(handle("GET", standalone_path, {}) == AILO_OK &&
        seen.bytes.find(empty_id) != std::string::npos);
  CHECK(
      handle(
          "POST", "/v1/responses",
          "{\"conversation\":\"" + empty_id +
              R"(","input":"After deletion.","store":false,"max_output_tokens":2})") ==
      AILO_OK);
  auto short_window = standalone.items;
  short_window.erase(short_window.begin() + 1);
  CHECK(handle("POST", "/v1/responses", request(short_window, nullptr)) ==
            AILO_INVALID_ARGUMENT &&
        !info.started);
  CHECK(handle("POST", path_items, "{\"items\":[" + encoded + "]}") == AILO_OK);
  CHECK(handle("GET", path_items + "/old_result", {}) == AILO_OK &&
        seen.bytes.find("old result") != std::string::npos);
  CHECK(handle("DELETE", path_items + "/embedded_call", {}) == AILO_OK);
  CHECK(
      handle(
          "POST", path_items,
          R"({"items":[{"type":"function_call_output","call_id":"call_pending","output":"new result"}]})") ==
      AILO_OK);

  enum class deletion { old_result, replacement, replacement_with_pending };
  for (const auto scenario : {deletion::old_result, deletion::replacement,
                              deletion::replacement_with_pending}) {
    receiver = use_store("checkpoint-tool-deletion-" +
                         std::to_string(static_cast<int>(scenario)));
    const bool delete_result = scenario == deletion::old_result;
    const bool older_pending = scenario == deletion::replacement_with_pending;
    const std::string older_result =
        R"({"id":"older_result","type":"function_call_output","call_id":"call_pending","output":"older tool result"})";
    std::string original =
        R"({"items":[{"role":"user","content":"Use the old tool first."},{"id":"embedded_call","type":"function_call","call_id":"call_pending","name":"lookup","arguments":"{\"old\":true}"})";
    if (!older_pending)
      original += ',' + older_result;
    CHECK(handle("POST", "/v1/conversations", original + "]}") == AILO_OK);
    const std::string conversation = info.id;
    const auto items = "/v1/conversations/" + conversation + "/items";
    std::string replacement_token = encoded;
    if (delete_result) {
      CHECK(handle("DELETE", items + "/embedded_call", {}) == AILO_OK);
      // Exercise replay of a call restored from the checkpoint's output.
      auto &self = *static_cast<state *>(receiver->state);
      const std::string body =
          R"({"input":[{"role":"user","content":"Use the new tool."},{"type":"function_call","id":"embedded_call","call_id":"call_pending","name":"lookup","arguments":"{}"}]})";
      openai_request replacement(openai_protocol::responses, body.data(),
                                 body.size(), self.id);
      const auto window = api_automatic_window(self, {replacement.items[0]}, 0,
                                               {replacement.items[1]}, {});
      ailo_item token{};
      token.kind = AILO_ITEM_COMPACTION;
      token.id = window.id.c_str();
      token.encrypted_content = window.encrypted_content.c_str();
      replacement_token = encode_token(token);
    }
    const std::string newer_result =
        R"({"id":"newer_result","type":"function_call_output","call_id":"call_pending","output":"newer tool result"})";
    if (older_pending) {
      CHECK(handle("POST", "/v1/responses",
                   "{\"conversation\":\"" + conversation + "\",\"input\":[" +
                       replacement_token + ',' + newer_result +
                       R"(],"store":true,"max_output_tokens":2})") == AILO_OK);
    } else {
      CHECK(handle("POST", items, "{\"items\":[" + replacement_token + "]}") ==
            AILO_OK);
      CHECK(handle("POST", items, "{\"items\":[" + newer_result + "]}") ==
            AILO_OK);
    }
    CHECK(handle("DELETE",
                 items + "/" + (delete_result ? "older_result" : checkpoint.id),
                 {}) == AILO_OK);
    receiver = create(path, profile, owner, tool_template);
    CHECK(handle("GET", items + "/newer_result", {}) == AILO_OK);
    if (older_pending)
      CHECK(handle("POST", items, "{\"items\":[" + older_result + "]}") ==
            AILO_OK);
    CHECK(
        handle(
            "POST", "/v1/responses",
            "{\"conversation\":\"" + conversation +
                R"(","input":"Continue.","store":true,"max_output_tokens":2})") ==
        AILO_OK);
    const auto response = std::string("/v1/responses/") + info.id;
    CHECK(handle("GET", response + "/input_items?limit=100", {}) == AILO_OK);
    CHECK((seen.bytes.find("newer_result") != std::string::npos) ==
          delete_result);
    CHECK((seen.bytes.find("older_result") != std::string::npos) ==
          !delete_result);
  }

  receiver = use_store("delete-result-copied-in-checkpoint");
  const std::string copied_rows =
      R"([{"id":"copy_note","role":"user","content":"Use the tool."},{"type":"function_call","id":"copy_call","call_id":"copy_pending","name":"lookup","arguments":"{}"},{"type":"function_call_output","id":"copy_result","call_id":"copy_pending","output":"old output"}])";
  CHECK(handle("POST", "/v1/conversations",
               "{\"items\":" + copied_rows + "}") == AILO_OK);
  const std::string copied_id = info.id;
  const auto copied_items = "/v1/conversations/" + copied_id + "/items";
  const auto encode_replacement = [&](const std::string &rows,
                                      const std::string &id) {
    auto &self = *static_cast<state *>(receiver->state);
    const auto request = "{\"input\":" + rows + "}";
    openai_request replacement(openai_protocol::responses, request.data(),
                               request.size(), self.id);
    const auto window =
        api_automatic_window(self, replacement.items, 0, {}, id);
    ailo_item token{};
    token.kind = AILO_ITEM_COMPACTION;
    token.id = window.id.c_str();
    token.encrypted_content = window.encrypted_content.c_str();
    return "{\"items\":[" + encode_token(token) + "]}";
  };
  CHECK(handle("POST", copied_items, encode_replacement(copied_rows, {})) ==
        AILO_OK);
  CHECK(handle("DELETE", copied_items + "/copy_result", {}) == AILO_OK);
  receiver = create(path, profile, owner, tool_template);
  CHECK(handle("GET", copied_items + "/copy_call", {}) == AILO_OK);
  CHECK(
      handle(
          "POST", "/v1/responses",
          "{\"conversation\":\"" + copied_id +
              R"(","input":"Continue.","store":false,"max_output_tokens":2})") ==
      AILO_OK);
  {
    receiver = use_store("recompact-deleted-result");
    CHECK(handle("POST", "/v1/conversations", "{}") == AILO_OK);
    const std::string conversation = info.id;
    const auto items = "/v1/conversations/" + conversation + "/items";
    CHECK(
        handle(
            "POST", items,
            encode_replacement(
                R"([{"id":"pending_note","role":"user","content":"Use the tool."},{"type":"function_call","id":"pending_call","call_id":"copied_pending","name":"lookup","arguments":"{}"}])",
                {})) == AILO_OK);
    CHECK(
        handle(
            "POST", items,
            R"({"items":[{"type":"function_call_output","id":"durable_result","call_id":"copied_pending","output":"remove this result"}]})") ==
        AILO_OK);
    CHECK(
        handle(
            "POST", "/v1/responses",
            "{\"conversation\":\"" + conversation +
                R"(","input":[{"type":"compaction_trigger"}],"store":false})") ==
            AILO_OK &&
        info.run.usage.compaction_passes == 0);
    openai_request replacement(openai_protocol::responses, seen.bytes.data(),
                               seen.bytes.size(), "local-model", "output");
    CHECK(replacement.items.size() == 1 &&
          replacement.items.front().kind == AILO_ITEM_COMPACTION);
    const auto &token = replacement.items.front();
    CHECK(handle("DELETE", items + "/" + token.id, {}) == AILO_OK);
    CHECK(handle("POST", items, "{\"items\":[" + encode_token(token) + "]}") ==
          AILO_OK);
    CHECK(handle("DELETE", items + "/durable_result", {}) == AILO_OK);
    receiver = create(path, profile, owner, tool_template);
    CHECK(handle("GET", items + "/durable_result", {}) == AILO_NOT_FOUND);
    CHECK(handle("POST", items,
                 R"({"items":[{"role":"user","content":"Continue."}]})") ==
          AILO_OK);
  }
  {
    receiver = use_store("standalone-reuse-anonymous-call");
    history source;
    ailo_item call{};
    call.role = AILO_ROLE_ASSISTANT;
    call.kind = AILO_ITEM_FUNCTION_CALL;
    call.call_id = "reused_pending";
    call.name = "lookup";
    call.arguments = "{}";
    source.items.push_back(call);
    CHECK(handle("POST", "/v1/responses/compact",
                 request(source.items, nullptr, true)) == AILO_OK);
    openai_request standalone(openai_protocol::responses, seen.bytes.data(),
                              seen.bytes.size(), "local-model", "output");
    CHECK(!standalone.items.empty() &&
          standalone.items.back().kind == AILO_ITEM_FUNCTION_CALL &&
          !standalone.items.back().id);
    std::string initial = "{\"items\":[";
    for (const auto &row : standalone.items) {
      if (initial.back() != '[')
        initial += ',';
      initial += encode_token(row);
    }
    initial += "]}";
    CHECK(handle("POST", "/v1/conversations", initial) == AILO_OK);
    const auto items = std::string("/v1/conversations/") + info.id + "/items";
    CHECK(handle("GET", items + "?order=asc", {}) == AILO_OK);
    const auto page = storage::parse(seen.bytes, 128 * 1024);
    const auto assigned = page.at("data").elements.back().at("id").str();
    CHECK(handle("DELETE", items + "/" + assigned, {}) == AILO_OK);
    call.id = assigned.c_str();
    CHECK(handle("POST", items, "{\"items\":[" + encode_token(call) + "]}") ==
          AILO_OK);
    receiver = create(path, profile, owner, tool_template);
    CHECK(
        handle(
            "POST", items,
            R"({"items":[{"type":"function_call_output","id":"new_result","call_id":"reused_pending","output":"new result"}]})") ==
        AILO_OK);
    CHECK(handle("GET", items + "/new_result", {}) == AILO_OK);
  }
  {
    receiver = use_store("delete-result-before-checkpoint");
    CHECK(handle("POST", "/v1/conversations",
                 "{\"items\":" + copied_rows + "}") == AILO_OK);
    const std::string deletion_first_id = info.id;
    const auto deletion_first_items =
        "/v1/conversations/" + deletion_first_id + "/items";
    CHECK(handle("DELETE", deletion_first_items + "/copy_result", {}) ==
          AILO_OK);
    auto &self = *static_cast<state *>(receiver->state);
    identify_cache(self, true);
    const auto bound = "{\"input\":" + copied_rows + "}";
    openai_request retained(openai_protocol::responses, bound.data(),
                            bound.size(), self.id);
    compaction_payload copied_summary;
    copied_summary.summary =
        R"({"facts":[{"source":0,"kind":"message","role":"user","id":"","call_id":"","name":"","category":"finding","text":"Earlier topic."}]})";
    copied_summary.cut = 0;
    copied_summary.source_items = retained.items.size() + 1;
    copied_summary.removed_items = 1;
    for (const auto &row : retained.items)
      copied_summary.retained.push_back(fingerprint(row));
    const auto copied_native =
        self.compactor->seal(copied_summary, self.conversation_identity);
    ailo_item copied_summary_item{};
    copied_summary_item.kind = AILO_ITEM_COMPACTION;
    copied_summary_item.id = copied_native.id.c_str();
    copied_summary_item.encrypted_content =
        copied_native.encrypted_content.c_str();
    retained.items.insert(retained.items.begin(), copied_summary_item);
    const auto signed_copy =
        api_automatic_window(self, retained.items, 0, {}, {});
    copied_summary_item.id = signed_copy.id.c_str();
    copied_summary_item.encrypted_content =
        signed_copy.encrypted_content.c_str();
    CHECK(handle("POST", deletion_first_items,
                 "{\"items\":[" + encode_token(copied_summary_item) + "]}") ==
          AILO_OK);
    CHECK(
        handle(
            "POST", "/v1/responses",
            "{\"conversation\":\"" + deletion_first_id +
                R"(","input":"Continue.","store":false,"max_output_tokens":2})") ==
        AILO_OK);
  }
  profile.max_record_bytes = 4096;
  receiver = use_store("replacement-bookkeeping-budget");
  CHECK(handle("POST", "/v1/conversations", "{}") == AILO_OK);
  const auto budget_items =
      std::string("/v1/conversations/") + info.id + "/items";
  for (int i = 0; i < 28; ++i) {
    const auto long_id = "cmp_" + std::string(175, 'a') + std::to_string(i);
    CHECK(handle("POST", budget_items,
                 encode_replacement(R"([{"role":"user","content":"Next."}])",
                                    long_id)) == AILO_OK);
  }
  profile.max_record_bytes = default_record_limit;

  receiver = use_store("standalone-reimport");
  CHECK(handle("POST", "/v1/conversations", standalone_append) == AILO_OK);
  const std::string reimport_id = info.id;
  const auto reimport_items = "/v1/conversations/" + reimport_id + "/items";
  CHECK(handle("GET", reimport_items + "?order=asc", {}) == AILO_OK &&
        seen.bytes.find(R"("text":"current")") != std::string::npos);
  const auto archived_rows = storage::parse(seen.bytes, 128 * 1024);
  const auto last_id = archived_rows.at("data").elements.back().at("id").str();
  CHECK(
      handle(
          "POST", "/v1/responses",
          "{\"conversation\":\"" + reimport_id +
              R"(","input":[{"type":"compaction_trigger"}],"store":false})") ==
      AILO_OK);
  openai_request saved_window(openai_protocol::responses, seen.bytes.data(),
                              seen.bytes.size(), "local-model", "output");
  CHECK(saved_window.items.size() == 1 &&
        saved_window.items.front().kind == AILO_ITEM_COMPACTION);
  const auto control_path =
      reimport_items + "/" + saved_window.items.front().id;
  const auto automatic_append =
      "{\"items\":[" + encode_token(saved_window.items.front()) + "]}";
  CHECK(handle("DELETE", control_path, {}) == AILO_OK);
  for (const char *text : {"After control deletion.", "Continue."}) {
    CHECK(handle("POST", "/v1/responses",
                 "{\"conversation\":\"" + reimport_id + "\",\"input\":\"" +
                     text + R"(","store":true,"max_output_tokens":2})") ==
          AILO_OK);
  }
  const auto after_control = std::string("/v1/responses/") + info.id;
  CHECK(handle("GET", after_control + "/input_items?limit=100", {}) ==
            AILO_OK &&
        seen.bytes.find(R"("type":"compaction")") != std::string::npos);
  CHECK(handle("POST", reimport_items, automatic_append) == AILO_OK);
  CHECK(handle("DELETE", reimport_items + "/" + last_id, {}) == AILO_OK);
  for (const char *text : {"Continue.", "Continue again."}) {
    CHECK(handle("POST", "/v1/responses",
                 "{\"conversation\":\"" + reimport_id + "\",\"input\":\"" +
                     text + R"(","store":true,"max_output_tokens":2})") ==
          AILO_OK);
  }
  const auto reimport_response = std::string("/v1/responses/") + info.id;
  CHECK(handle("GET", reimport_response + "/input_items?limit=100", {}) ==
            AILO_OK &&
        seen.bytes.find(last_id) == std::string::npos &&
        seen.bytes.find(R"("text":"current")") == std::string::npos);

  receiver = use_store("wire-only-native-checkpoint");
  history native_source;
  native_source.items.front().id = "original_long_item";
  std::string wire_only_source;
  wire_json wire_only_json([&](const void *bytes, size_t size) {
    wire_only_source.append(static_cast<const char *>(bytes), size);
  });
  wire_only_json.object();
  wire_only_json.key("items");
  wire_only_json.array();
  for (const auto &row : native_source.items)
    api_canonical_item(wire_only_json, row);
  wire_only_json.value(
      R"({"id":"wire_only","type":"function_call","status":"incomplete","call_id":"abandoned","name":"lookup","arguments":"{"})");
  wire_only_json.end_array();
  wire_only_json.end_object();
  wire_only_json.finish();
  CHECK(handle("POST", "/v1/conversations", wire_only_source) == AILO_OK);
  const std::string native_id = info.id;
  const auto wire_only_item =
      "/v1/conversations/" + native_id + "/items/wire_only";
  const auto native_request = "{\"conversation\":\"" + native_id + "\",";
  CHECK(
      handle("POST", "/v1/responses",
             native_request +
                 R"("input":[{"type":"compaction_trigger"}],"store":false})") ==
          AILO_OK &&
      info.run.usage.compaction_passes > 0);
  for (bool remove : {false, true}) {
    if (remove) {
      CHECK(handle("DELETE", wire_only_item, {}) == AILO_OK);
      CHECK(handle("GET", wire_only_item, {}) == AILO_NOT_FOUND);
    }
    CHECK(
        handle(
            "POST", "/v1/responses",
            native_request +
                R"("input":"Continue.","store":true,"max_output_tokens":2})") ==
        AILO_OK);
    const auto response = std::string("/v1/responses/") + info.id;
    CHECK(handle("GET", response + "/input_items?limit=100", {}) == AILO_OK &&
          seen.bytes.find(R"("type":"compaction")") != std::string::npos &&
          seen.bytes.find("original_long_item") == std::string::npos);
  }

  receiver = use_store("ordinary-tool-deletion");
  CHECK(
      handle(
          "POST", "/v1/conversations",
          R"({"items":[{"role":"user","content":"Use the tool."},{"id":"plain_call","type":"function_call","call_id":"call_plain","name":"lookup","arguments":"{}"},{"id":"plain_result","type":"function_call_output","call_id":"call_plain","output":"archived result"}]})") ==
      AILO_OK);
  const std::string ordinary_tool_id = info.id;
  const auto ordinary_tool_items =
      "/v1/conversations/" + ordinary_tool_id + "/items";
  CHECK(handle("DELETE", ordinary_tool_items + "/plain_call", {}) == AILO_OK);
  CHECK(handle("GET", ordinary_tool_items + "/plain_result", {}) == AILO_OK);
  CHECK(
      handle(
          "POST", ordinary_tool_items,
          R"({"items":[{"type":"function_call_output","call_id":"call_plain","output":"stale output"}]})") ==
          AILO_INVALID_ARGUMENT &&
      !info.stored && !info.started && std::strstr(error.message, "orphaned"));
  CHECK(handle("POST", ordinary_tool_items,
               R"({"items":[{"role":"user","content":"Another note."}]})") ==
        AILO_OK);
  CHECK(
      handle(
          "POST", "/v1/responses",
          "{\"conversation\":\"" + ordinary_tool_id +
              R"(","input":"Continue.","store":true,"max_output_tokens":2})") ==
      AILO_OK);
  const auto ordinary_response = std::string("/v1/responses/") + info.id;
  CHECK(handle("GET", ordinary_response + "/input_items", {}) == AILO_OK &&
        seen.bytes.find("plain_result") == std::string::npos &&
        seen.bytes.find("Another note.") != std::string::npos);
  CHECK(handle("DELETE", ordinary_tool_items + "/plain_result", {}) == AILO_OK);
  receiver = create(path, profile, owner, tool_template);
  CHECK(
      handle(
          "POST", ordinary_tool_items,
          R"({"items":[{"id":"plain_call","type":"function_call","call_id":"call_plain","name":"lookup","arguments":"{}"},{"id":"plain_result","type":"function_call_output","call_id":"call_plain","output":"new result"}]})") ==
      AILO_OK);
  CHECK(handle("GET", ordinary_tool_items + "/plain_result", {}) == AILO_OK &&
        seen.bytes.find("new result") != std::string::npos);
  CHECK(handle("DELETE", ordinary_tool_items + "/plain_call", {}) == AILO_OK);
  CHECK(
      handle(
          "POST", ordinary_tool_items,
          R"({"items":[{"id":"plain_call","type":"function_call","call_id":"call_plain","name":"lookup","arguments":"{}"}]})") ==
      AILO_OK);
  CHECK(handle("DELETE", ordinary_tool_items + "/plain_result", {}) == AILO_OK);
  CHECK(handle("POST", ordinary_tool_items,
               R"({"items":[{"role":"user","content":"Continue."}]})") ==
            AILO_INVALID_ARGUMENT &&
        !info.stored && !info.started);
  CHECK(
      handle(
          "POST", ordinary_tool_items,
          R"({"items":[{"id":"plain_result","type":"function_call_output","call_id":"call_plain","output":"newer result"}]})") ==
      AILO_OK);

  CHECK(
      handle(
          "POST", "/v1/conversations",
          R"({"items":[{"role":"user","content":"Use the tool."},{"id":"kept_call","type":"function_call","call_id":"call_kept","name":"lookup","arguments":"{}"}]})") ==
      AILO_OK);
  const std::string removed_result_id = info.id;
  const auto deleted_result_items =
      "/v1/conversations/" + removed_result_id + "/items";
  CHECK(handle("POST", deleted_result_items,
               R"({"items":[{"role":"user","content":"Continue."}]})") ==
            AILO_INVALID_ARGUMENT &&
        !info.stored && !info.started);
  CHECK(
      handle(
          "POST", deleted_result_items,
          R"({"items":[{"id":"deleted_result","type":"function_call_output","call_id":"call_kept","output":"erase this"}]})") ==
      AILO_OK);
  CHECK(handle("DELETE", deleted_result_items + "/deleted_result", {}) ==
        AILO_OK);
  CHECK(handle("GET", deleted_result_items + "/kept_call", {}) == AILO_OK);
  receiver = create(path, profile, owner, tool_template);
  CHECK(handle("POST", deleted_result_items,
               R"({"items":[{"role":"user","content":"Continue."}]})") ==
        AILO_OK);
  CHECK(
      handle(
          "POST", "/v1/responses",
          "{\"conversation\":\"" + removed_result_id +
              R"(","input":"Continue again.","store":true,"max_output_tokens":2})") ==
      AILO_OK);
  const auto after_result_delete = std::string("/v1/responses/") + info.id;
  CHECK(handle("GET", after_result_delete + "/input_items", {}) == AILO_OK &&
        seen.bytes.find("kept_call") == std::string::npos &&
        seen.bytes.find("erase this") == std::string::npos);

  receiver = use_store("summary-after-result-deletion");
  CHECK(
      handle(
          "POST", "/v1/conversations",
          R"({"items":[{"role":"user","content":"Use the tool."},{"id":"summary_call","type":"function_call","call_id":"call_summary","name":"lookup","arguments":"{}"},{"id":"summary_result","type":"function_call_output","call_id":"call_summary","output":"discard this"}]})") ==
      AILO_OK);
  const std::string summary_conversation = info.id;
  CHECK(handle("DELETE",
               "/v1/conversations/" + summary_conversation +
                   "/items/summary_result",
               {}) == AILO_OK);
  history summary_history;
  auto summary_request = request(summary_history.items, nullptr, true);
  summary_request.resize(summary_request.size() - 2);
  summary_request += R"(,{"type":"compaction_trigger"}],"conversation":")" +
                     summary_conversation + R"(","store":true})";
  CHECK(handle("POST", "/v1/responses", summary_request) == AILO_OK &&
        info.run.usage.compaction_passes > 0);
  const std::string summary_response = info.id;
  const auto replay_tokens = [&](const char *name, const std::string &value) {
    CHECK(
        handle(
            "POST", "/v1/responses",
            "{\"" + std::string(name) + "\":\"" + value +
                R"(","input":"Continue","store":false,"max_output_tokens":2,"temperature":0})") ==
        AILO_OK);
    return info.run.usage.prompt_tokens.lo;
  };
  const auto saved_tokens =
      replay_tokens("previous_response_id", summary_response);
  CHECK(saved_tokens > 0 &&
        replay_tokens("conversation", summary_conversation) == saved_tokens);

  receiver = use_store("last-imported-checkpoint");
  CHECK(
      handle(
          "POST", "/v1/conversations",
          "{\"items\":[" + encoded +
              R"(,{"id":"obsolete_output","type":"function_call_output","call_id":"call_pending","output":"old result"}]})") ==
      AILO_OK);
  const auto last_checkpoint_items =
      std::string("/v1/conversations/") + info.id + "/items";
  CHECK(handle("DELETE", last_checkpoint_items + "/obsolete_output", {}) ==
        AILO_OK);
  CHECK(handle("DELETE", last_checkpoint_items + "/" + checkpoint.id, {}) ==
        AILO_OK);
  receiver = create(path, profile, owner, tool_template);
  CHECK(handle("GET", last_checkpoint_items, {}) == AILO_OK &&
        seen.bytes.find(R"("data":[])") != std::string::npos);
  CHECK(
      handle(
          "POST", last_checkpoint_items,
          R"({"items":[{"id":"embedded_user","role":"user","content":"Use another tool."},{"id":"embedded_call","type":"function_call","call_id":"call_pending","name":"lookup","arguments":"{}"}]})") ==
      AILO_OK);

  receiver = use_store("standalone-orphan");
  auto &standalone_state = *static_cast<state *>(receiver->state);
  identify_cache(standalone_state, true);
  const std::string bound_rows =
      R"({"input":[{"role":"user","content":"Use the tool."},{"type":"function_call","id":"bound_call","call_id":"call_bound","name":"lookup","arguments":"{}"},{"type":"function_call_output","id":"bound_result","call_id":"call_bound","output":"bound archive result"}]})";
  openai_request bound(openai_protocol::responses, bound_rows.data(),
                       bound_rows.size(), standalone_state.id);
  compaction_payload payload;
  payload.summary =
      R"({"facts":[{"source":0,"kind":"message","role":"user","id":"","call_id":"","name":"","category":"finding","text":"Earlier note."}]})";
  payload.cut = 0;
  payload.source_items = bound.items.size() + 1;
  payload.removed_items = 1;
  for (const auto &row : bound.items)
    payload.retained.push_back(fingerprint(row));
  const auto native = standalone_state.compactor->seal(
      payload, standalone_state.conversation_identity);
  ailo_item native_token{};
  native_token.kind = AILO_ITEM_COMPACTION;
  native_token.id = native.id.c_str();
  native_token.encrypted_content = native.encrypted_content.c_str();
  bound.items.insert(bound.items.begin(), native_token);
  const auto portable = api_compacted_window(standalone_state, bound.items, 0);
  std::string import_rows = "{\"items\":[";
  const auto views = portable.views();
  for (size_t i = 0; i < views.size(); ++i) {
    if (i)
      import_rows += ',';
    import_rows += encode_token(views[i]);
  }
  CHECK(handle("POST", "/v1/conversations", import_rows + "]}") == AILO_OK);
  const std::string bound_id = info.id;
  const auto bound_items = "/v1/conversations/" + bound_id + "/items";
  CHECK(handle("DELETE", bound_items + "/bound_call", {}) == AILO_OK);
  CHECK(handle("GET", bound_items + "/bound_result", {}) == AILO_OK);
  CHECK(
      handle(
          "POST", "/v1/responses",
          "{\"conversation\":\"" + bound_id +
              R"(","input":"Continue.","store":true,"max_output_tokens":2})") ==
      AILO_OK);
  const auto bound_response = std::string("/v1/responses/") + info.id;
  CHECK(handle("GET", bound_response + "/input_items", {}) == AILO_OK &&
        seen.bytes.find("bound_result") == std::string::npos);

  receiver = use_store("removed");
  CHECK(
      handle(
          "POST", "/v1/conversations",
          R"({"items":[{"id":"archive_anchor","role":"user","content":"Archived branch."},{"type":"function_call","id":"embedded_call","call_id":"call_pending","name":"lookup","arguments":"{}"}]})") ==
      AILO_OK);
  const std::string removed_id = info.id;
  const auto removed_path = "/v1/conversations/" + removed_id;
  const auto removed_items = removed_path + "/items";
  CHECK(handle("POST", removed_items, "{\"items\":[" + encoded + "]}") ==
        AILO_OK);
  CHECK(
      handle(
          "POST", removed_items,
          R"({"items":[{"id":"archived_output","type":"function_call_output","call_id":"call_pending","output":"archived result"}]})") ==
      AILO_OK);
  CHECK(handle("DELETE", removed_items + "/embedded_call", {}) == AILO_OK);
  CHECK(handle("GET", removed_items + "/embedded_call", {}) == AILO_NOT_FOUND);
  CHECK(handle("GET", removed_items + "/archived_output", {}) == AILO_OK &&
        seen.bytes.find("archived result") != std::string::npos);
  receiver = create(path, profile, owner, tool_template);
  CHECK(handle("POST", removed_path,
               R"({"metadata":{"round":"after-delete"}})") == AILO_OK);
  const auto reject_removed_result = [&] {
    CHECK(
        handle(
            "POST", removed_items,
            R"({"items":[{"type":"function_call_output","call_id":"call_pending","output":"stale"}]})") ==
            AILO_INVALID_ARGUMENT &&
        !info.stored && !info.started);
  };
  reject_removed_result();
  CHECK(
      handle(
          "POST", removed_items,
          R"({"items":[{"type":"function_call","id":"embedded_call","call_id":"call_new","name":"lookup","arguments":"{}"}]})") ==
      AILO_OK);
  CHECK(handle("GET", removed_items + "/embedded_call", {}) == AILO_OK &&
        seen.bytes.find("call_new") != std::string::npos);
  const std::string new_window =
      R"({"input":[{"role":"user","content":"Use the new call."},{"type":"function_call","id":"embedded_call","call_id":"call_new","name":"lookup","arguments":"{}"}]})";
  auto &self = *static_cast<state *>(receiver->state);
  openai_request new_input(openai_protocol::responses, new_window.data(),
                           new_window.size(), self.id);
  const auto newer = api_automatic_window(self, new_input.items, 0, {}, {});
  ailo_item new_token{};
  new_token.kind = AILO_ITEM_COMPACTION;
  new_token.id = newer.id.c_str();
  new_token.encrypted_content = newer.encrypted_content.c_str();
  CHECK(handle("POST", removed_items,
               "{\"items\":[" + encode_token(new_token) + "]}") == AILO_OK);
  CHECK(handle("DELETE", removed_items + "/embedded_call", {}) == AILO_OK);
  receiver = create(path, profile, owner, tool_template);
  CHECK(handle("GET", removed_items + "/embedded_call", {}) == AILO_NOT_FOUND);
  CHECK(
      handle(
          "POST", removed_items,
          R"({"items":[{"type":"function_call_output","call_id":"call_new","output":"stale newer result"}]})") ==
          AILO_INVALID_ARGUMENT &&
      !info.stored && !info.started && std::strstr(error.message, "orphaned"));
  CHECK(handle("DELETE", removed_items + "/" + newer.id, {}) == AILO_OK);
  reject_removed_result();
  for (const char *text : {"Continue.", "Continue again."}) {
    CHECK(handle("POST", "/v1/responses",
                 "{\"conversation\":\"" + removed_id + "\",\"input\":\"" +
                     text + R"(","store":true,"max_output_tokens":2})") ==
          AILO_OK);
    const auto response = std::string("/v1/responses/") + info.id;
    CHECK(handle("GET", response + "/input_items", {}) == AILO_OK &&
          seen.bytes.find("embedded_call") == std::string::npos &&
          seen.bytes.find("archived_output") == std::string::npos);
    if (std::strcmp(text, "Continue.") == 0) {
      CHECK(seen.bytes.find(R"("type":"compaction")") != std::string::npos &&
            seen.bytes.find("embedded_user") == std::string::npos);
    } else
      CHECK(seen.bytes.find("embedded_user") != std::string::npos);
  }
  CHECK(handle("DELETE", removed_items + "/archive_anchor", {}) == AILO_OK);
  reject_removed_result();

  receiver = use_store("removed-suffix");
  CHECK(import("call_pending") == AILO_OK);
  const std::string suffix_id = info.id;
  const auto suffix_items = "/v1/conversations/" + suffix_id + "/items";
  CHECK(
      handle(
          "POST", suffix_items,
          R"({"items":[{"id":"suffix_call","type":"function_call","call_id":"call_suffix","name":"lookup","arguments":"{}"},{"id":"suffix_result","type":"function_call_output","call_id":"call_suffix","output":"removed call's result"}]})") ==
      AILO_OK);
  CHECK(handle("DELETE", suffix_items + "/suffix_call", {}) == AILO_OK);
  CHECK(handle("GET", suffix_items + "/suffix_result", {}) == AILO_OK);
  CHECK(
      handle(
          "POST", suffix_items,
          R"({"items":[{"type":"function_call_output","call_id":"call_suffix","output":"stale result"}]})") ==
          AILO_INVALID_ARGUMENT &&
      !info.stored && !info.started);
  for (const char *text : {"Continue.", "Continue again."}) {
    CHECK(handle("POST", "/v1/responses",
                 "{\"conversation\":\"" + suffix_id + "\",\"input\":\"" + text +
                     R"(","store":true,"max_output_tokens":2})") == AILO_OK);
    const auto response = std::string("/v1/responses/") + info.id;
    CHECK(handle("GET", response + "/input_items", {}) == AILO_OK &&
          seen.bytes.find("call_pending") != std::string::npos &&
          seen.bytes.find("suffix_result") == std::string::npos);
  }

  receiver = use_store("large");
  CHECK(
      handle(
          "POST", "/v1/conversations",
          R"({"items":[{"id":"old_anchor","role":"user","content":"Archived note"}]})") ==
      AILO_OK);
  const std::string large_id = info.id;
  const auto large_items = "/v1/conversations/" + large_id + "/items";
  std::string rows = R"({"items":[{"role":"user","content":"Archived note"})";
  for (size_t i = 1; i < 20; ++i)
    rows += R"(,{"role":"user","content":"Archived note"})";
  rows += "]}";
  for (size_t i = 0; i < 4100; i += 20)
    CHECK(handle("POST", large_items, rows) == AILO_OK);
  const auto respond = "{\"conversation\":\"" + large_id + "\",";
  CHECK(
      handle(
          "POST", "/v1/responses",
          respond + "\"input\":[" + encoded +
              R"(,{"id":"replacement_result","type":"function_call_output","call_id":"call_pending","output":"ok"}],"store":true,"max_output_tokens":2})") ==
      AILO_OK);
  const std::string response_id = info.id;
  CHECK(handle("GET", "/v1/responses/" + response_id + "/input_items", {}) ==
            AILO_OK &&
        seen.bytes.find(checkpoint.id) != std::string::npos &&
        seen.bytes.find("replacement_result") != std::string::npos &&
        seen.bytes.find("old_anchor") == std::string::npos);
  CHECK(handle("GET", large_items + "/old_anchor", {}) == AILO_OK &&
        seen.bytes.find("Archived note") != std::string::npos);
  CHECK(handle("DELETE", large_items + "/old_anchor", {}) == AILO_OK);
  CHECK(
      handle(
          "POST", "/v1/responses",
          respond +
              R"("input":"Continue after deletion.","store":false,"max_output_tokens":2})") ==
      AILO_OK);
  CHECK(handle("DELETE", large_items + "/replacement_result", {}) == AILO_OK);
  CHECK(
      handle(
          "POST", "/v1/responses",
          R"({"input":[{"role":"user","content":"New context."},{"type":"compaction_trigger"}],"store":false})") ==
      AILO_OK);
  openai_request replacement(openai_protocol::responses, seen.bytes.data(),
                             seen.bytes.size(), "local-model", "output");
  CHECK(replacement.items.size() == 1 &&
        replacement.items[0].kind == AILO_ITEM_COMPACTION);
  std::string appended = "{\"items\":[";
  wire_json json([&](const void *bytes, size_t size) {
    appended.append(static_cast<const char *>(bytes), size);
  });
  api_canonical_item(json, replacement.items[0]);
  json.finish();
  appended += "]}";
  CHECK(handle("POST", large_items, appended) == AILO_OK);
  CHECK(handle("POST", large_items,
               R"({"items":[{"role":"user","content":"Next turn"}]})") ==
        AILO_OK);
  CHECK(
      handle(
          "POST", "/v1/responses",
          respond +
              R"("input":"Continue.","store":false,"max_output_tokens":2})") ==
      AILO_OK);
}
void triggered_cases(const std::string &path, ailo_openai_config profile,
                     ailo_compactor *owner) {
  auto receiver = create(path, profile, owner);
  const auto body = [](const std::vector<ailo_item> &items) {
    auto json = request(items, "Only the triggered request");
    const auto end = json.find("],\"instructions\":");
    CHECK(end != std::string::npos);
    json.insert(end, ",{\"type\":\"compaction_trigger\",\"id\":null}");
    return json;
  };
  history source;
  output seen;
  ailo_api_info info{};
  auto pending = std::string(
      R"({"model":"local-model","input":[{"id":"embedded_user","role":"user","content":"Use the tool."},{"type":"function_call","id":"embedded_call","call_id":"call_pending","name":"lookup","arguments":"{}"}]})");
  auto pending_client = create(path, profile, owner, tool_template);
  CHECK(pending_client->response_compact(pending_client.get(), pending.data(),
                                         pending.size(), output::send, &seen,
                                         &info, &error) == AILO_OK &&
        !info.run.usage.compaction_passes &&
        seen.bytes.find("\"call_id\":\"call_pending\"") != std::string::npos);
  pending.resize(pending.size() - 2);
  pending +=
      R"(,{"type":"compaction_trigger"}],"stream":true,"store":false,"stream_options":{"include_obfuscation":false}})";
  seen = {};
  CHECK(generate(pending_client.get(), pending, seen, info) == AILO_OK &&
        !info.run.usage.compaction_passes &&
        seen.bytes.find("event: response.completed") != std::string::npos);
  const auto pending_result = terminal(seen.bytes);
  openai_request pending_checkpoint(
      openai_protocol::responses, pending_result.data(), pending_result.size(),
      "local-model", "output");
  CHECK(pending_checkpoint.items.size() == 1 &&
        pending_checkpoint.items[0].kind == AILO_ITEM_COMPACTION);
  import_checkpoint_conversation(path, profile, owner,
                                 pending_checkpoint.items[0]);
  seen = {};
  seen.info = &info;
  CHECK(generate(receiver.get(), body(source.items), seen, info) == AILO_OK);
  CHECK(info.run.usage.compaction_passes == 1 && seen.control_at == 0 &&
        seen.first_delta == SIZE_MAX && !info.stored);
  const auto result = terminal(seen.bytes);
  const auto &usage = info.run.usage;
  unsigned long input_tokens = 0, output_tokens = 0;
  CHECK(ailo_u64_to_ulong(usage.compaction_prompt_tokens, &input_tokens,
                          &error) == AILO_OK &&
        input_tokens > 0);
  CHECK(ailo_u64_to_ulong(usage.compaction_completion_tokens, &output_tokens,
                          &error) == AILO_OK &&
        output_tokens > 0);
  CHECK(usage.prompt_tokens.hi == 0 && usage.prompt_tokens.lo == 0 &&
        usage.completion_tokens.hi == 0 && usage.completion_tokens.lo == 0);
  CHECK(
      result.find(
          "\"usage\":{\"input_tokens\":" + std::to_string(input_tokens) +
          ",\"output_tokens\":" + std::to_string(output_tokens) +
          ",\"total_tokens\":" + std::to_string(input_tokens + output_tokens) +
          ",") != std::string::npos);
  openai_request compacted(openai_protocol::responses, result.data(),
                           result.size(), "local-model", "output");
  CHECK(compacted.items.size() == 1 &&
        compacted.items[0].kind == AILO_ITEM_COMPACTION &&
        compacted.items[0].encrypted_content);
  auto replay = compacted.items;
  ailo_content next{AILO_CONTENT_TEXT, "Continue", 8, nullptr};
  ailo_item user{};
  user.content = &next;
  user.content_count = 1;
  replay.push_back(user);
  receiver = create(path, profile, owner);
  seen = {};
  CHECK(generate(receiver.get(), request(replay, "New instructions"), seen,
                 info) == AILO_OK &&
        info.run.usage.prompt_tokens.lo < 900);
  const auto encrypted = std::string(replay[0].encrypted_content) + "A";
  auto corrupted = replay;
  corrupted[0].encrypted_content = encrypted.c_str();
  seen = {};
  CHECK(generate(receiver.get(), request(corrupted, nullptr), seen, info) ==
            AILO_INVALID_ARGUMENT &&
        !info.started);
  // Already-small input gets an authenticated full-window checkpoint, without
  // a summary model pass or an ordinary generated assistant answer.
  const std::vector<ailo_item> small(source.items.end() - 2,
                                     source.items.end());
  seen = {};
  CHECK(generate(receiver.get(), body(small), seen, info) == AILO_OK &&
        info.run.usage.compaction_passes == 0 &&
        seen.bytes.find("event: response.output_text.delta") ==
            std::string::npos);
  const auto short_result = terminal(seen.bytes);
  openai_request checkpoint(openai_protocol::responses, short_result.data(),
                            short_result.size(), "local-model", "output");
  CHECK(checkpoint.items.size() == 1 &&
        checkpoint.items[0].kind == AILO_ITEM_COMPACTION);
  auto short_replay = checkpoint.items;
  short_replay.push_back(user);
  receiver = create(path, profile, owner);
  seen = {};
  CHECK(generate(receiver.get(), request(short_replay, nullptr), seen, info) ==
        AILO_OK);
  for (int action : {0, -1}) {
    seen = {};
    seen.control_action = action;
    CHECK(generate(receiver.get(), body(source.items), seen, info) ==
          (action ? AILO_SINK_FAILED : AILO_CANCELLED));
    CHECK(seen.bytes.find("event: response.completed") == std::string::npos);
  }
  seen = {};
  CHECK(generate(receiver.get(),
                 R"({"input":[{"type":"compaction_trigger"}],"store":false})",
                 seen, info) == AILO_INVALID_ARGUMENT &&
        !info.started);
  auto failed_policy = *profile.compaction;
  failed_policy.summary_tokens = 1;
  profile.compaction = &failed_policy;
  auto failed = create(path, profile, owner);
  seen = {};
  CHECK(generate(failed.get(), body(source.items), seen, info) ==
            AILO_MODEL_FAILED &&
        seen.bytes.find("event: response.failed") != std::string::npos &&
        seen.bytes.find("event: response.completed") == std::string::npos);
}
void large_reasoning_replay(const std::string &path,
                            const ailo_openai_config &profile,
                            const std::string &key) {
  auto owner = keys(key, 0, 4 * 1024 * 1024);
  auto receiver = create(path, profile, owner.get());
  auto &state = *static_cast<ailo::client::state *>(receiver->state);
  const std::string history(3200000, 'x');
  const auto encrypted = api_seal_reasoning(state, "rs_large", history);
  CHECK(encrypted.size() > 4 * 1024 * 1024);
  ailo_item item{};
  item.kind = AILO_ITEM_REASONING;
  item.role = AILO_ROLE_ASSISTANT;
  item.id = "rs_large";
  item.encrypted_content = encrypted.c_str();
  const auto body = request({item}, nullptr);
  openai_request replay(openai_protocol::responses, body.data(), body.size(),
                        "local-model");
  api_expand_reasoning(state, replay);
  CHECK(replay.items.size() == 1 &&
        replay.items[0].kind == AILO_ITEM_REASONING &&
        replay.items[0].content_count == 1 &&
        replay.items[0].content[0].size == history.size() &&
        std::memcmp(replay.items[0].content[0].data, history.data(),
                    history.size()) == 0);

  // The replay limit also covers unrelated media. A PNG signature suffices
  // here because the test stops after parsing and before model decoding.
  std::string pixels("\x89PNG\r\n\x1a\n", 8);
  pixels.resize(5 * 1024 * 1024, '\0');
  ailo_content media{AILO_CONTENT_IMAGE, pixels.data(), pixels.size(), nullptr};
  ailo_content thought{AILO_CONTENT_TEXT, "Prior thought", 13, nullptr};
  item.encrypted_content = nullptr;
  item.content = &thought;
  item.content_count = 1;
  ailo_item user{};
  user.role = AILO_ROLE_USER;
  user.content = &media;
  user.content_count = 1;
  const auto mixed = request({item, user}, nullptr);
  openai_request multimodal(openai_protocol::responses, mixed.data(),
                            mixed.size(), "local-model");
  api_expand_reasoning(state, multimodal);
  CHECK(multimodal.items.front().kind == AILO_ITEM_REASONING &&
        multimodal.items.back().content_count == 1);
  const auto &image = multimodal.items.back().content[0];
  CHECK(image.kind == AILO_CONTENT_IMAGE && image.size == pixels.size() &&
        !std::memcmp(image.data, pixels.data(), pixels.size()));
}
int main(int argc, char **argv) {
  try {
    CHECK(argc == 2);
    const std::string path = std::string(argv[1]) + "-auto-compaction";
    auto policy = ailo_compaction_default_policy();
    policy.target_tokens = 800;
    policy.summary_context_tokens = 8192;
    auto profile = ailo_openai_default_config();
    profile.namespace_id = "tenant-A";
    profile.compaction = &policy;
    const std::string key(32, 'k');
    auto owner = keys(key);
    triggered_cases(path, profile, owner.get());
    large_reasoning_replay(path, profile, key);
    auto small_quota = profile;
    small_quota.max_record_bytes = 256;
    auto client = create(path, small_quota, owner.get());
    owner.reset();
    media_provenance_after_rebase(client.get());
    history input;
    const auto body = request(input.items, "Only the compact request", true);
    output seen;
    seen.receiver = client.get();
    ailo_api_info info{};
    // The policy is copied; later caller mutation cannot change this receiver.
    policy.target_tokens = 1;
    CHECK(client->response_compact(client.get(), body.data(), body.size(),
                                   output::send, &seen, &info,
                                   &error) == AILO_OK);
    CHECK(seen.busy && info.started && !info.stored &&
          seen.bytes.size() > small_quota.max_record_bytes &&
          info.run.usage.compaction_passes == 1 &&
          info.run.usage.prompt_tokens.lo > 0);
    CHECK(seen.bytes.find("\"object\":\"response.compaction\"") !=
          std::string::npos);
    openai_request window(openai_protocol::responses, seen.bytes.data(),
                          seen.bytes.size(), "local-model", "output");
    CHECK(window.items.size() == 6 &&
          window.items[0].kind == AILO_ITEM_COMPACTION);
    CHECK(seen.bytes.find("Only the compact request") == std::string::npos);
    const auto wire_id = std::string(window.items[0].id),
               encrypted = std::string(window.items[0].encrypted_content);
    CHECK(encrypted.find("Finish ticket") == std::string::npos);
    const auto prompt_tokens = info.run.usage.prompt_tokens.lo;
    const auto directed =
        request(input.items,
                "Focus the compacted history on commitments and preserve all "
                "important ticket identifiers and dependencies.",
                true);
    seen = {};
    CHECK(client->response_compact(client.get(), directed.data(),
                                   directed.size(), output::send, &seen, &info,
                                   &error) == AILO_OK &&
          info.run.usage.prompt_tokens.lo > prompt_tokens);
    const auto replay = request(window.items, "New instructions");
    seen = {};
    CHECK(generate(client.get(), replay, seen, info) == AILO_OK &&
          seen.bytes.find("event: response.incomplete") != std::string::npos);
    policy.target_tokens = 800;
    client.reset();
    owner = keys(key);
    client = create(path, profile, owner.get());
    owner.reset();
    seen = {};
    CHECK(generate(client.get(), replay, seen, info) == AILO_OK);
    // Canonical system messages remain authenticated while per-request
    // instructions can be replaced on replay.
    auto persistent = input.items;
    ailo_content text{AILO_CONTENT_TEXT, "Permanent canonical policy", 26,
                      nullptr};
    ailo_item system{};
    system.role = AILO_ROLE_SYSTEM;
    system.content = &text;
    system.content_count = 1;
    persistent.insert(persistent.begin(), system);
    const auto with_system = request(persistent, nullptr, true);
    seen = {};
    CHECK(client->response_compact(client.get(), with_system.data(),
                                   with_system.size(), output::send, &seen,
                                   &info, &error) == AILO_OK);
    openai_request protected_window(openai_protocol::responses,
                                    seen.bytes.data(), seen.bytes.size(),
                                    "local-model", "output");
    CHECK(protected_window.items[0].role == AILO_ROLE_SYSTEM &&
          protected_window.items[1].kind == AILO_ITEM_COMPACTION);
    seen = {};
    CHECK(generate(client.get(),
                   request(protected_window.items, "New per-request"), seen,
                   info) == AILO_OK);
    auto pruned = protected_window.items;
    pruned.erase(pruned.begin());
    seen = {};
    CHECK(generate(client.get(), request(pruned, nullptr), seen, info) ==
              AILO_INVALID_ARGUMENT &&
          !info.started);
    auto tool_key = keys(key);
    auto tool_client = create(path, profile, tool_key.get(), tool_template);
    auto tool_history = input.items;
    ailo_item call{};
    call.kind = AILO_ITEM_FUNCTION_CALL;
    call.call_id = "c1";
    call.name = "lookup";
    call.arguments = "{}";
    ailo_content result_text{AILO_CONTENT_TEXT, "toolresult", 10, nullptr};
    ailo_item result{};
    result.kind = AILO_ITEM_FUNCTION_RESULT;
    result.call_id = "c1";
    result.content = &result_text;
    result.content_count = 1;
    tool_history.insert(tool_history.begin() + 5, {call, result});
    const auto tool_body =
        request(tool_history, "Only the compact request", true);
    seen = {};
    CHECK(tool_client->response_compact(tool_client.get(), tool_body.data(),
                                        tool_body.size(), output::send, &seen,
                                        &info, &error) == AILO_OK);
    openai_request tool_window(openai_protocol::responses, seen.bytes.data(),
                               seen.bytes.size(), "local-model", "output");
    bool kept_call = false, kept_result = false;
    for (const auto &i : tool_window.items) {
      if (i.kind == AILO_ITEM_FUNCTION_CALL)
        kept_call = std::string(i.call_id) == "c1" &&
                    std::string(i.name) == "lookup" &&
                    std::string(i.arguments) == "{}";
      if (i.kind == AILO_ITEM_FUNCTION_RESULT)
        kept_result = std::string(i.call_id) == "c1" && i.content_count == 1 &&
                      i.content[0].size == 10;
    }
    CHECK(kept_call && kept_result);
    seen = {};
    CHECK(generate(tool_client.get(),
                   request(tool_window.items, "New instructions"), seen,
                   info) == AILO_OK);
    auto changed_call = tool_window.items;
    for (auto &i : changed_call)
      if (i.kind == AILO_ITEM_FUNCTION_CALL)
        i.arguments = "{\"changed\":true}";
    seen = {};
    CHECK(generate(tool_client.get(), request(changed_call, nullptr), seen,
                   info) == AILO_INVALID_ARGUMENT &&
          !info.started);
    auto bad = [&](const std::vector<ailo_item> &items) {
      seen = {};
      CHECK(generate(client.get(), request(items, "New instructions"), seen,
                     info) == AILO_INVALID_ARGUMENT &&
            !info.started && seen.bytes.empty());
    };
    for (size_t at : {size_t(0), size_t(101), encrypted.size() / 2}) {
      auto changed = encrypted;
      changed[at] = changed[at] == 'A' ? 'B' : 'A';
      auto items = window.items;
      items[0].encrypted_content = changed.c_str();
      bad(items);
    }
    auto changed = window.items;
    changed[0].id = "cmp_wrong";
    bad(changed);
    changed = window.items;
    changed.push_back(changed[0]);
    bad(changed);
    changed = window.items;
    changed.erase(changed.begin() + 1);
    bad(changed);
    changed = window.items;
    ailo_content altered{AILO_CONTENT_TEXT, "substituted", 11, nullptr};
    changed[1].content = &altered;
    changed[1].content_count = 1;
    bad(changed);
    auto other_profile = profile;
    other_profile.namespace_id = "tenant-B";
    auto same_key = keys(key);
    auto other = create(path, other_profile, same_key.get());
    seen = {};
    CHECK(generate(other.get(), replay, seen, info) == AILO_INVALID_ARGUMENT &&
          !info.started);
    const std::string wrong(32, 'q');
    auto wrong_key = keys(wrong);
    other = create(path, profile, wrong_key.get());
    seen = {};
    CHECK(generate(other.get(), replay, seen, info) == AILO_INVALID_ARGUMENT &&
          !info.started);
    other =
        create(path, profile, same_key.get(),
               "{% for m in messages %}{{m.role}}:{{m.content}}!{% endfor %}");
    seen = {};
    CHECK(generate(other.get(), replay, seen, info) == AILO_INVALID_ARGUMENT &&
          !info.started);
    auto rotated = keys(wrong, 0, 1024 * 1024, &key);
    other = create(path, profile, rotated.get());
    seen = {};
    CHECK(generate(other.get(), replay, seen, info) == AILO_OK);
    for (int action : {0, -1}) {
      seen = {};
      seen.action = action;
      CHECK(client->response_compact(client.get(), body.data(), body.size(),
                                     output::send, &seen, &info, &error) ==
                (action ? AILO_SINK_FAILED : AILO_CANCELLED) &&
            info.started && !info.stored);
    }
    const std::string short_body = R"({"model":"local-model","input":"Hi"})";
    seen = {};
    CHECK(client->response_compact(client.get(), short_body.data(),
                                   short_body.size(), output::send, &seen,
                                   &info, &error) == AILO_OK &&
          !info.run.usage.compaction_passes);
    openai_request unchanged(openai_protocol::responses, seen.bytes.data(),
                             seen.bytes.size(), "local-model", "output");
    CHECK(unchanged.items.size() == 1 &&
          unchanged.items[0].kind == AILO_ITEM_MESSAGE);
    const std::string oversized = "{\"model\":\"local-model\",\"input\":\"" +
                                  std::string(5000, 'x') + "\"}";
    seen = {};
    CHECK(client->response_compact(client.get(), oversized.data(),
                                   oversized.size(), output::send, &seen, &info,
                                   &error) == AILO_CONTEXT_LIMIT &&
          !info.started);
    for (auto json : {R"({"input":"Hi"})",
                      R"({"model":"local-model","input":"Hi","stream":true})",
                      R"({"model":"local-model","input":"Hi","store":true})"}) {
      seen = {};
      CHECK(client->response_compact(client.get(), json, std::strlen(json),
                                     output::send, &seen, &info,
                                     &error) != AILO_OK &&
            !info.started);
    }
    const std::string empty_model = R"({"model":"","input":"Hi"})";
    seen = {};
    CHECK(client->response_compact(client.get(), empty_model.data(),
                                   empty_model.size(), output::send, &seen,
                                   &info, &error) == AILO_INVALID_ARGUMENT &&
          !info.started);
    const std::string default_model = R"({"model":null,"input":"Hi"})";
    seen = {};
    CHECK(client->response_compact(client.get(), default_model.data(),
                                   default_model.size(), output::send, &seen,
                                   &info, &error) == AILO_OK);
    auto failed_policy = policy;
    failed_policy.summary_tokens = 1;
    auto failed_profile = profile;
    failed_profile.compaction = &failed_policy;
    auto failed = create(path, failed_profile, same_key.get());
    seen = {};
    CHECK(failed->response_compact(failed.get(), body.data(), body.size(),
                                   output::send, &seen, &info,
                                   &error) == AILO_MODEL_FAILED &&
          !info.started);
    failed_profile = profile;
    failed_profile.max_output_memory_bytes = 256;
    failed = create(path, failed_profile, same_key.get());
    seen = {};
    CHECK(failed->response_compact(failed.get(), body.data(), body.size(),
                                   output::send, &seen, &info,
                                   &error) == AILO_OUT_OF_RANGE &&
          !info.started);
    auto small_key = keys(key, 0, 512);
    failed = create(path, profile, small_key.get());
    seen = {};
    CHECK(failed->response_compact(failed.get(), body.data(), body.size(),
                                   output::send, &seen, &info,
                                   &error) == AILO_OUT_OF_RANGE &&
          !info.started);
    auto expiring_key = keys(key, 2);
    failed = create(path, profile, expiring_key.get());
    seen = {};
    CHECK(failed->response_compact(failed.get(), body.data(), body.size(),
                                   output::send, &seen, &info,
                                   &error) == AILO_OK);
    openai_request expires(openai_protocol::responses, seen.bytes.data(),
                           seen.bytes.size(), "local-model", "output");
    std::this_thread::sleep_for(std::chrono::seconds(3));
    seen = {};
    CHECK(generate(failed.get(), request(expires.items, nullptr), seen, info) ==
              AILO_INVALID_ARGUMENT &&
          !info.started);
    seen = {};
    CHECK(generate(client.get(), replay, seen, info) == AILO_OK);
    CHECK(std::string(window.items[0].id) == wire_id &&
          std::string(window.items[0].encrypted_content) == encrypted);
    auto automatic_key = keys(key);
    automatic_cases(path, profile, automatic_key.get());
    truncated_automatic_call(path, profile, automatic_key.get());
    reasoning_cases(argv[1], profile, automatic_key.get());
    std::puts("Responses standalone compaction, canonical replay/instructions, "
              "reconstruction/rotation, authenticated failures/expiry, quotas "
              "and cancellation: passed");
  } catch (const std::exception &e) {
    std::fprintf(stderr, "openai compaction: %s (%s)\n", e.what(),
                 error.message);
    return 1;
  }
}
