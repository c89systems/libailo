#include "ailo/openai.h"
#include "ailo_client_internal.hpp"
#include "ailo_http_exchange_internal.h"
#include "ailo_openai_internal.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <lonejson.h>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c))                                                                  \
      throw std::runtime_error(std::string(#c) + " at " +                      \
                               std::to_string(__LINE__));                      \
  } while (0)
ailo_error error{};
using client = std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)>;
client create(const char *path, const ailo_openai_config *api = nullptr,
              bool lazy = false, const char *source = nullptr) {
  auto cfg = ailo_client_default_config();
  cfg.source.local_path = path;
  cfg.backend = AILO_BACKEND_CPU;
  cfg.threads = 1;
  cfg.lazy = lazy;
  cfg.openai = api;
  cfg.context_tokens = 1024;
  cfg.chat_template = source;
  ailo_client *result = nullptr;
  CHECK(ailo_client_new(&cfg, &result, &error) == AILO_OK);
  return {result, ailo_client_destroy};
}
struct output {
  std::string bytes;
  ailo_api_info *info = nullptr;
  int action = 1;
  bool first = false;
  ailo_client *receiver = nullptr;
  bool busy = false;
  bool cancel_after_commit = false;
  bool response_mode = false;
  unsigned first_argument_at = 0;
  static int send(void *u, const void *p, size_t n) {
    auto &out = *static_cast<output *>(u);
    if (out.cancel_after_commit && out.info && out.info->stored)
      return 0;
    out.bytes.append(static_cast<const char *>(p), n);
    if (out.info && !out.first_argument_at &&
        out.bytes.find("event: response.function_call_arguments.delta") !=
            std::string::npos)
      out.first_argument_at = out.info->run.usage.completion_tokens.lo;
    if (out.info && !out.first &&
        out.bytes.find(out.response_mode
                           ? "\"delta\":\"a"
                           : "\"content\":\"a") != std::string::npos) {
      out.first = true;
      if (out.receiver) {
        char *metadata = nullptr;
        ailo_error problem{};
        out.busy = out.receiver->capabilities(out.receiver, &metadata,
                                              &problem) == AILO_BUSY &&
                   !metadata;
        if (!out.busy)
          return -1;
      }
      if (out.info->run.usage.completion_tokens.lo != 1)
        return -1;
      return out.action;
    }
    return 1;
  }
};
void valid_json(const std::string &json) {
  std::unique_ptr<lonejson, decltype(&lonejson_free)> parser(
      lonejson_new(nullptr, nullptr), lonejson_free);
  CHECK(parser &&
        lonejson_validate_buffer(parser.get(), json.data(), json.size(),
                                 nullptr) == LONEJSON_STATUS_OK);
}

void failed_response_transport(ailo_client *client, const std::string &body) {
  ailo_error error{};
  const ailo_handler_config config{client, 0, 0};
  ailo_handler *raw = nullptr;
  CHECK(ailo_handler_new(&config, &raw, &error) == AILO_OK);
  const std::unique_ptr<ailo_handler, decltype(&ailo_handler_destroy)> handler(
      raw, ailo_handler_destroy);
  const ailo_http_request request{"POST",  "/v1/responses", "application/json",
                                  nullptr, body.data(),     body.size()};
  for (int mode = 0; mode < 3; ++mode) {
    struct transport_state {
      std::string bytes;
      int finished = 0, aborted = 0;
      bool broken = false;
    } state;
    state.broken = mode == 2;
    const ailo_http_transport transport{
        &state,
        [](void *, const ailo_http_response *head) {
          return head->status == 200 ? 1 : -1;
        },
        [](void *user, const void *bytes, size_t count) {
          auto &s = *static_cast<transport_state *>(user);
          const std::string_view chunk(static_cast<const char *>(bytes), count);
          if (s.broken && chunk == "response.failed")
            return -1;
          s.bytes.append(chunk);
          return 1;
        },
        [](void *user) {
          ++static_cast<transport_state *>(user)->finished;
          return 1;
        },
        [](void *user) { ++static_cast<transport_state *>(user)->aborted; }};
    ailo_handler_info info{};
    const auto dispatch =
        mode ? ailo_handler_handle_finish_failed_event : ailo_handler_handle;
    CHECK(dispatch(raw, &request, &transport, &info, &error) ==
          (mode == 2 ? AILO_SINK_FAILED : AILO_IO_FAILED));
    CHECK(state.finished == (mode == 1) && state.aborted == (mode != 1));
    CHECK(info.completed == (mode == 1) && info.aborted == (mode != 1));
    CHECK(state.bytes.find("event: response.completed") == std::string::npos);
    if (mode != 2)
      CHECK(state.bytes.find("event: response.failed\n") != std::string::npos &&
            state.bytes.substr(state.bytes.size() - 2) == "\n\n");
  }
}
void valid_sse(const std::string &bytes, bool padding) {
  size_t cursor = 0, frames = 0;
  while (cursor < bytes.size()) {
    CHECK(bytes.compare(cursor, 6, "data: ") == 0);
    const auto end = bytes.find("\n\n", cursor);
    CHECK(end != std::string::npos);
    const auto body = bytes.substr(cursor + 6, end - cursor - 6);
    if (body == "[DONE]") {
      CHECK(end + 2 == bytes.size());
      break;
    }
    valid_json(body);
    ++frames;
    CHECK((body.find("\"obfuscation\"") != std::string::npos) == padding);
    if (padding)
      CHECK(body.size() % 256 == 0);
    cursor = end + 2;
  }
  CHECK(frames >= 2 && bytes.find("data: [DONE]\n\n") != std::string::npos);
}
std::string tool_field(const std::string &sse, const char *field) {
  struct collector {
    const char *field;
    std::string value;
  } collected{field, {}};
  auto visitor = lonejson_default_path_value_visitor();
  visitor.string_chunk = [](void *u, const lonejson_value_path *p,
                            const char *data, size_t size, lonejson_error *) {
    auto &out = *static_cast<collector *>(u);
    if (p->segment_count == 7 && p->segments[6].len == std::strlen(out.field) &&
        !std::memcmp(p->segments[6].data, out.field, p->segments[6].len))
      out.value.append(data, size);
    return LONEJSON_STATUS_OK;
  };
  std::unique_ptr<lonejson, decltype(&lonejson_free)> parser(
      lonejson_new(nullptr, nullptr), lonejson_free);
  for (size_t cursor = 0; cursor < sse.size();) {
    const size_t end = sse.find("\n\n", cursor);
    CHECK(end != std::string::npos);
    const std::string body = sse.substr(cursor + 6, end - cursor - 6);
    if (body == "[DONE]")
      break;
    CHECK(lonejson_visit_path_value_buffer(parser.get(), body.data(),
                                           body.size(), &visitor, &collected,
                                           nullptr) == LONEJSON_STATUS_OK);
    cursor = end + 2;
  }
  return collected.value;
}
struct repository {
  struct record {
    std::string ns, id, parts[7];
    ailo_u64 expires{};
    ailo_u64 created{};
    ailo_record_protocol protocol = AILO_RECORD_CHAT;
  };
  static std::string key(const char *ns, ailo_record_protocol protocol,
                         const char *id) {
    return std::string(ns) + "/" +
           (protocol == AILO_RECORD_CHAT ? "" : "response/") + id;
  }
  std::map<std::string, record> records;
  unsigned reserves = 0, commits = 0, aborts = 0, opens = 0, closes = 0;
  int fail = 0;
  ailo_client *cancel_during_output = nullptr;
  ailo_client *cancel_during_open = nullptr;
  bool ignore_rejection = false;
  bool fail_output_read = false;
  size_t conversation_input_bytes = 0;
  ailo_record_repository api{};
  repository() {
    api.user_data = this;
    api.reserve = [](void *u, const ailo_record_metadata *m, void **tx,
                     ailo_error *) {
      auto &s = *static_cast<repository *>(u);
      ++s.reserves;
      auto p =
          new record{m->namespace_id, m->id, {}, m->expires_at, m->created_at};
      p->protocol = m->protocol;
      *tx = p;
      return s.fail == 1 ? AILO_OUT_OF_RANGE : AILO_OK;
    };
    api.write = [](void *u, void *tx, ailo_record_section part, const void *p,
                   size_t n, ailo_error *) {
      auto &s = *static_cast<repository *>(u);
      if (s.fail == 2)
        return AILO_IO_FAILED;
      static_cast<record *>(tx)->parts[part].append(
          static_cast<const char *>(p), n);
      if (part == AILO_RECORD_OUTPUT && s.cancel_during_output)
        ailo_client_cancel(s.cancel_during_output);
      return AILO_OK;
    };
    api.commit = [](void *u, void *tx, ailo_error *) {
      auto &s = *static_cast<repository *>(u);
      if (s.fail == 3)
        return AILO_IO_FAILED;
      auto &r = *static_cast<record *>(tx);
      s.records[key(r.ns.c_str(), r.protocol, r.id.c_str())] = r;
      ++s.commits;
      delete &r;
      return AILO_OK;
    };
    api.abort = [](void *u, void *tx) {
      ++static_cast<repository *>(u)->aborts;
      delete static_cast<record *>(tx);
    };
    api.open = [](void *u, const char *ns, ailo_record_protocol protocol,
                  const char *id, void **handle, ailo_u64 *expires,
                  ailo_error *) {
      auto &s = *static_cast<repository *>(u);
      auto found = s.records.find(key(ns, protocol, id));
      if (found == s.records.end())
        return AILO_NOT_FOUND;
      ++s.opens;
      *handle = &found->second;
      *expires = found->second.expires;
      if (s.cancel_during_open)
        ailo_client_cancel(s.cancel_during_open);
      return AILO_OK;
    };
    api.read = [](void *owner, void *handle, ailo_record_section section,
                  ailo_output_sink sink, void *u, ailo_error *) {
      if (section == AILO_RECORD_OUTPUT &&
          static_cast<repository *>(owner)->fail_output_read)
        return AILO_IO_FAILED;
      auto &self = *static_cast<repository *>(owner);
      auto &stored = *static_cast<record *>(handle);
      auto &bytes = stored.parts[section];
      for (size_t i = 0; i < bytes.size(); i += 7) {
        const auto size = std::min(size_t(7), bytes.size() - i);
        if (stored.protocol == AILO_RECORD_CONVERSATION &&
            section == AILO_RECORD_INPUT)
          self.conversation_input_bytes += size;
        const int result = sink(u, bytes.data() + i, size);
        if (result <= 0 && !self.ignore_rejection)
          return result ? AILO_SINK_FAILED : AILO_CANCELLED;
      }
      return AILO_OK;
    };
    api.close = [](void *u, void *) { ++static_cast<repository *>(u)->closes; };
    api.erase = [](void *u, const char *ns, ailo_record_protocol protocol,
                   const char *id, ailo_error *) {
      return static_cast<repository *>(u)->records.erase(key(ns, protocol, id))
                 ? AILO_OK
                 : AILO_NOT_FOUND;
    };
  }
};
std::string string_at(const std::string &json,
                      std::initializer_list<const char *> path) {
  struct value {
    std::vector<std::string> path;
    std::string bytes;
  } found;
  for (auto part : path)
    found.path.emplace_back(part);
  auto visitor = lonejson_default_path_value_visitor();
  visitor.string_chunk = [](void *u, const lonejson_value_path *p,
                            const char *s, size_t n, lonejson_error *) {
    auto &v = *static_cast<value *>(u);
    if (p->segment_count != v.path.size())
      return LONEJSON_STATUS_OK;
    for (size_t i = 0; i < v.path.size(); ++i)
      if (v.path[i].size() != p->segments[i].len ||
          std::memcmp(v.path[i].data(), p->segments[i].data,
                      p->segments[i].len))
        return LONEJSON_STATUS_OK;
    v.bytes.append(s, n);
    return LONEJSON_STATUS_OK;
  };
  std::unique_ptr<lonejson, decltype(&lonejson_free)> parser(
      lonejson_new(nullptr, nullptr), lonejson_free);
  CHECK(parser && lonejson_visit_path_value_buffer(
                      parser.get(), json.data(), json.size(), &visitor, &found,
                      nullptr) == LONEJSON_STATUS_OK);
  return found.bytes;
}
void retained_history_and_pages(const char *model,
                                const std::string &tool_model,
                                const char *tool_source) {
  namespace fs = std::filesystem;
  auto work = (fs::path(model).parent_path() / "retained.XXXXXX").string();
  CHECK(mkdtemp(work.data()));
  struct cleanup {
    std::string path;
    ~cleanup() {
      std::error_code error;
      fs::remove_all(path, error);
    }
  } directory{work};
  const auto store = work + "/store";
  const auto key = store + "/config/keys/pouch.key";
  fs::create_directories(fs::path(key).parent_path());
  fs::permissions(store, fs::perms::owner_all);
  fs::permissions(fs::path(key).parent_path(), fs::perms::owner_all);
  auto api = ailo_openai_default_config();
  api.state_directory = store.c_str();
  api.encryption_key_file = key.c_str();
  auto tool = create(tool_model.c_str(), &api, false, tool_source);
  ailo_api_info info{};
  output seen;
  auto respond = [&](const std::string &body) {
    seen = {};
    return tool->responses(tool.get(), body.data(), body.size(), output::send,
                           &seen, &info, &error);
  };
  auto tool_body = [](int tokens, const std::string &conversation) {
    return R"({"input":"Hi","store":true,"max_output_tokens":)" +
           std::to_string(tokens) +
           R"(,"temperature":0,"tools":[{"type":"function","name":"lookup","strict":true,"parameters":{"type":"object","properties":{"text":{"const":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}},"required":["text"],"additionalProperties":false}}],"tool_choice":{"type":"function","name":"lookup"},"parallel_tool_calls":false)" +
           (conversation.empty()
                ? "}"
                : ",\"conversation\":\"" + conversation + "\"}");
  };
  CHECK(respond(tool_body(3, {})) == AILO_OK && info.stored);
  const std::string truncated = info.id;
  CHECK(string_at(seen.bytes, {"output", "0", "type"}) == "function_call" &&
        string_at(seen.bytes, {"output", "0", "status"}) == "incomplete");
  const std::string next =
      R"(,"input":"Next","max_output_tokens":3,"store":false})";
  CHECK(respond("{\"previous_response_id\":\"" + truncated + "\"" + next) ==
        AILO_OK);

  CHECK(respond(tool_body(7, {})) == AILO_OK && info.stored);
  const std::string parent = info.id;
  CHECK(string_at(seen.bytes, {"output", "0", "status"}) == "completed" &&
        string_at(seen.bytes, {"output", "1", "type"}) == "message");
  const auto call = string_at(seen.bytes, {"output", "0", "call_id"});
  const std::string prefix = "{\"previous_response_id\":\"" + parent + "\"";
  CHECK(respond(prefix + next) == AILO_INVALID_ARGUMENT && !info.started);
  CHECK(respond(prefix +
                R"(,"input":[{"type":"function_call_output","call_id":")" +
                call +
                R"(","output":"ok"}],"max_output_tokens":3,"store":false})") ==
        AILO_OK);

  seen = {};
  CHECK(ailo_client_conversation_create(tool.get(), "{}", 2, output::send,
                                        &seen, &info, &error) == AILO_OK);
  const auto conversation = string_at(seen.bytes, {"id"});
  CHECK(!conversation.empty());
  CHECK(respond(tool_body(3, conversation)) == AILO_OK && info.stored);
  const auto item = string_at(seen.bytes, {"output", "0", "id"});
  seen = {};
  CHECK(ailo_client_conversation_item_retrieve(
            tool.get(), conversation.c_str(), item.c_str(), nullptr, 0,
            output::send, &seen, &info, &error) == AILO_OK &&
        string_at(seen.bytes, {"status"}) == "incomplete");
  const std::string attached = "{\"conversation\":\"" + conversation + "\"";
  CHECK(respond(attached + next) == AILO_OK);
  for (const char *invalid : {"[1]", "{", ""}) {
    const auto bad =
        R"({"items":[{"type":"function_call","status":"completed","call_id":"poison","name":"lookup","arguments":")" +
        std::string(invalid) + R"("}]})";
    seen = {};
    CHECK(ailo_client_conversation_create(tool.get(), bad.data(), bad.size(),
                                          output::send, &seen, &info,
                                          &error) == AILO_INVALID_ARGUMENT &&
          !info.stored && !info.started);
    CHECK(ailo_client_conversation_items_create(
              tool.get(), conversation.c_str(), bad.data(), bad.size(),
              output::send, &seen, &info, &error) == AILO_INVALID_ARGUMENT &&
          !info.stored && !info.started);
  }
  const std::string nul_message =
      R"({"items":[{"role":"user","content":"before\u0000after"}]})";
  seen = {};
  CHECK(ailo_client_conversation_create(tool.get(), nul_message.data(),
                                        nul_message.size(), output::send, &seen,
                                        &info, &error) == AILO_UNSUPPORTED &&
        info.http_status == 400 && !info.stored && !info.started);
  CHECK(ailo_client_conversation_items_create(
            tool.get(), conversation.c_str(), nul_message.data(),
            nul_message.size(), output::send, &seen, &info,
            &error) == AILO_UNSUPPORTED &&
        info.http_status == 400 && !info.stored && !info.started);
  const std::string interrupted =
      R"({"items":[{"type":"function_call","status":"incomplete","call_id":"partial","name":"lookup","arguments":"{"}]})";
  seen = {};
  CHECK(ailo_client_conversation_items_create(
            tool.get(), conversation.c_str(), interrupted.data(),
            interrupted.size(), output::send, &seen, &info,
            &error) == AILO_OK &&
        string_at(seen.bytes, {"data", "0", "status"}) == "incomplete");
  CHECK(respond(attached + next) == AILO_OK);
  const std::string additions =
      R"({"items":[{"role":"user","content":"Note"}]})";
  seen = {};
  CHECK(ailo_client_conversation_items_create(
            tool.get(), conversation.c_str(), additions.data(),
            additions.size(), output::send, &seen, &info, &error) == AILO_OK);
  CHECK(respond(attached + next) == AILO_OK);
  const std::string orphan =
      R"({"items":[{"type":"function_call_output","call_id":"unknown","output":"result"}]})";
  seen = {};
  CHECK(ailo_client_conversation_create(
            tool.get(), orphan.data(), orphan.size(), output::send, &seen,
            &info, &error) == AILO_INVALID_ARGUMENT &&
        !info.stored && !info.started);
  CHECK(ailo_client_conversation_items_create(
            tool.get(), conversation.c_str(), orphan.data(), orphan.size(),
            output::send, &seen, &info, &error) == AILO_INVALID_ARGUMENT &&
        !info.stored && !info.started);
  const std::string pending =
      R"({"items":[{"type":"function_call","call_id":"one","name":"lookup","arguments":"{}"},{"type":"function_call","call_id":"two","name":"lookup","arguments":"{}"}]})";
  CHECK(ailo_client_conversation_create(tool.get(), pending.data(),
                                        pending.size(), output::send, &seen,
                                        &info, &error) == AILO_OK &&
        info.stored);
  const std::string pending_id = info.id;
  const auto append_pending = [&](const std::string &body) {
    seen = {};
    return ailo_client_conversation_items_create(
        tool.get(), pending_id.c_str(), body.data(), body.size(), output::send,
        &seen, &info, &error);
  };
  CHECK(append_pending(R"({"items":[{"role":"user","content":"Too soon"}]})") ==
            AILO_INVALID_ARGUMENT &&
        !info.stored);
  const std::string result_one =
      R"({"items":[{"type":"function_call_output","call_id":"one","output":"first"}]})";
  CHECK(append_pending(result_one) == AILO_OK && info.stored);
  CHECK(append_pending(result_one) == AILO_INVALID_ARGUMENT && !info.stored);
  const std::string result_two =
      R"({"items":[{"type":"function_call_output","call_id":"two","output":"second"}]})";
  CHECK(append_pending(result_two) == AILO_OK && info.stored);
  CHECK(append_pending(pending) == AILO_INVALID_ARGUMENT && !info.stored);
  CHECK(respond("{\"conversation\":\"" + pending_id + "\"" + next) == AILO_OK);
  std::string page_items = "{\"items\":[";
  for (size_t i = 0; i < 17; ++i) {
    if (i)
      page_items += ',';
    page_items += R"({"role":"user","content":"Archived"})";
  }
  page_items += "]}";
  for (int page = 0; page < 4; ++page)
    CHECK(append_pending(page_items) == AILO_OK);
  CHECK(
      append_pending(
          R"({"items":[{"type":"function_call","call_id":"late","name":"lookup","arguments":"{}"}]})") ==
      AILO_OK);
  CHECK(
      append_pending(
          R"({"items":[{"type":"function_call_output","call_id":"late","output":"result"}]})") ==
      AILO_OK);
  tool.reset();

  api.max_record_bytes = 700;
  auto chat = create(model, &api);
  const std::string message =
      R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":true,"max_completion_tokens":2,"temperature":0})";
  for (int i = 0; i != 2; ++i) {
    seen = {};
    CHECK(chat->chat_completions(chat.get(), message.data(), message.size(),
                                 output::send, &seen, &info,
                                 &error) == AILO_OK &&
          info.stored && seen.bytes.size() > api.max_record_bytes / 2);
  }
  const std::string page = R"({"limit":1})";
  seen = {};
  CHECK(ailo_client_chat_list(chat.get(), page.data(), page.size(),
                              output::send, &seen, &info, &error) == AILO_OK);
  CHECK(!string_at(seen.bytes, {"data", "0", "id"}).empty() &&
        string_at(seen.bytes, {"data", "1", "id"}).empty() &&
        seen.bytes.find("\"has_more\":true") != std::string::npos);
  const auto cancel = [](void *, const void *, size_t) { return 0; };
  CHECK(ailo_client_chat_list(chat.get(), page.data(), page.size(), cancel,
                              nullptr, &info, &error) == AILO_CANCELLED &&
        info.started && info.http_status == 200);
  CHECK(ailo_client_handle(chat.get(), "GET", "/v1/chat/completions?limit=1",
                           nullptr, 0, cancel, nullptr, &info,
                           &error) == AILO_CANCELLED &&
        info.started && info.http_status == 200);
  chat.reset();

  api.max_record_bytes = 2048;
  auto archive = create(model, &api);
  seen = {};
  CHECK(ailo_client_conversation_create(archive.get(), "{}", 2, output::send,
                                        &seen, &info, &error) == AILO_OK);
  const auto id = string_at(seen.bytes, {"id"});
  CHECK(!id.empty());
  for (int i = 0; i != 4; ++i) {
    const auto item = R"({"items":[{"role":"user","content":")" +
                      std::string(550, static_cast<char>('a' + i)) + "\"}]}";
    seen = {};
    CHECK(ailo_client_conversation_items_create(
              archive.get(), id.c_str(), item.data(), item.size(), output::send,
              &seen, &info, &error) == AILO_OK);
  }
  seen = {};
  const std::string ascending = R"({"limit":10,"order":"asc"})";
  CHECK(ailo_client_conversation_items_list(
            archive.get(), id.c_str(), ascending.data(), ascending.size(),
            output::send, &seen, &info, &error) == AILO_OK);
  CHECK(seen.bytes.size() > api.max_record_bytes &&
        string_at(seen.bytes, {"data", "0", "content", "0", "text"}) ==
            std::string(550, 'a') &&
        string_at(seen.bytes, {"data", "3", "content", "0", "text"}) ==
            std::string(550, 'd') &&
        seen.bytes.find("\"has_more\":false") != std::string::npos);
  archive.reset();
  CHECK(fs::remove(key));
  auto missing_key = create(model, &api);
  seen = {};
  CHECK(ailo_client_chat_list(missing_key.get(), page.data(), page.size(),
                              output::send, &seen, &info,
                              &error) == AILO_IO_FAILED &&
        !info.started && !fs::exists(key) &&
        std::strstr(error.message, "restore the original key"));
}
void read_conversation_header(const char *model) {
  repository repo;
  repo.api.amend = [](void *, const ailo_conversation_change *, void **,
                      ailo_error *) { return AILO_UNSUPPORTED; };
  repo.api.query = [](void *, const ailo_conversation_query *, void **,
                      ailo_error *) { return AILO_UNSUPPORTED; };
  auto api = ailo_openai_default_config();
  api.namespace_id = "header-test";
  api.repository = &repo.api;
  auto client = create(model, &api);
  auto &record = repo.records[repository::key(
      api.namespace_id, AILO_RECORD_CONVERSATION, "conv_fixture")];
  record.protocol = AILO_RECORD_CONVERSATION;
  record.parts[AILO_RECORD_INPUT] =
      R"({"ailo_revision":7,"ailo_model_identity":"fixture","input":[{"role":"user","content":")" +
      std::string(1024 * 1024, 'x') + R"("}],"output":[]})";
  record.parts[AILO_RECORD_OUTPUT] =
      R"({"id":"conv_fixture","object":"conversation","created_at":42,"metadata":{"ticket":"M-1"}})";
  ailo_api_info info{};
  ailo_error error{};
  output seen;
  CHECK(ailo_client_conversation_retrieve(client.get(), "conv_fixture",
                                          output::send, &seen, &info,
                                          &error) == AILO_OK &&
        info.stored && string_at(seen.bytes, {"metadata", "ticket"}) == "M-1" &&
        repo.conversation_input_bytes > 0 &&
        repo.conversation_input_bytes < 128 && repo.opens == 1 &&
        repo.closes == 1);
  record.parts[AILO_RECORD_INPUT] =
      R"({"ailo_revision":8,"ailo_deleted":true,"ailo_rebuild":false,"input":[],"output":[]})";
  seen = {};
  CHECK(ailo_client_conversation_retrieve(client.get(), "conv_fixture",
                                          output::send, &seen, &info,
                                          &error) == AILO_NOT_FOUND &&
        !info.started && seen.bytes.empty() && repo.opens == 2 &&
        repo.closes == 2);
}
void reject_unreplayable_output(const char *model) {
  repository repo;
  auto api = ailo_openai_default_config();
  api.namespace_id = "replay-validation";
  api.repository = &repo.api;
  const auto fixture = std::string(model) + "-nul-output";
  auto client = create(fixture.c_str(), &api);
  const std::string prefix =
      R"({"input":"Hi","temperature":0,"max_output_tokens":2)";
  ailo_api_info info{};
  output seen;
  const auto respond = [&](const std::string &body) {
    seen = {};
    return client->responses(client.get(), body.data(), body.size(),
                             output::send, &seen, &info, &error);
  };
  CHECK(respond(prefix + R"(,"store":false})") == AILO_OK &&
        seen.bytes.find("\\u0000") != std::string::npos && !info.stored &&
        repo.reserves == 0);
  CHECK(respond(prefix + R"(,"store":true})") == AILO_UNSUPPORTED &&
        std::strstr(error.message, "embedded NUL") && !info.started &&
        !info.stored && info.http_status == 400 && seen.bytes.empty() &&
        repo.aborts == 1 && repo.records.empty());
  CHECK(respond(prefix + R"(,"store":true,"stream":true})") ==
            AILO_UNSUPPORTED &&
        info.started && !info.stored && info.http_status == 200 &&
        seen.bytes.find("event: response.failed") != std::string::npos &&
        seen.bytes.find("\\u0000") == std::string::npos && repo.aborts == 2 &&
        repo.records.empty());
}
std::vector<std::pair<std::string, std::string>>
response_frames(const std::string &sse, bool padded = false) {
  std::vector<std::pair<std::string, std::string>> frames;
  for (size_t cursor = 0; cursor < sse.size();) {
    CHECK(sse.compare(cursor, 7, "event: ") == 0);
    const auto name_end = sse.find('\n', cursor),
               end = sse.find("\n\n", name_end);
    CHECK(name_end != std::string::npos && end != std::string::npos &&
          sse.compare(name_end + 1, 6, "data: ") == 0);
    const auto name = sse.substr(cursor + 7, name_end - cursor - 7);
    const auto body = sse.substr(name_end + 7, end - name_end - 7);
    valid_json(body);
    CHECK(string_at(body, {"type"}) == name);
    CHECK(body.find("\"sequence_number\":" + std::to_string(frames.size()) +
                    ",") != std::string::npos);
    CHECK((body.find("\"obfuscation\"") != std::string::npos) == padded);
    if (padded)
      CHECK(body.size() % 256 == 0);
    frames.push_back({name, body});
    cursor = end + 2;
  }
  return frames;
}
void live_output_with_small_record_quota(const char *model) {
  repository repo;
  auto api = ailo_openai_default_config();
  api.namespace_id = "wire-quota-test";
  api.repository = &repo.api;
  api.max_record_bytes = 256;
  auto receiver = create(model, &api);
  ailo_api_info info{};
  output seen;
  const std::string chat =
      R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":false,"max_completion_tokens":2,"temperature":0})";
  CHECK(receiver->chat_completions(receiver.get(), chat.data(), chat.size(),
                                   output::send, &seen, &info,
                                   &error) == AILO_OK);
  valid_json(seen.bytes);
  CHECK(seen.bytes.size() > api.max_record_bytes && !info.stored);
  const std::string message_key = "\"message\":";
  const auto message_at = seen.bytes.find(message_key);
  CHECK(message_at != std::string::npos);
  const auto start = message_at + message_key.size();
  const auto end = seen.bytes.find(",\"finish_reason\":", start);
  CHECK(end != std::string::npos);
  const auto assistant = seen.bytes.substr(start, end - start);
  CHECK(assistant.find("\"refusal\":null") != std::string::npos);
  const auto next =
      R"({"model":"local-model","messages":[{"role":"user","content":"Hi"},)" +
      assistant +
      R"(,{"role":"user","content":"Continue"}],"store":false,"max_completion_tokens":2,"temperature":0})";
  seen = {};
  CHECK(receiver->chat_completions(receiver.get(), next.data(), next.size(),
                                   output::send, &seen, &info,
                                   &error) == AILO_OK);
  valid_json(seen.bytes);
  CHECK(info.started && info.run.completed_candidates == 1 && !info.stored);

  const std::string response =
      R"({"input":"Hi","store":false,"max_output_tokens":2,"temperature":0})";
  seen = {};
  CHECK(receiver->responses(receiver.get(), response.data(), response.size(),
                            output::send, &seen, &info, &error) == AILO_OK);
  valid_json(seen.bytes);
  CHECK(seen.bytes.size() > api.max_record_bytes && !info.stored);

  const auto stream =
      response.substr(0, response.size() - 1) +
      R"(,"stream":true,"stream_options":{"include_obfuscation":false}})";
  seen = {};
  CHECK(receiver->responses(receiver.get(), stream.data(), stream.size(),
                            output::send, &seen, &info, &error) == AILO_OK);
  const auto frames = response_frames(seen.bytes);
  CHECK(!frames.empty() && frames.front().first == "response.created" &&
        frames.front().second.size() > api.max_record_bytes &&
        frames.back().first == "response.incomplete" && !info.stored);
  CHECK(repo.reserves == 0);

  auto &config = *static_cast<ailo::client::state *>(receiver->state)->openai;
  const auto wire_limit = config.wire_limit;
  config.wire_limit = api.max_record_bytes;
  for (const bool use_chat : {true, false}) {
    const auto &body = use_chat ? chat : response;
    const auto call =
        use_chat ? receiver->chat_completions : receiver->responses;
    seen = {};
    CHECK(call(receiver.get(), body.data(), body.size(), output::send, &seen,
               &info, &error) == AILO_OUT_OF_RANGE);
    CHECK(info.http_status >= 400 && !info.started && !info.stored &&
          seen.bytes.empty() && repo.reserves == 0);
  }
  config.wire_limit = wire_limit;

  auto stored_chat = chat;
  stored_chat.replace(stored_chat.find("false"), 5, "true");
  seen = {};
  CHECK(receiver->chat_completions(receiver.get(), stored_chat.data(),
                                   stored_chat.size(), output::send, &seen,
                                   &info, &error) == AILO_OUT_OF_RANGE);
  CHECK(!info.started && !info.stored && repo.reserves == 1 &&
        repo.aborts == 1 && repo.records.empty());
}
void oversized_wire_output_aborts_storage(const char *model) {
  repository repo;
  auto api = ailo_openai_default_config();
  api.namespace_id = "completion-wire-limit";
  api.repository = &repo.api;
  auto receiver = create(model, &api);
  auto &config = *static_cast<ailo::client::state *>(receiver->state)->openai;
  const auto output_wire_limit = config.wire_limit;
  ailo_api_info info{};
  output seen;
  for (const bool chat : {true, false}) {
    for (const bool stream : {false, true}) {
      if (chat && stream)
        continue; // Chat final stream frames carry only status and usage.
      const auto body =
          chat
              ? R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":true,"max_completion_tokens":2,"temperature":0})"
          : stream
              ? R"({"input":"Hi","store":true,"stream":true,"max_output_tokens":2,"temperature":0})"
              : R"({"input":"Hi","store":true,"max_output_tokens":2,"temperature":0})";
      const auto run = [&] {
        seen = {};
        const auto call =
            chat ? receiver->chat_completions : receiver->responses;
        return call(receiver.get(), body, std::strlen(body), output::send,
                    &seen, &info, &error);
      };
      config.wire_limit = output_wire_limit;
      CHECK(run() == AILO_OK && info.stored);
      size_t limit = seen.bytes.size() - 1;
      if (stream) {
        const auto frames = response_frames(seen.bytes, true);
        CHECK(frames.back().first == "response.incomplete");
        limit = frames.back().second.size() - 1;
        for (size_t i = 0; i + 1 < frames.size(); ++i)
          CHECK(frames[i].second.size() <= limit);
      }
      const auto commits = repo.commits, aborts = repo.aborts;
      config.wire_limit = limit;
      CHECK(run() == AILO_OUT_OF_RANGE && !info.stored);
      CHECK(repo.commits == commits && repo.aborts == aborts + 1);
      if (stream) {
        CHECK(info.started &&
              seen.bytes.find("event: response.created") != std::string::npos);
        CHECK(seen.bytes.find("event: response.output_item.done") ==
              std::string::npos);
        CHECK(seen.bytes.find("event: response.incomplete") ==
              std::string::npos);
      } else {
        CHECK(!info.started && seen.bytes.empty());
      }
    }
  }
}
int main(int argc, char **argv) {
  try {
    CHECK(argc == 2);
    live_output_with_small_record_quota(argv[1]);
    read_conversation_header(argv[1]);
    reject_unreplayable_output(argv[1]);
    oversized_wire_output_aborts_storage(argv[1]);
    auto receiver = create(argv[1]);
    const std::string ordinary =
        R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":false,"stream":true,"max_completion_tokens":8,"temperature":0,"logit_bias":{"100":100},"logprobs":true,"top_logprobs":2,"stream_options":{"include_usage":true,"include_obfuscation":false}})";
    ailo_api_info info{};
    CHECK(receiver->chat_completions(receiver.get(), ordinary.data(),
                                     ordinary.size(), nullptr, nullptr, &info,
                                     &error) == AILO_INVALID_ARGUMENT &&
          info.http_status == 400 && !info.started);
    output seen;
    seen.info = &info;
    seen.receiver = receiver.get();
    CHECK(receiver->chat_completions(receiver.get(), ordinary.data(),
                                     ordinary.size(), output::send, &seen,
                                     &info, &error) == AILO_OK);
    valid_sse(seen.bytes, false);
    CHECK(seen.first && seen.busy && info.http_status == 200 && !info.stored &&
          info.run.usage.completion_tokens.lo == 8);
    CHECK(seen.bytes.find("\"token\":\"a\"") != std::string::npos &&
          seen.bytes.find("\"usage\":{\"prompt_tokens\"") != std::string::npos);
    for (bool routed : {false, true})
      for (int action : {0, -1}) {
        seen = {};
        seen.info = &info;
        seen.action = action;
        const auto status =
            routed ? ailo_client_handle(receiver.get(), "POST",
                                        "/v1/chat/completions", ordinary.data(),
                                        ordinary.size(), output::send, &seen,
                                        &info, &error)
                   : receiver->chat_completions(receiver.get(), ordinary.data(),
                                                ordinary.size(), output::send,
                                                &seen, &info, &error);
        CHECK(status == (action ? AILO_SINK_FAILED : AILO_CANCELLED));
        CHECK(info.started && info.http_status == 200 &&
              info.run.usage.completion_tokens.lo == 1 &&
              seen.bytes.find("[DONE]") == std::string::npos &&
              seen.bytes.find("\"finish_reason\":\"length\"") ==
                  std::string::npos);
      }
    std::string padded = ordinary;
    auto flag = padded.find("\"include_obfuscation\":false");
    padded.replace(flag, std::strlen("\"include_obfuscation\":false"),
                   "\"include_obfuscation\":true");
    seen = {};
    CHECK(receiver->chat_completions(receiver.get(), padded.data(),
                                     padded.size(), output::send, &seen, &info,
                                     &error) == AILO_OK);
    valid_sse(seen.bytes, true);
    std::string buffered = ordinary;
    flag = buffered.find("\"stream\":true");
    buffered.replace(flag, std::strlen("\"stream\":true"), "\"stream\":false");
    flag = buffered.find(",\"stream_options\"");
    buffered.erase(flag);
    buffered += "}";
    seen = {};
    CHECK(receiver->chat_completions(receiver.get(), buffered.data(),
                                     buffered.size(), output::send, &seen,
                                     &info, &error) == AILO_OK);
    valid_json(seen.bytes);
    CHECK(seen.bytes.find("\"content\":\"aaaaaaaa\"") != std::string::npos &&
          !std::strcmp(info.content_type, "application/json"));
    buffered.insert(buffered.size() - 1, ",\"n\":2");
    seen = {};
    CHECK(receiver->chat_completions(receiver.get(), buffered.data(),
                                     buffered.size(), output::send, &seen,
                                     &info, &error) == AILO_OK);
    valid_json(seen.bytes);
    CHECK(info.run.completed_candidates == 2 &&
          seen.bytes.find("\"index\":1") != std::string::npos);
    std::string stopped = ordinary;
    stopped.insert(stopped.size() - 1, ",\"stop\":\"aa\"");
    seen = {};
    CHECK(receiver->chat_completions(receiver.get(), stopped.data(),
                                     stopped.size(), output::send, &seen, &info,
                                     &error) == AILO_OK);
    valid_sse(seen.bytes, false);
    CHECK(info.run.usage.completion_tokens.lo == 2 &&
          seen.bytes.find("\"token\":") == std::string::npos);
    auto limited_api = ailo_openai_default_config();
    limited_api.max_output_memory_bytes = 256;
    auto limited = create(argv[1], &limited_api);
    const std::string long_request =
        R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":false,"stream":true,"max_completion_tokens":512,"temperature":0,"stream_options":{"include_obfuscation":false}})";
    seen = {};
    CHECK(limited->chat_completions(limited.get(), long_request.data(),
                                    long_request.size(), output::send, &seen,
                                    &info, &error) == AILO_OK);
    valid_sse(seen.bytes, false);
    CHECK(info.run.usage.completion_tokens.lo == 512 &&
          seen.bytes.size() > 256);
    std::string too_large =
        R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":false,"max_completion_tokens":512,"temperature":0})";
    seen = {};
    CHECK(limited->chat_completions(limited.get(), too_large.data(),
                                    too_large.size(), output::send, &seen,
                                    &info, &error) == AILO_OUT_OF_RANGE &&
          !info.started);
    const char *tool_source =
        "{% if tools %}{{tools | tojson}}{% endif %}{% for m in messages "
        "%}{{m.role}}:{{m.content}}{% if m.tool_calls is defined %}{% for c in "
        "m.tool_calls %}<call>{\"name\":{{c.function.name | "
        "tojson}},\"arguments\":{% if c.function.arguments is string "
        "%}{{c.function.arguments}}{% else %}{{c.function.arguments | "
        "tojson}}{% endif %}}</call>{% endfor %}{% endif %}|{% endfor %}{% if "
        "add_generation_prompt %}assistant:{% endif %}";
    std::string tool_path = std::string(argv[1]) + "-auto-compaction";
    retained_history_and_pages(argv[1], tool_path, tool_source);
    auto tool_client = create(tool_path.c_str(), nullptr, false, tool_source);
    const std::string tools =
        R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":false,"stream":true,"max_completion_tokens":32,"temperature":0,"logit_bias":{"2":100},"tools":[{"type":"function","function":{"name":"lookup","strict":true,"parameters":{"type":"object","properties":{"text":{"const":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}},"required":["text"],"additionalProperties":false}}}],"tool_choice":{"type":"function","function":{"name":"lookup"}},"parallel_tool_calls":false,"stream_options":{"include_obfuscation":false}})";
    seen = {};
    CHECK(tool_client->chat_completions(tool_client.get(), tools.data(),
                                        tools.size(), output::send, &seen,
                                        &info, &error) == AILO_OK);
    valid_sse(seen.bytes, false);
    CHECK(info.run.finish_reason == AILO_FINISH_TOOL_CALLS);
    CHECK(tool_field(seen.bytes, "name") == "lookup" &&
          tool_field(seen.bytes, "arguments") ==
              "{\"text\":\"" + std::string(32, 'a') + "\"}");
    const std::string snow =
        R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":false,"stream":true,"max_completion_tokens":64,"temperature":0,"logprobs":true,"logit_bias":{"37":100,"229":100,"155":100,"134":100,"2":100},"response_format":{"type":"json_schema","json_schema":{"name":"Snow","schema":{"type":"object","properties":{"snow":{"const":"☃"}},"required":["snow"],"additionalProperties":false},"strict":true}},"stream_options":{"include_obfuscation":false}})";
    seen = {};
    CHECK(receiver->chat_completions(receiver.get(), snow.data(), snow.size(),
                                     output::send, &seen, &info,
                                     &error) == AILO_OK);
    valid_sse(seen.bytes, false);
    CHECK(seen.bytes.find("[226]") != std::string::npos &&
          seen.bytes.find("[152]") != std::string::npos &&
          seen.bytes.find("[131]") != std::string::npos);
    const char *thinking =
        "{% for m in messages %}{{m.role}}:{% if m.reasoning_content is "
        "defined %}<think>{{m.reasoning_content}}</think>{% endif "
        "%}{{m.content}}|{% endfor %}{% if add_generation_prompt "
        "%}assistant:{% if enable_thinking %}<think>{% endif %}{% endif %}";
    std::string thinking_path = std::string(argv[1]) + "-reasoning";
    auto reasoning = create(thinking_path.c_str(), nullptr, false, thinking);
    const std::string thought =
        R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":false,"stream":true,"max_completion_tokens":32,"temperature":0,"logprobs":true,"logit_bias":{"260":100,"2":80},"response_format":{"type":"json_schema","json_schema":{"name":"Answer","schema":{"const":{}}}},"stream_options":{"include_obfuscation":false}})";
    seen = {};
    CHECK(reasoning->chat_completions(reasoning.get(), thought.data(),
                                      thought.size(), output::send, &seen,
                                      &info, &error) == AILO_OK);
    valid_sse(seen.bytes, false);
    CHECK(info.run.usage.reasoning_tokens.lo > 0 &&
          seen.bytes.find("<think>") == std::string::npos &&
          seen.bytes.find("</think>") == std::string::npos &&
          seen.bytes.find("\"token\":\"r\"") == std::string::npos);
    std::string diverse =
        R"({"model":"local-model","messages":[{"role":"user","content":"Hi"}],"store":false,"max_completion_tokens":64,"temperature":1,"top_p":1,"seed":7,"logprobs":true,"logit_bias":{"100":-100)";
    for (unsigned id = 101; id <= 125; ++id)
      diverse += ",\"" + std::to_string(id) + "\":100";
    diverse += "}}";
    seen = {};
    CHECK(receiver->chat_completions(receiver.get(), diverse.data(),
                                     diverse.size(), output::send, &seen, &info,
                                     &error) == AILO_OK);
    valid_json(seen.bytes);
    CHECK(seen.bytes.find("\"logprob\":-9999") != std::string::npos &&
          seen.bytes.find("\"top_logprobs\":[]") != std::string::npos);
    auto seeded = diverse;
    seeded.replace(seeded.find("\"seed\":7"), std::strlen("\"seed\":7"),
                   "\"seed\":4294967294");
    std::string previous_choices;
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
      seen = {};
      CHECK(receiver->chat_completions(receiver.get(), seeded.data(),
                                       seeded.size(), output::send, &seen,
                                       &info, &error) == AILO_OK);
      const auto choices = seen.bytes.find("\"choices\":[");
      CHECK(choices != std::string::npos);
      if (attempt)
        CHECK(seen.bytes.substr(choices) == previous_choices);
      else
        previous_choices = seen.bytes.substr(choices);
    }
    repository repo;
    auto api = ailo_openai_default_config();
    api.repository = &repo.api;
    api.namespace_id = "tenant-A";
    auto retained = create(argv[1], &api);
    // Omitted/null/false store does not reserve or publish a Chat record.
    // Assert it through the public streaming method with a configured provider.
    auto default_chat = ordinary;
    default_chat.erase(default_chat.find("\"store\":false,"),
                       std::strlen("\"store\":false,"));
    for (const auto &store : {std::string(), std::string("\"store\":null,"),
                              std::string("\"store\":false,")}) {
      const auto request = "{" + store + default_chat.substr(1);
      seen = {};
      seen.info = &info;
      CHECK(retained->chat_completions(retained.get(), request.data(),
                                       request.size(), output::send, &seen,
                                       &info, &error) == AILO_OK &&
            !info.stored && repo.reserves == 0 && repo.records.empty());
      valid_sse(seen.bytes, false);
    }
    char *advertised = nullptr;
    CHECK(retained->capabilities(retained.get(), &advertised, &error) ==
          AILO_OK);
    std::unique_ptr<char, decltype(&ailo_string_free)> caps(advertised,
                                                            ailo_string_free);
    CHECK(std::strstr(caps.get(), "\"chat_completions\":true") &&
          std::strstr(caps.get(), "\"responses\":true") &&
          std::strstr(caps.get(), "\"retained_chat_records\":true"));
    std::string stored = ordinary;
    stored.insert(stored.size() - 1, ",\"metadata\":{\"ticket\":\"T-1\"}");
    flag = stored.find("\"store\":false");
    stored.replace(flag, std::strlen("\"store\":false"), "\"store\":true");
    seen = {};
    seen.info = &info;
    CHECK(retained->chat_completions(retained.get(), stored.data(),
                                     stored.size(), output::send, &seen, &info,
                                     &error) == AILO_OK);
    CHECK(seen.first && info.stored && repo.commits == 1 &&
          repo.records.size() == 1);
    CHECK(repo.records.begin()->second.expires.hi == 0 &&
          repo.records.begin()->second.created.hi == 0 &&
          repo.records.begin()->second.expires.lo ==
              repo.records.begin()->second.created.lo + 2592000);
    valid_json(repo.records.begin()->second.parts[AILO_RECORD_METADATA]);
    CHECK(repo.records.begin()->second.parts[AILO_RECORD_METADATA].find(
              "T-1") != std::string::npos);
    const std::string id = info.id;
    output retrieved;
    CHECK(retained->chat_retrieve(retained.get(), id.c_str(), 0, output::send,
                                  &retrieved, &info, &error) == AILO_OK);
    valid_json(retrieved.bytes);
    CHECK(retrieved.bytes.find("aaaaaaaa") != std::string::npos &&
          repo.opens == repo.closes);
    retrieved = {};
    CHECK(retained->chat_retrieve(retained.get(), id.c_str(), 1, output::send,
                                  &retrieved, &info, &error) == AILO_OK);
    valid_json(retrieved.bytes);
    CHECK(retrieved.bytes.find("Hi") != std::string::npos);
    api.namespace_id = "tenant-B";
    auto isolated = create(argv[1], &api);
    retrieved = {};
    CHECK(isolated->chat_retrieve(isolated.get(), id.c_str(), 0, output::send,
                                  &retrieved, &info,
                                  &error) == AILO_NOT_FOUND &&
          info.http_status == 404 && !info.started);
    for (int fail : {1, 2, 3}) {
      repo.fail = fail;
      seen = {};
      const unsigned before = repo.aborts;
      auto status = retained->chat_completions(retained.get(), stored.data(),
                                               stored.size(), output::send,
                                               &seen, &info, &error);
      CHECK(status == (fail == 1 ? AILO_OUT_OF_RANGE : AILO_IO_FAILED) &&
            repo.aborts == before + 1 && !info.stored &&
            seen.bytes.find("[DONE]") == std::string::npos);
      if (fail < 3)
        CHECK(info.run.usage.completion_tokens.lo == 0 && !info.started);
      else
        CHECK(info.run.usage.completion_tokens.lo == 8 &&
              seen.bytes.find("\"finish_reason\":\"length\"") ==
                  std::string::npos);
    }
    repo.fail = 0;
    unsigned aborted = repo.aborts, committed = repo.commits;
    seen = {};
    seen.info = &info;
    seen.action = 0;
    CHECK(retained->chat_completions(retained.get(), stored.data(),
                                     stored.size(), output::send, &seen, &info,
                                     &error) == AILO_CANCELLED &&
          !info.stored && repo.aborts == aborted + 1 &&
          repo.commits == committed);
    aborted = repo.aborts;
    seen = {};
    repo.cancel_during_output = retained.get();
    CHECK(retained->chat_completions(retained.get(), stored.data(),
                                     stored.size(), output::send, &seen, &info,
                                     &error) == AILO_CANCELLED &&
          !info.stored && repo.aborts == aborted + 1 &&
          repo.commits == committed &&
          seen.bytes.find("[DONE]") == std::string::npos);
    repo.cancel_during_output = nullptr;
    seen = {};
    seen.info = &info;
    seen.cancel_after_commit = true;
    CHECK(retained->chat_completions(retained.get(), stored.data(),
                                     stored.size(), output::send, &seen, &info,
                                     &error) == AILO_CANCELLED &&
          info.stored && repo.commits == committed + 1);
    CHECK(repo.records.erase(std::string("tenant-A/") + info.id) == 1);
    repo.records.begin()->second.expires = ailo_u64_from_ulong(1);
    retrieved = {};
    CHECK(retained->chat_retrieve(retained.get(), id.c_str(), 0, output::send,
                                  &retrieved, &info,
                                  &error) == AILO_NOT_FOUND &&
          repo.opens == repo.closes && !info.started);
    CHECK(retained->chat_delete(retained.get(), id.c_str(), output::send,
                                &retrieved, &info, &error) == AILO_NOT_FOUND &&
          !info.started && repo.opens == repo.closes);
    repo.records.begin()->second.expires = ailo_u64_from_ulong(0);
    repo.cancel_during_open = retained.get();
    CHECK(retained->chat_delete(retained.get(), id.c_str(), output::send,
                                &retrieved, &info, &error) == AILO_CANCELLED &&
          !info.started && repo.records.size() == 1 &&
          repo.opens == repo.closes);
    repo.cancel_during_open = nullptr;
    CHECK(retained->chat_delete(retained.get(), id.c_str(), output::send,
                                &retrieved, &info, &error) == AILO_OK &&
          repo.records.empty());
    valid_json(retrieved.bytes);
    const std::string parallel_input =
        R"({"model":"local-model","store":true,"temperature":0,"max_completion_tokens":2,"messages":[{"role":"user","content":"Hi"},{"role":"assistant","content":"Checking."},{"role":"assistant","content":null,"tool_calls":[{"id":"call_a","type":"function","function":{"name":"lookup","arguments":"{}"}},{"id":"call_b","type":"function","function":{"name":"lookup","arguments":"{}"}}]},{"role":"tool","tool_call_id":"call_a","content":"First"},{"role":"tool","tool_call_id":"call_b","content":"Second"},{"role":"user","content":"Continue"}]})";
    auto retained_tools = create(tool_path.c_str(), &api, false, tool_source);
    seen = {};
    CHECK(retained_tools->chat_completions(retained_tools.get(),
                                           parallel_input.data(),
                                           parallel_input.size(), output::send,
                                           &seen, &info, &error) == AILO_OK &&
          info.stored);
    const std::string parallel_id = info.id;
    retrieved = {};
    CHECK(retained_tools->chat_retrieve(retained_tools.get(),
                                        parallel_id.c_str(), 1, output::send,
                                        &retrieved, &info, &error) == AILO_OK);
    CHECK(string_at(retrieved.bytes, {"1", "content", "0", "text"}) ==
              "Checking." &&
          string_at(retrieved.bytes, {"2", "tool_calls", "0", "id"}) ==
              "call_a" &&
          string_at(retrieved.bytes, {"2", "tool_calls", "1", "id"}) ==
              "call_b" &&
          string_at(retrieved.bytes, {"3", "role"}) == "tool");
    CHECK(retained_tools->chat_delete(retained_tools.get(), parallel_id.c_str(),
                                      output::send, &retrieved, &info,
                                      &error) == AILO_OK &&
          repo.records.empty());
    api.repository = nullptr;
    api.namespace_id = nullptr;
    api.zero_data_retention = 1;
    auto zdr = create(argv[1], &api);
    seen = {};
    CHECK(zdr->chat_completions(zdr.get(), stored.data(), stored.size(),
                                output::send, &seen, &info,
                                &error) == AILO_OK &&
          !info.stored);
    // Repository admission happens before attempting a lazy model load.
    auto absent = create("/missing/never-loaded.gguf", nullptr, true);
    seen = {};
    CHECK(absent->chat_completions(absent.get(), stored.data(), stored.size(),
                                   output::send, &seen, &info,
                                   &error) != AILO_OK &&
          !info.started && !info.run.usage.completion_tokens.lo);
    // Responses exercises the same native producer and durable repository.
    const std::string response_request =
        R"({"input":"Hi","store":false,"stream":true,"max_output_tokens":8,"temperature":0,"include":["message.output_text.logprobs"],"top_logprobs":2,"stream_options":{"include_obfuscation":false}})";
    seen = {};
    seen.info = &info;
    seen.receiver = receiver.get();
    seen.response_mode = true;
    CHECK(receiver->responses(receiver.get(), response_request.data(),
                              response_request.size(), output::send, &seen,
                              &info, &error) == AILO_OK);
    auto events = response_frames(seen.bytes);
    CHECK(seen.first && seen.busy && !info.stored &&
          info.run.usage.completion_tokens.lo == 8 &&
          events.front().first == "response.created" &&
          events.back().first == "response.incomplete");
    std::string deltas;
    for (const auto &e : events) {
      if (e.first == "response.output_text.delta")
        deltas += string_at(e.second, {"delta"});
      if (e.first == "response.output_text.delta" ||
          e.first == "response.output_text.done")
        CHECK(e.second.find("\"bytes\":") == std::string::npos);
      if (e.first == "response.content_part.done")
        CHECK(e.second.find("\"bytes\":[97]") != std::string::npos);
    }
    CHECK(deltas == "aaaaaaaa" &&
          string_at(events.back().second, {"response", "output", "0", "content",
                                           "0", "text"}) == deltas);
    CHECK(events.back().second.find("\"top_logprobs\":[{") !=
              std::string::npos &&
          events.back().second.find("\"reason\":\"max_output_tokens\"") !=
              std::string::npos);
    const std::string response_snow =
        R"({"input":"Hi","store":false,"max_output_tokens":32,"temperature":0,"text":{"format":{"type":"json_schema","name":"Snow","schema":{"const":"☃"},"strict":true}},"include":["message.output_text.logprobs"],"top_logprobs":3})";
    seen = {};
    CHECK(receiver->responses(receiver.get(), response_snow.data(),
                              response_snow.size(), output::send, &seen, &info,
                              &error) == AILO_OK);
    CHECK(string_at(seen.bytes, {"output", "0", "content", "0", "text"}) ==
          "\"☃\"");
    for (const char *bytes : {"[226]", "[152]", "[131]"})
      CHECK(seen.bytes.find(std::string(R"("token":"�","bytes":)") + bytes) !=
            std::string::npos);
    const auto alternatives = seen.bytes.find(R"("top_logprobs":[{)");
    CHECK(alternatives != std::string::npos &&
          seen.bytes.find(R"("bytes":[)", alternatives) <
              seen.bytes.find("}", alternatives));
    // Replay the service's own diagnostics, including more than 32,768 JSON
    // object members, without admitting them into the model prompt.
    const std::string many_logprobs =
        R"({"input":"Hi","store":false,"max_output_tokens":850,"temperature":0,"include":["message.output_text.logprobs"],"top_logprobs":20})";
    seen = {};
    CHECK(receiver->responses(receiver.get(), many_logprobs.data(),
                              many_logprobs.size(), output::send, &seen, &info,
                              &error) == AILO_OK);
    const size_t first = seen.bytes.find("\"output\":[");
    CHECK(first != std::string::npos);
    const size_t end = seen.bytes.find("],\"parallel_tool_calls\":", first);
    CHECK(end != std::string::npos);
    const auto recorded = seen.bytes.substr(first + 10, end - first - 10);
    size_t pairs = 0;
    for (size_t pos = recorded.find("\"logprob\":"); pos != std::string::npos;
         pos = recorded.find("\"logprob\":", pos + 1))
      ++pairs;
    CHECK(pairs > 16384);
    const auto long_replay =
        std::string(R"({"input":[{"role":"user","content":"Hi"},)") + recorded +
        R"(,{"role":"user","content":"Continue"}],"store":false,"temperature":0,"max_output_tokens":2})";
    seen = {};
    CHECK(receiver->responses(receiver.get(), long_replay.data(),
                              long_replay.size(), output::send, &seen, &info,
                              &error) == AILO_OK);
    auto invalid_bytes = long_replay;
    const std::string byte_field = R"("bytes":[)";
    const auto byte_at = invalid_bytes.find(byte_field);
    CHECK(byte_at != std::string::npos);
    const auto first_byte = byte_at + byte_field.size();
    const auto byte_end = invalid_bytes.find_first_of(",]", first_byte);
    CHECK(byte_end != std::string::npos);
    invalid_bytes.replace(first_byte, byte_end - first_byte, "256");
    seen = {};
    CHECK(receiver->responses(receiver.get(), invalid_bytes.data(),
                              invalid_bytes.size(), output::send, &seen, &info,
                              &error) == AILO_INVALID_ARGUMENT &&
          !info.started && seen.bytes.empty());
    for (int action : {0, -1}) {
      seen = {};
      seen.info = &info;
      seen.response_mode = true;
      seen.action = action;
      CHECK(receiver->responses(receiver.get(), response_request.data(),
                                response_request.size(), output::send, &seen,
                                &info, &error) ==
            (action ? AILO_SINK_FAILED : AILO_CANCELLED));
      CHECK(info.run.usage.completion_tokens.lo == 1 &&
            seen.bytes.find("event: response.incomplete") ==
                std::string::npos &&
            seen.bytes.find("event: response.completed") == std::string::npos);
    }
    std::string response_padded = response_request;
    response_padded.replace(
        response_padded.find("\"include_obfuscation\":false"),
        std::strlen("\"include_obfuscation\":false"),
        "\"include_obfuscation\":true");
    seen = {};
    CHECK(receiver->responses(receiver.get(), response_padded.data(),
                              response_padded.size(), output::send, &seen,
                              &info, &error) == AILO_OK);
    response_frames(seen.bytes, true);
    const std::string structured =
        R"({"input":"Hi","store":false,"max_output_tokens":32,"temperature":0,"text":{"format":{"type":"json_schema","name":"Answer","schema":{"const":{}},"strict":true}}})";
    seen = {};
    CHECK(receiver->responses(receiver.get(), structured.data(),
                              structured.size(), output::send, &seen, &info,
                              &error) == AILO_OK);
    valid_json(seen.bytes);
    CHECK(string_at(seen.bytes, {"status"}) == "completed" &&
          string_at(seen.bytes, {"output", "0", "content", "0", "text"}) ==
              "{}");
    seen = {};
    CHECK(limited->responses(limited.get(), response_request.data(),
                             response_request.size(), output::send, &seen,
                             &info, &error) == AILO_OUT_OF_RANGE);
    CHECK(seen.bytes.find("event: response.failed") != std::string::npos &&
          seen.bytes.find("event: response.incomplete") == std::string::npos);
    const std::string response_tools =
        R"({"input":"Hi","store":false,"stream":true,"max_output_tokens":64,"temperature":0,"tools":[{"type":"function","name":"lookup","strict":true,"parameters":{"type":"object","properties":{"text":{"const":"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"}},"required":["text"],"additionalProperties":false}}],"tool_choice":{"type":"function","name":"lookup"},"parallel_tool_calls":false,"stream_options":{"include_obfuscation":false}})";
    seen = {};
    CHECK(tool_client->responses(tool_client.get(), response_tools.data(),
                                 response_tools.size(), output::send, &seen,
                                 &info, &error) == AILO_OK);
    const char *args_done = "event: response.function_call_arguments.done";
    CHECK(seen.bytes.find(args_done) != std::string::npos);
    // The fixture can sample the envelope's final brace and </call> in one
    // token. Extend the marker so the budget expires inside the closing syntax.
    auto long_close = std::string(tool_source);
    const std::string closing_marker = "</call>";
    long_close.insert(long_close.find(closing_marker) + closing_marker.size(),
                      80, '~');
    auto truncated_tools =
        create(tool_path.c_str(), nullptr, false, long_close.c_str());
    seen = {};
    seen.info = &info;
    CHECK(truncated_tools->responses(truncated_tools.get(),
                                     response_tools.data(),
                                     response_tools.size(), output::send, &seen,
                                     &info, &error) == AILO_OK);
    events = response_frames(seen.bytes);
    deltas.clear();
    unsigned fragments = 0;
    bool call_added = false;
    for (const auto &e : events) {
      if (e.first == "response.output_item.added" &&
          string_at(e.second, {"item", "type"}) == "function_call") {
        CHECK(string_at(e.second, {"item", "name"}) == "lookup");
        call_added = true;
      }
      if (e.first == "response.function_call_arguments.delta") {
        CHECK(call_added);
        deltas += string_at(e.second, {"delta"});
        ++fragments;
      }
    }
    CHECK(seen.first_argument_at > 0 &&
          seen.first_argument_at < info.run.usage.completion_tokens.lo);
    CHECK(seen.bytes.find(args_done) == std::string::npos);
    CHECK(fragments > 1 &&
          deltas == "{\"text\":\"" + std::string(32, 'a') + "\"}" &&
          string_at(events.back().second,
                    {"response", "output", "0", "name"}) == "lookup" &&
          string_at(events.back().second,
                    {"response", "output", "0", "status"}) == "incomplete" &&
          events.back().first == "response.incomplete");
    const std::string response_thought =
        R"({"input":"Hi","store":false,"stream":true,"max_output_tokens":8,"temperature":0,"stream_options":{"include_obfuscation":false}})";
    seen = {};
    CHECK(reasoning->responses(reasoning.get(), response_thought.data(),
                               response_thought.size(), output::send, &seen,
                               &info, &error) == AILO_OK);
    events = response_frames(seen.bytes);
    CHECK(info.run.usage.reasoning_tokens.lo > 0 &&
          seen.bytes.find("event: response.reasoning_text.delta") !=
              std::string::npos &&
          seen.bytes.find("<think>") == std::string::npos &&
          string_at(events.back().second,
                    {"response", "output", "0", "type"}) == "reasoning");
    api.repository = &repo.api;
    api.namespace_id = "tenant-A";
    api.zero_data_retention = 0;
    auto responses = create(argv[1], &api);
    std::string stored_response =
        R"({"input":"Hi","instructions":"Only this request","stream":true,"max_output_tokens":2,"temperature":0,"metadata":{"ticket":"R-1"},"include":["message.output_text.logprobs"],"top_logprobs":2,"stream_options":{"include_obfuscation":false}})";
    seen = {};
    CHECK(responses->responses(responses.get(), stored_response.data(),
                               stored_response.size(), output::send, &seen,
                               &info, &error) == AILO_OK &&
          info.stored);
    const std::string response_id = info.id;
    auto &saved = repo.records.at(
        repository::key("tenant-A", AILO_RECORD_RESPONSE, response_id.c_str()));
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    CHECK(saved.expires.lo >= now + 2591995 &&
          saved.expires.lo <= now + 2592005);
    CHECK(saved.parts[AILO_RECORD_INPUT].find("Only this request") ==
              std::string::npos &&
          saved.parts[AILO_RECORD_METADATA].find("R-1") != std::string::npos);
    responses.reset();
    responses = create(argv[1], &api);
    retrieved = {};
    CHECK(responses->response_retrieve(responses.get(), response_id.c_str(),
                                       output::send, &retrieved, &info,
                                       &error) == AILO_OK &&
          retrieved.bytes == saved.parts[AILO_RECORD_OUTPUT]);
    unsigned calls = 0;
    repo.ignore_rejection = true;
    CHECK(responses->response_retrieve(
              responses.get(), response_id.c_str(),
              [](void *u, const void *, size_t) {
                ++*static_cast<unsigned *>(u);
                return 0;
              },
              &calls, &info, &error) == AILO_CANCELLED &&
          calls == 1 && repo.opens == repo.closes);
    repo.ignore_rejection = false;
    retrieved = {};
    CHECK(isolated->response_retrieve(isolated.get(), response_id.c_str(),
                                      output::send, &retrieved, &info,
                                      &error) == AILO_NOT_FOUND &&
          !info.started);
    const auto deadline = saved.expires;
    saved.expires = ailo_u64_from_ulong(1);
    CHECK(responses->response_delete(responses.get(), response_id.c_str(),
                                     output::send, &retrieved, &info,
                                     &error) == AILO_NOT_FOUND &&
          !info.started && repo.opens == repo.closes);
    saved.expires = deadline;
    const std::string chained =
        "{\"previous_response_id\":\"" + response_id +
        "\",\"input\":\"Next\",\"max_output_tokens\":2,\"temperature\":0}";
    const auto original_input = saved.parts[AILO_RECORD_INPUT];
    saved.parts[AILO_RECORD_INPUT] =
        "{\"ailo_model_identity\":\"wrong\",\"input\":[]}";
    auto before_failed_lookup = repo.aborts;
    seen = {};
    CHECK(responses->responses(responses.get(), chained.data(), chained.size(),
                               output::send, &seen, &info,
                               &error) == AILO_INVALID_ARGUMENT &&
          !info.started && repo.aborts == before_failed_lookup + 1);
    saved.parts[AILO_RECORD_INPUT] = original_input;
    repo.fail_output_read = true;
    seen = {};
    CHECK(responses->responses(responses.get(), chained.data(), chained.size(),
                               output::send, &seen, &info, &error) == AILO_OK &&
          info.stored);
    repo.fail_output_read = false;
    const std::string child_id = info.id;
    const auto &child = repo.records.at(
        repository::key("tenant-A", AILO_RECORD_RESPONSE, child_id.c_str()));
    CHECK(child.parts[AILO_RECORD_INPUT].find("Hi") != std::string::npos &&
          child.parts[AILO_RECORD_INPUT].find("Next") != std::string::npos &&
          child.parts[AILO_RECORD_INPUT].find("Only this request") ==
              std::string::npos);
    for (int fail : {1, 2, 3}) {
      repo.fail = fail;
      auto before = repo.aborts;
      seen = {};
      CHECK(responses->responses(responses.get(), stored_response.data(),
                                 stored_response.size(), output::send, &seen,
                                 &info, &error) ==
            (fail == 1 ? AILO_OUT_OF_RANGE : AILO_IO_FAILED));
      CHECK(repo.aborts == before + 1 && !info.stored &&
            seen.bytes.find("event: response.incomplete") == std::string::npos);
    }
    failed_response_transport(responses.get(), stored_response);
    repo.fail = 0;
    const auto prior_responses_commits = repo.commits;
    const auto prior_responses_aborts = repo.aborts;
    seen = {};
    repo.cancel_during_output = responses.get();
    CHECK(responses->responses(responses.get(), stored_response.data(),
                               stored_response.size(), output::send, &seen,
                               &info, &error) == AILO_CANCELLED &&
          !info.stored && repo.aborts == prior_responses_aborts + 1 &&
          repo.commits == prior_responses_commits &&
          seen.bytes.find("event: response.incomplete") == std::string::npos);
    repo.cancel_during_output = nullptr;
    seen = {};
    seen.info = &info;
    seen.cancel_after_commit = true;
    CHECK(responses->responses(responses.get(), stored_response.data(),
                               stored_response.size(), output::send, &seen,
                               &info, &error) == AILO_CANCELLED &&
          info.stored);
    retrieved = {};
    repo.cancel_during_open = responses.get();
    CHECK(responses->response_delete(responses.get(), response_id.c_str(),
                                     output::send, &retrieved, &info,
                                     &error) == AILO_CANCELLED &&
          !info.started && repo.opens == repo.closes);
    repo.cancel_during_open = nullptr;
    CHECK(responses->response_delete(responses.get(), response_id.c_str(),
                                     output::send, &retrieved, &info,
                                     &error) == AILO_OK);
    retrieved = {};
    CHECK(responses->response_retrieve(responses.get(), response_id.c_str(),
                                       output::send, &retrieved, &info,
                                       &error) == AILO_NOT_FOUND &&
          info.http_status == 404 && !info.started);
    // The child owns accumulated lineage; deleting its parent does not erase
    // it.
    const std::string grandchild = "{\"previous_response_id\":\"" + child_id +
                                   "\",\"input\":\"Again\",\"store\":false,"
                                   "\"max_output_tokens\":2,\"temperature\":0}";
    seen = {};
    CHECK(responses->responses(responses.get(), grandchild.data(),
                               grandchild.size(), output::send, &seen, &info,
                               &error) == AILO_OK &&
          !info.stored && repo.opens == repo.closes);
    seen = {};
    CHECK(absent->responses(absent.get(), stored_response.data(),
                            stored_response.size(), output::send, &seen, &info,
                            &error) == AILO_IO_FAILED &&
          !info.started && !info.stored);
    seen = {};
    CHECK(zdr->responses(zdr.get(), stored_response.data(),
                         stored_response.size(), output::send, &seen, &info,
                         &error) == AILO_OK &&
          !info.stored);
    std::puts(
        "Public Chat/Responses JSON/SSE, first-token delivery, terminal "
        "repeats, "
        "logprobs/tools/reasoning, storage/lineage, namespace/expiry, failures "
        "and ZDR: passed");
  } catch (const std::exception &e) {
    std::fprintf(stderr, "openai chat: %s (%s)\n", e.what(), error.message);
    return 1;
  }
}
