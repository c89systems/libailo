#include "ailo_store_internal.hpp"
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <lc/lc.h>
#include <mutex>
#include <pthread.h>
#include <sys/stat.h>
#include <thread>
#include <time.h>
#include <utility>

using namespace ailo::client;
namespace fs = std::filesystem;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw std::runtime_error(std::string("line ") +                          \
                               std::to_string(__LINE__) + ": " #x);            \
  } while (0)
namespace {
std::atomic<bool> fail_marker{false};
std::atomic<ailo_client *> cancel_marker{nullptr};
thread_local std::function<void()> after_marker_acquire;
thread_local std::function<void()> after_marker_stage;
thread_local std::function<void()> before_marker_release;
thread_local time_t pouch_wall_clock;
thread_local decltype(lc_lease::update) marker_update;
thread_local decltype(lc_lease::release) marker_release;
thread_local lc_client *marker_client;
thread_local bool fail_marker_observation;
thread_local std::string unobservable_marker;
enum class release_fault {
  none,
  fail_before_commit,
  rollback,
  fail_after_commit,
  unresolved
};
thread_local release_fault marker_release_fault = release_fault::none;
thread_local bool roll_back_gc_alias = false;
thread_local decltype(lc_lease::remove) gc_remove;
thread_local decltype(lc_lease::release) gc_release;
thread_local lc_client *gc_client;
thread_local std::string gc_key;
thread_local unsigned payload_leases = 0;
thread_local bool measure_maintenance_gets = false;
thread_local size_t maintenance_index_gets = 0;
using acquire_fn = decltype(lc_client::acquire);
using get_fn = decltype(lc_client::get_in_namespace);
struct client_methods {
  acquire_fn acquire;
  get_fn get;
  decltype(lc_client::describe) describe;
};
std::mutex method_mutex;
std::map<lc_client *, client_methods> client_functions;
client_methods client_originals(lc_client *client) {
  std::lock_guard<std::mutex> lock(method_mutex);
  return client_functions.at(client);
}
int get(lc_client *c, const char *ns, const char *key, const lc_get_opts *opts,
        lc_sink *dst, lc_get_res *out, lc_error *error) {
  const auto status =
      client_originals(c).get(c, ns, key, opts, dst, out, error);
  if (measure_maintenance_gets && std::string_view(ns) == "ailo-index" &&
      status == LC_OK && !out->no_content)
    ++maintenance_index_gets;
  return status;
}
int describe(lc_client *c, const lc_describe_req *req, lc_describe_res *out,
             lc_error *error) {
  if (req->key == unobservable_marker) {
    unobservable_marker.clear();
    return lc_error_set(error, LC_ERR_TRANSPORT, 0,
                        "injected Pouch observation failure", nullptr, nullptr,
                        nullptr);
  }
  return client_originals(c).describe(c, req, out, error);
}
int acquire(lc_client *c, const lc_acquire_req *r, lc_lease **out,
            lc_error *e) {
  const auto rc = client_originals(c).acquire(c, r, out, e);
  if (rc != LC_OK)
    return rc;
  const std::string_view key(r->key);
  if (key.substr(0, 2) == "b-")
    ++payload_leases;
  if (roll_back_gc_alias && key.substr(0, 2) == "a-") {
    gc_client = c;
    gc_remove = (*out)->remove;
    gc_release = (*out)->release;
    (*out)->remove = [](lc_lease *lease, const lc_remove_req *req,
                        lc_error *error) {
      const auto status = gc_remove(lease, req, error);
      if (status == LC_OK && std::exchange(roll_back_gc_alias, false)) {
        gc_key = lease->key;
        // Expired Pouch leases can roll back a staged removal and still
        // return success. Reproduce that result without waiting for expiry.
        lease->release = [](lc_lease *lease, const lc_release_req *,
                            lc_error *error) {
          lc_release_req rollback{};
          rollback.rollback = 1;
          return gc_release(lease, &rollback, error);
        };
      }
      return status;
    };
  }
  if (key.substr(0, 2) == "c-") {
    if (std::exchange(fail_marker_observation, false))
      unobservable_marker = key;
    if (auto callback = std::exchange(after_marker_acquire, {}))
      callback();
    if (auto *client = cancel_marker.exchange(nullptr))
      ailo_client_cancel(client);
    if (fail_marker.exchange(false))
      (*out)->update = [](lc_lease *, lc_source *, const lc_update_opts *,
                          lc_error *e) {
        return lc_error_set(e, LC_ERR_TRANSPORT, 0,
                            "injected commit write failure", nullptr, nullptr,
                            nullptr);
      };
    if (after_marker_stage) {
      marker_update = (*out)->update;
      (*out)->update = [](lc_lease *lease, lc_source *src,
                          const lc_update_opts *opts, lc_error *error) {
        const auto status = marker_update(lease, src, opts, error);
        if (status == LC_OK)
          if (auto callback = std::exchange(after_marker_stage, {}))
            callback();
        return status;
      };
    }
    if (before_marker_release || marker_release_fault != release_fault::none) {
      marker_client = c;
      marker_release = (*out)->release;
      (*out)->release = [](lc_lease *lease, const lc_release_req *req,
                           lc_error *error) {
        if (marker_release_fault == release_fault::unresolved) {
          if (req && req->rollback) {
            marker_release_fault = release_fault::none;
            return lc_error_set(error, LC_ERR_TRANSPORT, 0,
                                "injected Pouch rollback refusal", nullptr,
                                nullptr, nullptr);
          }
          return lc_error_set(error, LC_ERR_TRANSPORT, 0,
                              "injected unresolved Pouch release", nullptr,
                              nullptr, nullptr);
        }
        if (req && req->rollback)
          return marker_release(lease, req, error);
        if (auto callback = std::exchange(before_marker_release, {}))
          callback();
        const auto mode =
            std::exchange(marker_release_fault, release_fault::none);
        if (mode == release_fault::fail_before_commit)
          return lc_error_set(error, LC_ERR_TRANSPORT, 0,
                              "injected Pouch release failure", nullptr,
                              nullptr, nullptr);
        if (mode == release_fault::rollback) {
          lc_release_req rollback{};
          rollback.rollback = 1;
          return marker_release(lease, &rollback, error);
        }
        if (mode == release_fault::fail_after_commit) {
          // Use the client operation to commit while retaining the local
          // handle, as required by the failed receiver-release contract.
          lc_release_op request{};
          request.lease = {lease->ns, lease->key, lease->lease_id,
                           lease->txn_id, lease->fencing_token};
          lc_release_res result{};
          const auto status =
              marker_client->release(marker_client, &request, &result, error);
          lc_release_res_cleanup(&result);
          if (status != LC_OK)
            return status;
          return lc_error_set(error, LC_ERR_TRANSPORT, 0,
                              "injected error after Pouch commit", nullptr,
                              nullptr, nullptr);
        }
        return marker_release(lease, req, error);
      };
    }
  }
  return rc;
}
struct repository {
  ailo_record_repository api{};
  std::shared_ptr<void> owner;
  explicit repository(
      const ailo_openai_config &c = ailo_openai_default_config(),
      std::function<uint64_t()> clock = {})
      : owner(default_repository(c, api, std::move(clock))) {}
  uint64_t expiry(const char *id) {
    void *r = nullptr;
    ailo_u64 expiry{};
    CHECK(api.open(api.user_data, "tenant", AILO_RECORD_CONVERSATION, id, &r,
                   &expiry, nullptr) == AILO_OK);
    close(r);
    return ailo::detail::to_native(expiry);
  }
  void *reserve(const char *id, const char *ns = "tenant", uint64_t expiry = 0,
                ailo_record_protocol protocol = AILO_RECORD_RESPONSE) {
    ailo_record_metadata m{ns,
                           id,
                           protocol,
                           ailo_u64_from_ulong(1),
                           ailo::detail::from_unsigned(expiry),
                           2 * 1024 * 1024};
    void *t = nullptr;
    CHECK(api.reserve(api.user_data, &m, &t, nullptr) == AILO_OK);
    return t;
  }
  void write(void *t, ailo_record_section part, const std::string &s) {
    for (size_t i = 0; i < s.size(); i += 173)
      CHECK(api.write(api.user_data, t, part, s.data() + i,
                      std::min(size_t(173), s.size() - i), nullptr) == AILO_OK);
  }
  void commit(void *t) {
    CHECK(api.commit(api.user_data, t, nullptr) == AILO_OK);
  }
  void *open(const char *id,
             ailo_record_protocol protocol = AILO_RECORD_RESPONSE,
             const char *ns = "tenant") {
    void *r = nullptr;
    ailo_u64 expiry{};
    CHECK(api.open(api.user_data, ns, protocol, id, &r, &expiry, nullptr) ==
          AILO_OK);
    return r;
  }
  bool missing(const char *id,
               ailo_record_protocol protocol = AILO_RECORD_RESPONSE,
               const char *ns = "tenant") {
    void *r = nullptr;
    ailo_u64 expiry{};
    return api.open(api.user_data, ns, protocol, id, &r, &expiry, nullptr) ==
               AILO_NOT_FOUND &&
           !r;
  }
  std::string read(void *r, ailo_record_section part = AILO_RECORD_OUTPUT) {
    std::string s;
    CHECK(api.read(
              api.user_data, r, part,
              [](void *u, const void *p, size_t n) {
                CHECK(n <= 32768);
                static_cast<std::string *>(u)->append(
                    static_cast<const char *>(p), n);
                return 1;
              },
              &s, nullptr) == AILO_OK);
    return s;
  }
  void close(void *r) { api.close(api.user_data, r); }
  void *conversation(const char *id, uint64_t revision = 0,
                     const ailo_record_metadata *response = nullptr) {
    ailo_conversation_change c{"tenant",
                               id,
                               revision ? AILO_CONVERSATION_APPEND
                                        : AILO_CONVERSATION_CREATE,
                               ailo::detail::from_unsigned(revision),
                               2 * 1024 * 1024,
                               response,
                               nullptr,
                               nullptr,
                               0};
    void *t = nullptr;
    CHECK(api.amend(api.user_data, &c, &t, nullptr) == AILO_OK);
    return t;
  }
  void state(void *t, unsigned revision) {
    write(t, AILO_RECORD_CONVERSATION_STATE,
          "{\"ailo_revision\":" + std::to_string(revision) +
              ",\"ailo_deleted\":false,\"ailo_rebuild\":false,\"input\":[],"
              "\"output\":[]}");
  }
};
std::string file(const fs::path &path) {
  std::ifstream f(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}
void mode(const fs::path &p, unsigned bits) {
  struct stat s{};
  CHECK(!stat(p.c_str(), &s) && (s.st_mode & 0777) == bits);
}
void nested_read(const fs::path &work) {
  const auto root = (work / "nested-read").string();
  const auto key = (work / "nested-read-key/pouch.key").string();
  auto policy = ailo_openai_default_config();
  policy.state_directory = root.c_str();
  policy.encryption_key_file = key.c_str();
  repository r(policy);
  struct layer {
    repository &repo;
    std::string expected;
    void *record = nullptr;
    layer *next = nullptr;
    bool read() {
      return repo.api.read(
                 repo.api.user_data, record, AILO_RECORD_OUTPUT,
                 [](void *user, const void *bytes, size_t count) {
                   const auto &self = *static_cast<const layer *>(user);
                   if (self.next && !self.next->read())
                     return -1;
                   return std::string_view(static_cast<const char *>(bytes),
                                           count) == self.expected
                              ? 1
                              : -1;
                 },
                 this, nullptr) == AILO_OK;
    }
  };
  std::vector<layer> layers;
  constexpr size_t depth = 6;
  layers.reserve(depth);
  for (size_t i = 0; i < depth; ++i) {
    const auto id = "nested-" + std::to_string(i);
    auto t = r.reserve(id.c_str());
    const auto body = "{\"text\":\"" + std::string(13000, 'a' + i) + "\"}";
    r.write(t, AILO_RECORD_OUTPUT, body);
    r.commit(t);
    layer *next = i ? &layers.back() : nullptr;
    layers.push_back({r, body, r.open(id.c_str()), next});
  }
  pthread_attr_t attr;
  CHECK(!pthread_attr_init(&attr));
  CHECK(!pthread_attr_setstacksize(&attr, 128 * 1024));
  pthread_t worker;
  const auto started = pthread_create(
      &worker, &attr,
      [](void *u) -> void * {
        return static_cast<layer *>(u)->read() ? u : nullptr;
      },
      &layers.back());
  pthread_attr_destroy(&attr);
  void *result = nullptr;
  CHECK(!started && !pthread_join(worker, &result) && result == &layers.back());
  for (const auto &test : layers)
    r.close(test.record);
}
void garbage_collection_retry(const fs::path &work) {
  const auto root = (work / "gc-retry").string();
  const auto key = (work / "gc-retry-key/pouch.key").string();
  auto policy = ailo_openai_default_config();
  policy.state_directory = root.c_str();
  policy.encryption_key_file = key.c_str();
  uint64_t now = 1;
  repository r(policy, [&] { return now; });
  auto tx = r.reserve("expired", "tenant", 2);
  const std::string body = R"({"id":"expired","text":"pinned"})";
  r.write(tx, AILO_RECORD_OUTPUT, body);
  r.commit(tx);
  auto pinned = r.open("expired");

  const auto alias_exists = [] {
    lc_sink sink{};
    sink.write = [](lc_sink *, const void *, size_t, lc_error *) { return 1; };
    lc_get_res result{};
    lc_error error{};
    const auto status =
        gc_client->get_in_namespace(gc_client, "ailo-index", gc_key.c_str(),
                                    nullptr, &sink, &result, &error);
    const bool present = !result.no_content;
    lc_get_res_cleanup(&result);
    lc_error_cleanup(&error);
    CHECK(status == LC_OK);
    return present;
  };
  now = 2;
  roll_back_gc_alias = true;
  bool removal_failed = false;
  try {
    collect_repository(r.owner);
  } catch (const std::exception &error) {
    CHECK(std::string_view(error.what()) ==
          "Pouch released a removal without publishing it");
    removal_failed = true;
  }
  CHECK(!roll_back_gc_alias && !gc_key.empty());
  CHECK(r.missing("expired") && alias_exists());
  collect_repository(r.owner);
  CHECK(!alias_exists());
  CHECK(removal_failed && r.read(pinned) == body);
  r.close(pinned);
  collect_repository(r.owner);
}
void checkpoint_limit(const fs::path &work, const char *model) {
  const auto root = (work / "checkpoint").string();
  const auto key = (work / "checkpoint-key/pouch.key").string();
  auto policy = ailo_openai_default_config();
  policy.namespace_id = "tenant";
  policy.state_directory = root.c_str();
  policy.encryption_key_file = key.c_str();
  repository r(policy);
  auto tx = r.conversation("bounded");
  r.write(
      tx, AILO_RECORD_OUTPUT,
      R"({"id":"bounded","object":"conversation","created_at":1,"metadata":{}})");
  // Place the boundary near the next append with one compacted input item.
  // The token is opaque to archive edits, which never run inference.
  std::string checkpoint =
      R"({"ailo_revision":1,"ailo_deleted":false,"ailo_rebuild":false,"input":[{"type":"compaction","id":"cmp_seed","encrypted_content":"opaque"}],"output":[)";
  for (unsigned i = 0; i < 4094; ++i) {
    if (i)
      checkpoint += ',';
    checkpoint += R"({"type":"message","role":"user","content":"hello"})";
  }
  checkpoint += "]}";
  r.write(tx, AILO_RECORD_CONVERSATION_STATE, checkpoint);
  r.commit(tx);
  auto config = ailo_client_default_config();
  config.openai = &policy;
  config.source.local_path = model;
  config.lazy = 1;
  ailo_client *raw = nullptr;
  CHECK(ailo_client_new(&config, &raw, nullptr) == AILO_OK);
  const std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)> client(
      raw, ailo_client_destroy);
  const auto sink = [](void *user, const void *data, size_t size) {
    static_cast<std::string *>(user)->append(static_cast<const char *>(data),
                                             size);
    return 1;
  };
  std::string output;
  ailo_api_info info{};
  const auto append = [&](const char *id) {
    const std::string input =
        std::string(R"({"items":[{"type":"message","id":")") + id +
        R"(","role":"user","content":"hello"}]})";
    output.clear();
    CHECK(ailo_client_conversation_items_create(
              client.get(), "bounded", input.data(), input.size(), sink,
              &output, &info, nullptr) == AILO_OK);
    CHECK(output.find(id) != std::string::npos);
  };
  const auto saved = [&] {
    auto snapshot = r.open("bounded", AILO_RECORD_CONVERSATION);
    const auto json = r.read(snapshot, AILO_RECORD_INPUT);
    r.close(snapshot);
    return json;
  };
  append("msg_at_limit");
  CHECK(saved().find("cmp_seed") != std::string::npos);
  append("msg_over_limit");
  CHECK(saved().find(R"("ailo_rebuild":true)") != std::string::npos);
  append("msg_after_limit");
  const std::string edit = R"({"metadata":{"status":"retained"}})";
  output.clear();
  CHECK(ailo_client_conversation_update(client.get(), "bounded", edit.data(),
                                        edit.size(), sink, &output, &info,
                                        nullptr) == AILO_OK);
  CHECK(output.find("retained") != std::string::npos);
  const std::string query = "{}";
  output.clear();
  CHECK(ailo_client_conversation_items_list(
            client.get(), "bounded", query.data(), query.size(), sink, &output,
            &info, nullptr) == AILO_OK);
  for (const char *id : {"msg_at_limit", "msg_over_limit", "msg_after_limit"})
    CHECK(output.find(id) != std::string::npos);
}
void chat_pages(const fs::path &work) {
  const auto root = (work / "chat-pages").string();
  const auto key = (work / "chat-pages-key/pouch.key").string();
  auto policy = ailo_openai_default_config();
  policy.state_directory = root.c_str();
  policy.encryption_key_file = key.c_str();
  const auto clock = [] { return uint64_t(1); };
  const ailo_record_filter filter{"tag", 3, "yes", 3};
  ailo_record_query query{"tenant",
                          AILO_RECORD_CHAT,
                          AILO_RECORD_OUTPUT,
                          nullptr,
                          nullptr,
                          "tiny",
                          &filter,
                          1,
                          1,
                          0,
                          ailo_u64_from_ulong(20)};
  const auto scan = [&](repository &r, ailo_status want = AILO_OK) {
    void *page = nullptr;
    ailo_u64 expiry{};
    CHECK(r.api.scan(r.api.user_data, &query, &page, &expiry, nullptr) == want);
    return page;
  };
  const auto body = [](const char *id) {
    return std::string(R"({"id":")") + id + R"(","model":"tiny"})";
  };
  const char messages[] =
      R"([{"id":"msg_archived","role":"assistant","content":"retained"}])";
  const auto read = [](repository &r, void *page) {
    auto result = r.read(page);
    r.close(page);
    return result;
  };
  {
    repository r(policy, clock);
    const auto put = [&](const char *id, const char *ns = "tenant",
                         unsigned long expires = 0) {
      auto tx = r.reserve(id, ns, expires, AILO_RECORD_CHAT);
      r.write(tx, AILO_RECORD_OUTPUT, body(id));
      r.write(tx, AILO_RECORD_METADATA, R"({"tag":"yes"})");
      r.write(tx, AILO_RECORD_CHAT_MESSAGES, messages);
      r.commit(tx);
    };
    put("c");
    put("a");
    put("b");
    put("aa", "tenant-other");
    put("ab", "tenant", 10);
    auto page = scan(r);
    CHECK(r.read(page) == "[" + body("a") + "," + body("b") + "]");
    query.after = "a";
    CHECK(read(r, scan(r)) == "[" + body("b") + "," + body("c") + "]");
    query.after = "ab";
    CHECK(!scan(r, AILO_NOT_FOUND));
    query.after = "aa";
    CHECK(!scan(r, AILO_NOT_FOUND));
    query.after = "c";
    query.descending = 1;
    CHECK(read(r, scan(r)) == "[" + body("b") + "," + body("a") + "]");
    void *tx = nullptr, *before = nullptr;
    ailo_u64 expiry{};
    ailo_record_edit edit{"tenant", AILO_RECORD_CHAT, "b", 65536, query.now};
    CHECK(r.api.edit(r.api.user_data, &edit, &tx, &before, &expiry, nullptr) ==
          AILO_OK);
    const unsigned before_edit = payload_leases;
    r.write(tx, AILO_RECORD_METADATA, R"({"tag":"no"})");
    r.commit(tx);
    CHECK(payload_leases == before_edit + 1);
    r.close(before);
    const ailo_record_query message_page{"tenant",
                                         AILO_RECORD_CHAT,
                                         AILO_RECORD_CHAT_MESSAGES,
                                         "b",
                                         nullptr,
                                         nullptr,
                                         nullptr,
                                         0,
                                         1,
                                         0,
                                         query.now};
    void *messages_after_edit = nullptr;
    CHECK(r.api.scan(r.api.user_data, &message_page, &messages_after_edit,
                     &expiry, nullptr) == AILO_OK);
    CHECK(read(r, messages_after_edit) == messages);
    query.after = "b";
    CHECK(!scan(r, AILO_NOT_FOUND));
    CHECK(r.api.erase(r.api.user_data, "tenant", AILO_RECORD_CHAT, "a",
                      nullptr) == AILO_OK);
    CHECK(read(r, page) == "[" + body("a") + "," + body("b") + "]");
  }
  repository reopened(policy, clock);
  query.after = nullptr;
  CHECK(read(reopened, scan(reopened)) == "[" + body("c") + "]");
}
void chat_update_wire_limit(const fs::path &work, const char *model) {
  const auto root = (work / "chat-edit").string();
  const auto key = (work / "chat-edit-key/pouch.key").string();
  auto policy = ailo_openai_default_config();
  policy.namespace_id = "tenant";
  policy.state_directory = root.c_str();
  policy.encryption_key_file = key.c_str();
  repository r(policy);
  const char id[] = "chatcmpl_edit";
  const std::string original =
      std::string(
          R"({"id":"chatcmpl_edit","model":"tiny","metadata":{"tag":"old"},"text":")") +
      std::string(4096, 'a') + "\"}";
  auto tx = r.reserve(id, policy.namespace_id, 0, AILO_RECORD_CHAT);
  r.write(tx, AILO_RECORD_OUTPUT, original);
  r.write(tx, AILO_RECORD_METADATA, R"({"tag":"old"})");
  r.commit(tx);
  auto config = ailo_client_default_config();
  config.openai = &policy;
  config.source.local_path = model;
  config.lazy = 1;
  ailo_client *raw = nullptr;
  CHECK(ailo_client_new(&config, &raw, nullptr) == AILO_OK);
  const std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)> client(
      raw, ailo_client_destroy);
  auto &openai = *static_cast<state *>(client->state)->openai;
  const auto wire_limit = openai.wire_limit;
  ailo_api_info info{};
  std::string bytes;
  constexpr std::string_view request = R"({"metadata":{"tag":"new"}})";
  const auto update = [&] {
    return ailo_client_chat_update(
        client.get(), id, request.data(), request.size(),
        [](void *user, const void *data, size_t size) {
          static_cast<std::string *>(user)->append(
              static_cast<const char *>(data), size);
          return 1;
        },
        &bytes, &info, nullptr);
  };
  openai.wire_limit = original.size() - 1;
  CHECK(update() == AILO_OUT_OF_RANGE && !info.started && !info.stored &&
        bytes.empty());
  auto before = r.open(id, AILO_RECORD_CHAT);
  CHECK(r.read(before) == original &&
        r.read(before, AILO_RECORD_METADATA) == R"({"tag":"old"})");
  r.close(before);
  openai.wire_limit = wire_limit;
  CHECK(update() == AILO_OK && info.started && info.stored);
  auto after = r.open(id, AILO_RECORD_CHAT);
  CHECK(r.read(after) == bytes &&
        r.read(after, AILO_RECORD_METADATA) == R"({"tag":"new"})");
  r.close(after);
}
void large_input_page(const fs::path &work) {
  const auto root = (work / "large-input-page").string();
  const auto key = (work / "large-input-page-key/pouch.key").string();
  auto policy = ailo_openai_default_config();
  policy.state_directory = root.c_str();
  policy.encryption_key_file = key.c_str();
  const char id[] = "resp_input_page";
  std::string escaped;
  for (size_t i = 0; i < 252; ++i)
    escaped += "\\\"";
  const auto item = [&](size_t i) {
    return "{\"id\":\"" + escaped + std::to_string(1000 + i) +
           R"(","role":"user","content":"Hi"})";
  };
  {
    repository r(policy);
    const ailo_record_metadata metadata{
        "tenant",       id, AILO_RECORD_RESPONSE, ailo_u64_from_ulong(1), {},
        8 * 1024 * 1024};
    void *tx = nullptr;
    CHECK(r.api.reserve(r.api.user_data, &metadata, &tx, nullptr) == AILO_OK);
    r.write(tx, AILO_RECORD_OUTPUT,
            R"({"id":"resp_input_page","model":"tiny"})");
    const auto section = AILO_RECORD_RESPONSE_INPUT_ITEMS;
    r.write(tx, section, "[");
    for (size_t i = 0; i < 4096; ++i)
      r.write(tx, section, (i ? "," : "") + item(i));
    r.write(tx, section, "]");
    r.commit(tx);
  }
  repository reopened(policy);
  const auto before_last = std::string(252, '"') + "5094";
  const ailo_record_query query{"tenant",
                                AILO_RECORD_RESPONSE,
                                AILO_RECORD_RESPONSE_INPUT_ITEMS,
                                id,
                                before_last.c_str(),
                                nullptr,
                                nullptr,
                                0,
                                1,
                                0,
                                ailo_u64_from_ulong(20)};
  void *page = nullptr;
  ailo_u64 expiry{};
  CHECK(reopened.api.scan(reopened.api.user_data, &query, &page, &expiry,
                          nullptr) == AILO_OK);
  CHECK(reopened.read(page) == "[" + item(4095) + "]");
  reopened.close(page);
}
void history_budget(const fs::path &work, const char *model) {
  const auto root = (work / "history-budget").string();
  const auto key = (work / "history-budget-key/pouch.key").string();
  auto policy = ailo_openai_default_config();
  policy.namespace_id = "tenant";
  policy.state_directory = root.c_str();
  policy.encryption_key_file = key.c_str();
  policy.max_record_bytes = 8192;
  auto config = ailo_client_default_config();
  config.openai = &policy;
  config.source.local_path = model;
  config.lazy = 1;
  ailo_client *raw = nullptr;
  CHECK(ailo_client_new(&config, &raw, nullptr) == AILO_OK);
  const std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)> client(
      raw, ailo_client_destroy);
  const auto discard = [](void *, const void *, size_t) { return 1; };
  ailo_api_info info{};
  const std::string archive =
      std::string(R"({"items":[{"role":"user","content":")") +
      std::string(3200, 'x') + R"("}]})";
  CHECK(ailo_client_conversation_create(client.get(), archive.data(),
                                        archive.size(), discard, nullptr, &info,
                                        nullptr) == AILO_OK);
  const std::string id = info.id;
  repository r(policy);
  const auto saved = r.open(id.c_str(), AILO_RECORD_CONVERSATION);
  CHECK(r.read(saved, AILO_RECORD_INPUT).find(R"("ailo_rebuild":true)") !=
        std::string::npos);
  r.close(saved);
  for (int i = 0; i < 2; ++i)
    CHECK(ailo_client_conversation_items_create(
              client.get(), id.c_str(), archive.data(), archive.size(), discard,
              nullptr, &info, nullptr) == AILO_OK);
  auto &self = *static_cast<state *>(client->state);
  const std::string turn =
      std::string(R"({"conversation":")") + id + R"(","input":"continue"})";
  openai_request input(openai_protocol::responses, turn.data(), turn.size(),
                       self.id);
  const auto snapshot = api_read_conversation_input(self, input);
  const ailo_conversation_change change{
      policy.namespace_id,
      snapshot->id.c_str(),
      AILO_CONVERSATION_APPEND,
      ailo::detail::from_unsigned(snapshot->revision),
      policy.max_record_bytes,
      nullptr,
      nullptr,
      snapshot->input_ids.data(),
      snapshot->input_ids.size()};
  record_transaction reservation(*self.openai, change);
  api_replay_conversation(self, input, *snapshot);
  CHECK(snapshot->rebuild && input.items.size() == 4);
  for (size_t i = 0; i < 3; ++i)
    CHECK(input.items[i].content_count == 1 &&
          input.items[i].content[0].size == 3200);
}
void conversation_item_admission(const fs::path &work, const char *model) {
  const auto root = (work / "conversation-item-limit").string();
  const auto key = (work / "conversation-item-key/pouch.key").string();
  auto policy = ailo_openai_default_config();
  policy.namespace_id = "tenant";
  policy.state_directory = root.c_str();
  policy.encryption_key_file = key.c_str();
  auto config = ailo_client_default_config();
  config.openai = &policy;
  config.source.local_path = model;
  config.lazy = 1;
  ailo_client *raw = nullptr;
  CHECK(ailo_client_new(&config, &raw, nullptr) == AILO_OK);
  const std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)> client(
      raw, ailo_client_destroy);
  const auto receive = [](void *user, const void *bytes, size_t count) {
    static_cast<std::string *>(user)->append(static_cast<const char *>(bytes),
                                             count);
    return 1;
  };
  const std::string text(2 * 1024 * 1024 + 64, 'x');
  const auto part = R"({"type":"input_text","text":")" + text + R"("})";
  const auto body = [](const char *id, const std::string &content) {
    return std::string(R"({"items":[{"role":"user","id":")") + id +
           R"(","content":[)" + content + "]}]}";
  };
  const auto oversized = body("msg_large_append", part + "," + part);
  ailo_api_info info{};
  ailo_error error{};
  std::string result;
  CHECK(ailo_client_conversation_create(
            client.get(), oversized.data(), oversized.size(), receive, &result,
            &info, &error) == AILO_INVALID_ARGUMENT);
  CHECK(!info.started && !info.stored && result.empty() &&
        std::string(error.message).find("exceed 4 MiB") != std::string::npos);
  const auto initial = body("msg_large_create", part);
  CHECK(ailo_client_conversation_create(client.get(), initial.data(),
                                        initial.size(), receive, &result, &info,
                                        &error) == AILO_OK &&
        info.stored);
  const std::string id = info.id;
  result.clear();
  // The rejected append must leave the same ID available for a valid item.
  CHECK(ailo_client_conversation_items_create(
            client.get(), id.c_str(), oversized.data(), oversized.size(),
            receive, &result, &info, &error) == AILO_INVALID_ARGUMENT);
  CHECK(!info.started && !info.stored && result.empty());
  const auto appended = body("msg_large_append", part);
  CHECK(ailo_client_conversation_items_create(
            client.get(), id.c_str(), appended.data(), appended.size(), receive,
            &result, &info, &error) == AILO_OK &&
        info.stored);
  CHECK(result.find(text) != std::string::npos);
  // Separate items may accumulate beyond the renderer's per-window budget.
  for (const auto *item : {"msg_large_create", "msg_large_append"}) {
    result.clear();
    CHECK(ailo_client_conversation_item_retrieve(client.get(), id.c_str(), item,
                                                 nullptr, 0, receive, &result,
                                                 &info, &error) == AILO_OK &&
          info.stored);
    CHECK(result.find(text) != std::string::npos);
  }
}
void inactivity(const fs::path &work) {
  constexpr uint64_t ttl = 90 * 24 * 60 * 60;
  std::atomic<uint64_t> time{api_now()};
  std::atomic<unsigned> advance_on_call{0};
  std::atomic<uint64_t> deadline{time + ttl};
  auto clock = [&]() -> uint64_t {
    if (advance_on_call && --advance_on_call == 0)
      time = deadline.load();
    return time;
  };
  auto config = ailo_openai_default_config();
  const auto root = (work / "inactivity").string();
  const auto key = (work / "inactivity-key/pouch.key").string();
  config.state_directory = root.c_str();
  config.encryption_key_file = key.c_str();
  auto item = [](const char *id) {
    return std::string("[{\"id\":\"") + id +
           "\",\"wire\":{\"type\":\"message\",\"id\":\"" + id +
           "\",\"content\":\"retained history\"},\"canonical\":null}]";
  };
  {
    repository r(config, clock);
    auto t = r.conversation("idle");
    r.state(t, 1);
    r.write(t, AILO_RECORD_OUTPUT, "{\"id\":\"idle\"}");
    r.commit(t);
    CHECK(r.expiry("idle") == deadline);
    time += 10;
    auto change = [&](ailo_conversation_action action, unsigned revision,
                      const char *item_id = nullptr) {
      ailo_conversation_change c{"tenant",
                                 "idle",
                                 action,
                                 ailo_u64_from_ulong(revision),
                                 2 * 1024 * 1024,
                                 nullptr,
                                 item_id,
                                 nullptr,
                                 0};
      void *tx = nullptr;
      CHECK(r.api.amend(r.api.user_data, &c, &tx, nullptr) == AILO_OK);
      r.state(tx, revision + 1);
      return tx;
    };
    auto query = [&](const char *id = "idle") {
      ailo_conversation_query q{"tenant", id, nullptr, nullptr, 0, 0, 0};
      void *page = nullptr;
      CHECK(r.api.query(r.api.user_data, &q, &page, nullptr) == AILO_OK);
      return page;
    };
    auto page = query();
    CHECK(r.read(page) == "[]");
    r.close(page);
    CHECK(r.expiry("idle") == deadline); // Reads do not renew.
    t = change(AILO_CONVERSATION_APPEND, 1);
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, "[]");
    r.commit(t);
    CHECK(r.expiry("idle") == deadline); // Empty append does not renew.
    t = change(AILO_CONVERSATION_UPDATE, 2);
    r.commit(t);
    CHECK(r.expiry("idle") == deadline);
    t = change(AILO_CONVERSATION_APPEND, 3);
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("kept"));
    time += 10; // Renewal uses commit time, not admission time.
    r.commit(t);
    deadline = time + ttl;
    CHECK(r.expiry("idle") == deadline);
    time += 10;
    t = change(AILO_CONVERSATION_APPEND, 4);
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("aborted"));
    r.api.abort(r.api.user_data, t);
    CHECK(r.expiry("idle") == deadline);
    t = change(AILO_CONVERSATION_APPEND, 4);
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("retry"));
    fail_marker = true;
    CHECK(r.api.commit(r.api.user_data, t, nullptr) == AILO_IO_FAILED);
    r.api.abort(r.api.user_data, t);
    CHECK(r.expiry("idle") == deadline);
    t = change(AILO_CONVERSATION_APPEND, 4);
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("kept"));
    CHECK(r.api.commit(r.api.user_data, t, nullptr) == AILO_INVALID_ARGUMENT);
    r.api.abort(r.api.user_data, t);
    CHECK(r.expiry("idle") == deadline); // Duplicate retries do not renew.
    page = query();
    CHECK(r.read(page).find("retry") == std::string::npos);
    r.close(page);
  }
  {
    // Interrupted publication/reopen must preserve the committed deadline.
    repository r(config, clock);
    CHECK(r.expiry("idle") == deadline);
    const auto response_expiry = time + 5;
    const ailo_record_metadata response{
        "tenant",
        "short-response",
        AILO_RECORD_RESPONSE,
        {},
        ailo::detail::from_unsigned(response_expiry),
        2 * 1024 * 1024};
    auto t = r.conversation("idle", 4, &response);
    r.state(t, 5);
    r.write(t, AILO_RECORD_OUTPUT, "{\"id\":\"short-response\"}");
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("retry"));
    r.commit(t);
    deadline = time + ttl;
    CHECK(r.expiry("idle") == deadline);
    time = response_expiry;
    collect_repository(r.owner);
    CHECK(r.missing("short-response") && r.expiry("idle") == deadline);
    ailo_conversation_change c{"tenant",
                               "idle",
                               AILO_CONVERSATION_DELETE_ITEM,
                               ailo_u64_from_ulong(5),
                               2 * 1024 * 1024,
                               nullptr,
                               "retry",
                               nullptr,
                               0};
    CHECK(r.api.amend(r.api.user_data, &c, &t, nullptr) == AILO_OK);
    r.state(t, 6);
    r.commit(t);
    CHECK(r.expiry("idle") == deadline);
    // Explicit deletion retains its archive indefinitely, unlike idle expiry.
    t = r.conversation("deleted");
    r.state(t, 1);
    r.write(t, AILO_RECORD_OUTPUT, "{\"id\":\"deleted\"}");
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("archived"));
    r.commit(t);
    c.id = "deleted";
    c.action = AILO_CONVERSATION_DELETE;
    c.revision = ailo_u64_from_ulong(1);
    c.item_id = nullptr;
    CHECK(r.api.amend(r.api.user_data, &c, &t, nullptr) == AILO_OK);
    r.write(t, AILO_RECORD_CONVERSATION_STATE,
            "{\"ailo_revision\":2,\"ailo_deleted\":true}");
    r.commit(t);
    CHECK(r.expiry("deleted") == 0);
    auto old = r.open("idle", AILO_RECORD_CONVERSATION);
    ailo_conversation_query q{"tenant", "idle", "kept", nullptr, 0, 0, 0};
    void *page = nullptr;
    CHECK(r.api.query(r.api.user_data, &q, &page, nullptr) == AILO_OK);
    const auto history = r.read(page);
    CHECK(history.find("retained history") != std::string::npos);
    void *absent = nullptr;
    q.id = "deleted";
    CHECK(r.api.query(r.api.user_data, &q, &absent, nullptr) ==
              AILO_NOT_FOUND &&
          !absent);
    q.id = "idle";
    q.namespace_id = "other-tenant";
    CHECK(r.api.query(r.api.user_data, &q, &absent, nullptr) ==
              AILO_NOT_FOUND &&
          !absent);
    q.namespace_id = "tenant";
    // Reject a writer admitted before expiry, including crossing the deadline
    // during descriptor/alias publication immediately before the commit marker.
    time = deadline - 1;
    t = r.conversation("idle", 6);
    r.state(t, 7);
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("too-late"));
    advance_on_call = 2;
    CHECK(r.api.commit(r.api.user_data, t, nullptr) == AILO_NOT_FOUND);
    r.api.abort(r.api.user_data, t);
    CHECK(time == deadline && r.missing("idle", AILO_RECORD_CONVERSATION));
    c.id = "idle";
    c.action = AILO_CONVERSATION_APPEND;
    c.revision = ailo_u64_from_ulong(6);
    t = nullptr;
    CHECK(r.api.amend(r.api.user_data, &c, &t, nullptr) == AILO_NOT_FOUND &&
          !t);
    CHECK(r.api.query(r.api.user_data, &q, &absent, nullptr) ==
              AILO_NOT_FOUND &&
          !absent);
    collect_repository(r.owner);
    CHECK(r.read(old).find("idle") != std::string::npos);
    CHECK(r.read(page) ==
          history); // GC preserves admitted immutable snapshots.
    // The expired parent's item IDs are released, even while old readers pin
    // their payloads. A surviving explicit-deletion archive is unaffected.
    t = r.conversation("replacement");
    r.state(t, 1);
    r.write(t, AILO_RECORD_OUTPUT, "{\"id\":\"replacement\"}");
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("kept"));
    r.commit(t);
    CHECK(r.read(page) == history);
    r.close(old);
    r.close(page);
    time += ttl;
    collect_repository(r.owner);
    q.id = "deleted";
    q.item_id = "archived";
    CHECK(r.api.query(r.api.user_data, &q, &page, nullptr) == AILO_OK);
    CHECK(r.read(page).find("archived") != std::string::npos);
    r.close(page);
    t = r.conversation("startup");
    r.state(t, 1);
    r.write(t, AILO_RECORD_OUTPUT, "{\"id\":\"startup\"}");
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("startup-item"));
    r.commit(t);
  }
  time += ttl;
  {
    repository r(config, clock);
    CHECK(r.missing("startup", AILO_RECORD_CONVERSATION));
    CHECK(r.missing("idle", AILO_RECORD_CONVERSATION));
    CHECK(r.expiry("deleted") == 0);
    // Startup maintenance releases expired item IDs as well as their parent.
    auto t = r.conversation("after-startup");
    r.state(t, 1);
    r.write(t, AILO_RECORD_OUTPUT, "{}");
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, item("startup-item"));
    r.commit(t);
    time = UINT64_MAX - ttl + 1;
    t = r.conversation("overflow");
    r.state(t, 1);
    r.write(t, AILO_RECORD_OUTPUT, "{}");
    CHECK(r.api.commit(r.api.user_data, t, nullptr) == AILO_OUT_OF_RANGE);
    r.api.abort(r.api.user_data, t);
    CHECK(r.missing("overflow", AILO_RECORD_CONVERSATION));
  }
}

void marker_deadline(const fs::path &work, const char *model) {
  auto client_config = ailo_client_default_config();
  client_config.source.local_path = model;
  client_config.lazy = 1;
  const char *items =
      R"([{"id":"late-item","wire":{"type":"message","id":"late-item"},"canonical":null}])";
  const ailo_record_metadata response{
      "tenant", "late-response", AILO_RECORD_RESPONSE, {}, {}, 2 * 1024 * 1024};
  enum scenario {
    expiry,
    acquired_and_cancelled,
    clock_and_cancelled,
    expired_after_stage,
    cancelled_after_stage,
    failed_release,
    successful_rollback,
    recovered_release,
    failed_observation,
    unresolved_release
  };
  for (const auto when :
       {expiry, acquired_and_cancelled, clock_and_cancelled,
        expired_after_stage, cancelled_after_stage, failed_release,
        successful_rollback, recovered_release, failed_observation,
        unresolved_release}) {
    ailo_client *raw = nullptr;
    CHECK(ailo_client_new(&client_config, &raw, nullptr) == AILO_OK);
    const std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)> client(
        raw, ailo_client_destroy);
    std::atomic<uint64_t> time{api_now()};
    thread_local std::function<void()> during_clock_read;
    auto clock = [&] {
      if (auto callback = std::exchange(during_clock_read, {}))
        callback();
      return time.load();
    };
    auto config = ailo_openai_default_config();
    const char *directories[] = {"expire-at-marker",    "cancel-at-marker",
                                 "cancel-during-clock", "expire-after-stage",
                                 "cancel-after-stage",  "release-failure",
                                 "release-rollback",    "release-recovered",
                                 "observation-failed",  "unresolved-release"};
    const auto directory = work / directories[when];
    const auto root = (directory / "store").string();
    const auto key = (directory / "key/pouch.key").string();
    config.state_directory = root.c_str();
    config.encryption_key_file = key.c_str();
    uint64_t deadline = 0;
    {
      repository r(config, clock);
      auto t = r.conversation("idle");
      r.state(t, 1);
      r.write(t, AILO_RECORD_OUTPUT, "{\"id\":\"idle\"}");
      r.commit(t);
      void *pinned = nullptr;
      std::array<unsigned char, 32> replay_key{};
      const bool unconfirmed =
          when == failed_observation || when == unresolved_release;
      if (unconfirmed) {
        pinned = r.open("idle", AILO_RECORD_CONVERSATION);
        repository_replay_key(r.owner, replay_key);
      }
      deadline = r.expiry("idle");
      time = deadline - 1;
      t = r.conversation("idle", 1, &response);
      r.state(t, 2);
      r.write(t, AILO_RECORD_OUTPUT, "{\"id\":\"late-response\"}");
      r.write(t, AILO_RECORD_CONVERSATION_ITEMS, items);
      if (when <= clock_and_cancelled)
        after_marker_acquire = [&] {
          if (when == clock_and_cancelled)
            during_clock_read = [&] { ailo_client_cancel(client.get()); };
          else
            time = deadline;
        };
      if (when == acquired_and_cancelled)
        cancel_marker = client.get();
      if (when == expired_after_stage)
        after_marker_stage = [&] { time = deadline; };
      if (when == cancelled_after_stage)
        after_marker_stage = [&] { ailo_client_cancel(client.get()); };
      if (when == failed_release)
        marker_release_fault = release_fault::fail_before_commit;
      if (when == successful_rollback)
        marker_release_fault = release_fault::rollback;
      if (when == recovered_release)
        marker_release_fault = release_fault::fail_after_commit;
      if (when == failed_observation)
        fail_marker_observation = true;
      if (when == unresolved_release)
        marker_release_fault = release_fault::unresolved;
      const ailo_status expected[] = {
          AILO_NOT_FOUND, AILO_CANCELLED, AILO_CANCELLED, AILO_NOT_FOUND,
          AILO_CANCELLED, AILO_IO_FAILED, AILO_IO_FAILED, AILO_OK,
          AILO_IO_FAILED, AILO_IO_FAILED};
      const auto *request = static_cast<ailo::client::state *>(client->state);
      ailo_error diagnostic{};
      CHECK(commit_local_repository(t, request, &diagnostic) == expected[when]);
      CHECK(!after_marker_acquire && !during_clock_read &&
            !after_marker_stage && !cancel_marker.load() &&
            marker_release_fault == release_fault::none &&
            unobservable_marker.empty() && !fail_marker_observation);
      if (expected[when] != AILO_OK)
        r.api.abort(r.api.user_data, t);
      if (unconfirmed) {
        const std::string_view message = diagnostic.message;
        CHECK(message.find("Reopen the store") != std::string_view::npos);
        CHECK(message.find(when == failed_observation
                               ? "injected Pouch observation failure"
                               : "injected unresolved Pouch release") !=
              std::string_view::npos);
        if (when == unresolved_release)
          CHECK(message.find("injected Pouch rollback refusal") ==
                std::string_view::npos);
        void *out = nullptr;
        ailo_u64 expiry{};
        CHECK(r.api.open(r.api.user_data, "tenant", AILO_RECORD_RESPONSE,
                         "late-response", &out, &expiry,
                         nullptr) == AILO_IO_FAILED &&
              !out);
        CHECK(r.api.reserve(r.api.user_data, &response, &out, nullptr) ==
                  AILO_IO_FAILED &&
              !out);
        auto expect_fenced = [](auto work) {
          bool fenced = false;
          try {
            work();
          } catch (const failure &error) {
            fenced = error.status == AILO_IO_FAILED &&
                     std::string_view(error.what()).find("Reopen the store") !=
                         std::string_view::npos;
          }
          CHECK(fenced);
        };
        expect_fenced([&] { repository_replay_key(r.owner, replay_key); });
        expect_fenced([&] { collect_repository(r.owner); });
        CHECK(r.read(pinned) == "{\"id\":\"idle\"}");
        r.close(pinned);
      }
    }
    if (when == unresolved_release)
      continue; // The fixture deliberately leaves a native lease unresolved.
    // Reopen before collection can remove the failed transaction's aliases.
    // A published marker would expose the response and renew the parent.
    repository r(config, clock);
    if (when == recovered_release || when == failed_observation) {
      auto reply = r.open("late-response");
      CHECK(r.read(reply) == "{\"id\":\"late-response\"}");
      r.close(reply);
      CHECK(r.expiry("idle") > deadline);
      continue;
    }
    if (time == deadline)
      CHECK(r.missing("idle", AILO_RECORD_CONVERSATION));
    else
      CHECK(r.expiry("idle") == deadline);
    CHECK(r.missing("late-response"));
    auto t = r.conversation("replacement");
    r.state(t, 1);
    r.write(t, AILO_RECORD_OUTPUT, "{}");
    r.write(t, AILO_RECORD_CONVERSATION_ITEMS, items);
    r.commit(t);
  }
}

void native_marker_deadline(const fs::path &work) {
  constexpr uint64_t ttl = 90 * 24 * 60 * 60;
  const auto start = api_now();
  const auto deadline = start + 30;
  for (const bool expired : {false, true}) {
    struct reset_wall_clock {
      ~reset_wall_clock() { pouch_wall_clock = 0; }
    } reset;
    pouch_wall_clock = static_cast<time_t>(start);
    std::atomic<uint64_t> time{deadline - ttl};
    auto config = ailo_openai_default_config();
    const auto dir = work / (expired ? "native-expired" : "native-before");
    const auto root = (dir / "state").string();
    const auto key = (dir / "key/pouch.key").string();
    config.state_directory = root.c_str();
    config.encryption_key_file = key.c_str();
    auto clock = [&] { return time.load(); };
    const std::string body = R"({"id":"native-response"})";
    {
      repository r(config, clock);
      auto t = r.conversation("idle");
      r.state(t, 1);
      r.write(t, AILO_RECORD_OUTPUT, "{}");
      r.commit(t);
      CHECK(r.expiry("idle") == deadline);
      const ailo_record_metadata response{
          "tenant", "native-response", AILO_RECORD_RESPONSE, {},
          {},       2 * 1024 * 1024};
      time = deadline - 1;
      t = r.conversation("idle", 1, &response);
      r.state(t, 2);
      r.write(t, AILO_RECORD_OUTPUT, body);
      r.write(
          t, AILO_RECORD_CONVERSATION_ITEMS,
          R"([{"id":"native-item","wire":{"type":"message","id":"native-item"},"canonical":null}])");
      // Move Pouch's clock after libailo passes its last check before release.
      // The 60-second lease is still live in both cases.
      before_marker_release = [&] {
        const auto vote_time = expired ? deadline : deadline - 1;
        time = vote_time;
        pouch_wall_clock = static_cast<time_t>(vote_time);
      };
      const auto status = r.api.commit(r.api.user_data, t, nullptr);
      const bool hidden =
          expired && r.missing("idle", AILO_RECORD_CONVERSATION);
      // Rewind with the failed transaction still reserved so that background
      // expiry cannot retire the old descriptor we will inspect after reopen.
      time = deadline - 1;
      pouch_wall_clock = static_cast<time_t>(deadline - 1);
      CHECK(!before_marker_release);
      if (status != AILO_OK)
        r.api.abort(r.api.user_data, t);
      CHECK(status == (expired ? AILO_NOT_FOUND : AILO_OK));
      if (expired)
        CHECK(hidden);
    }
    repository r(config, clock);
    CHECK(r.expiry("idle") == (expired ? deadline : deadline - 1 + ttl));
    if (expired) {
      CHECK(r.missing("native-response"));
    } else {
      const auto response = r.open("native-response");
      CHECK(r.read(response) == body);
      r.close(response);
    }
    ailo_conversation_query query{"tenant", "idle", nullptr, nullptr, 0, 0, 0};
    void *page = nullptr;
    CHECK(r.api.query(r.api.user_data, &query, &page, nullptr) == AILO_OK);
    const auto items = r.read(page);
    CHECK(items ==
          (expired ? "[]" : R"([{"type":"message","id":"native-item"}])"));
    r.close(page);
  }
}

void archive_reuse_at_expiry(const fs::path &work) {
  std::atomic<uint64_t> time{api_now()};
  auto clock = [&] { return time.load(); };
  auto config = ailo_openai_default_config();
  const auto root = (work / "reuse-at-expiry").string();
  const auto key = (work / "reuse-at-expiry-key/pouch.key").string();
  config.state_directory = root.c_str();
  config.encryption_key_file = key.c_str();
  auto row = [](const char *item, const char *text) {
    const std::string id = item;
    return "{\"id\":\"" + id + "\",\"wire\":{\"type\":\"message\",\"id\":\"" +
           id + "\",\"content\":\"" + text + "\"},\"canonical\":null}";
  };
  auto append = [&](repository &r, void *tx, const char *item, const char *text,
                    const char *sibling = nullptr) {
    auto content = "[" + row(item, text);
    if (sibling)
      content += "," + row(sibling, text);
    content += "]";
    r.state(tx, 1);
    r.write(tx, AILO_RECORD_OUTPUT, "{}");
    r.write(tx, AILO_RECORD_CONVERSATION_ITEMS, content);
    r.commit(tx);
  };
  auto item_page = [](repository &r, const char *id,
                      const char *item = nullptr) {
    ailo_conversation_query query{"tenant", id, item, nullptr, 0, 0, 0};
    void *page = nullptr;
    CHECK(r.api.query(r.api.user_data, &query, &page, nullptr) == AILO_OK);
    return page;
  };
  {
    repository r(config, clock);
    append(r, r.conversation("preflight-owner"), "from-preflight", "old item",
           "sibling");
    append(r, r.conversation("stream-owner"), "from-stream", "old item");
    append(r, r.conversation("same-parent"), "old-item", "old item");
    auto old = item_page(r, "preflight-owner", "from-preflight");
    const auto deadline = r.expiry("preflight-owner");
    const char *ids[] = {"from-preflight"};
    const ailo_conversation_change reuse{"tenant",
                                         "target",
                                         AILO_CONVERSATION_CREATE,
                                         {},
                                         2 * 1024 * 1024,
                                         nullptr,
                                         nullptr,
                                         ids,
                                         1};
    void *tx = nullptr;
    time = deadline - 1;
    CHECK(r.api.amend(r.api.user_data, &reuse, &tx, nullptr) ==
              AILO_INVALID_ARGUMENT &&
          !tx);
    auto active = r.conversation("preflight-owner", 1);
    time = deadline;
    CHECK(r.missing("preflight-owner", AILO_RECORD_CONVERSATION));
    CHECK(r.api.amend(r.api.user_data, &reuse, &tx, nullptr) ==
              AILO_INVALID_ARGUMENT &&
          !tx);
    r.api.abort(r.api.user_data, active);
    // Reuse is eligible as soon as the expired archive has no writer that
    // could still be holding its reservation. No maintenance call intervenes.
    CHECK(r.api.amend(r.api.user_data, &reuse, &tx, nullptr) == AILO_OK);
    append(r, tx, "from-preflight", "new item");
    // At the earlier time, a sibling left under the old parent would still
    // collide instead of initiating another expiry retirement.
    time = deadline - 1;
    CHECK(r.missing("preflight-owner", AILO_RECORD_CONVERSATION));
    append(r, r.conversation("sibling-target"), "sibling", "new item");
    time = deadline;
    CHECK(r.read(old).find("old item") != std::string::npos);
    r.close(old);
    append(r, r.conversation("stream-target"), "from-stream", "new item");
    append(r, r.conversation("same-parent"), "new-item", "new item");
  }
  {
    repository r(config, clock);
    CHECK(r.missing("preflight-owner", AILO_RECORD_CONVERSATION));
    CHECK(r.missing("stream-owner", AILO_RECORD_CONVERSATION));
    for (const auto *id :
         {"target", "sibling-target", "stream-target", "same-parent"}) {
      auto page = item_page(r, id);
      const auto contents = r.read(page);
      CHECK(contents.find("new item") != std::string::npos &&
            contents.find("old item") == std::string::npos);
      r.close(page);
    }
  }
}
} // namespace
extern "C" int __real_clock_gettime(clockid_t, struct timespec *);
extern "C" int __wrap_clock_gettime(clockid_t id, struct timespec *out) {
  if (id == CLOCK_REALTIME && pouch_wall_clock) {
    out->tv_sec = pouch_wall_clock;
    out->tv_nsec = 0;
    return 0;
  }
  return __real_clock_gettime(id, out);
}
extern "C" int __real_lc_client_open(const lc_client_config *, lc_client **,
                                     lc_error *);
extern "C" int __wrap_lc_client_open(const lc_client_config *c, lc_client **out,
                                     lc_error *e) {
  if (c->default_namespace &&
      std::string(c->default_namespace) == "ailo-index" && c->pouch_settings &&
      (c->pouch_settings->set_mask & LC_POUCH_SETTING_CRYPTO_KEY_FILE)) {
    CHECK(c->pouch_settings->set_mask & LC_POUCH_SETTING_COMPRESSION);
    CHECK(c->pouch_settings->compression &&
          std::string(c->pouch_settings->compression) == "zlib");
  }
  const auto rc = __real_lc_client_open(c, out, e);
  if (rc == LC_OK) {
    std::lock_guard<std::mutex> lock(method_mutex);
    client_functions[*out] = {(*out)->acquire, (*out)->get_in_namespace,
                              (*out)->describe};
    (*out)->acquire = acquire;
    (*out)->get_in_namespace = get;
    (*out)->describe = describe;
  }
  return rc;
}
int main(int argc, char **argv) {
  try {
    CHECK(argc == 3);
    const fs::path work = fs::absolute(argv[1]);
    CHECK(work.filename() == "pouch-test" &&
          work.parent_path().parent_path().filename() == "build");
    fs::remove_all(work);
    fs::create_directories(work);
    nested_read(work);
    garbage_collection_retry(work);
    inactivity(work);
    marker_deadline(work, argv[2]);
    native_marker_deadline(work);
    archive_reuse_at_expiry(work);
    checkpoint_limit(work, argv[2]);
    chat_pages(work);
    chat_update_wire_limit(work, argv[2]);
    large_input_page(work);
    history_budget(work, argv[2]);
    conversation_item_admission(work, argv[2]);
    const auto state = (work / "state").string(),
               config = (work / "config").string(),
               home = (work / "home").string();
    setenv("XDG_STATE_HOME", state.c_str(), 1);
    setenv("XDG_CONFIG_HOME", config.c_str(), 1);
    setenv("HOME", home.c_str(), 1);
    const auto body =
        std::string("{\"id\":\"response-one\",\"model\":\"tiny\",\"text\":\"") +
        std::string(150000, 'z') + "sentinel-secret-payload\"}";
    std::string key;
    {
      repository first, second;
      CHECK(!fs::exists(work / "state/ailo") &&
            !fs::exists(work / "config/ailo"));
      auto t = first.reserve("response-one");
      first.write(t, AILO_RECORD_OUTPUT, body);
      first.write(t, AILO_RECORD_INPUT, "{\"input\":[],\"output\":[]}");
      first.write(t, AILO_RECORD_METADATA, "{\"purpose\":\"test\"}");
      first.write(t, AILO_RECORD_RESPONSE_INPUT_ITEMS,
                  "[{\"id\":\"input-one\",\"type\":\"message\",\"content\":"
                  "\"hello\"}]");
      CHECK(second.missing("response-one"));
      first.commit(t);
      CHECK(
          first.missing("response-one", AILO_RECORD_RESPONSE, "other-tenant"));
      auto old = second.open("response-one");
      CHECK(second.read(old) == body);
      // A blocked consumer must not hold a repository or namespace write lock.
      std::mutex gate;
      std::condition_variable ready;
      bool reading = false, written = false, timed_out = false;
      struct blocked_read {
        std::mutex &gate;
        std::condition_variable &ready;
        bool &reading, &written, &timed_out;
      } blocked{gate, ready, reading, written, timed_out};
      ailo_status read_status = AILO_INTERNAL_ERROR;
      std::thread slow([&] {
        read_status = second.api.read(
            second.api.user_data, old, AILO_RECORD_OUTPUT,
            [](void *u, const void *, size_t) {
              auto &b = *static_cast<blocked_read *>(u);
              std::unique_lock<std::mutex> lock(b.gate);
              b.reading = true;
              b.ready.notify_all();
              if (!b.ready.wait_for(lock, std::chrono::seconds(5),
                                    [&] { return b.written; })) {
                b.timed_out = true;
                return -1;
              }
              return 1;
            },
            &blocked, nullptr);
      });
      {
        std::unique_lock<std::mutex> lock(gate);
        ready.wait(lock, [&] { return reading; });
      }
      auto concurrent = first.reserve("concurrent");
      first.write(concurrent, AILO_RECORD_OUTPUT, "{}");
      first.commit(concurrent);
      {
        std::lock_guard<std::mutex> lock(gate);
        written = true;
        ready.notify_all();
      }
      slow.join();
      CHECK(!timed_out && read_status == AILO_OK);
      CHECK(second.api.read(
                second.api.user_data, old, AILO_RECORD_OUTPUT,
                [](void *, const void *, size_t) { return 0; }, nullptr,
                nullptr) == AILO_CANCELLED);
      CHECK(second.api.read(
                second.api.user_data, old, AILO_RECORD_OUTPUT,
                [](void *, const void *, size_t) { return -1; }, nullptr,
                nullptr) == AILO_SINK_FAILED);
      ailo_record_query query{};
      query.namespace_id = "tenant";
      query.protocol = AILO_RECORD_RESPONSE;
      query.id = "response-one";
      query.section = AILO_RECORD_RESPONSE_INPUT_ITEMS;
      query.limit = 1;
      void *page = nullptr;
      ailo_u64 expiry{};
      CHECK(first.api.scan(first.api.user_data, &query, &page, &expiry,
                           nullptr) == AILO_OK);
      CHECK(first.read(page).find("input-one") != std::string::npos);
      first.close(page);
      ailo_record_edit edit{
          "tenant", AILO_RECORD_RESPONSE, "response-one", 2 * 1024 * 1024, {}};
      void *pre = nullptr;
      CHECK(first.api.edit(first.api.user_data, &edit, &t, &pre, &expiry,
                           nullptr) == AILO_OK);
      const std::string updated = "{\"id\":\"response-one\",\"model\":\"tiny\","
                                  "\"metadata\":{\"purpose\":\"changed\"}}";
      first.write(t, AILO_RECORD_OUTPUT, updated);
      first.write(t, AILO_RECORD_METADATA, "{\"purpose\":\"changed\"}");
      first.commit(t);
      CHECK(first.read(pre) == body && second.read(old) == body);
      first.close(pre);
      second.close(old);
      auto current = first.open("response-one");
      CHECK(first.read(current) == updated);
      first.close(current);
      t = first.reserve("aborted");
      first.write(t, AILO_RECORD_OUTPUT, body);
      first.api.abort(first.api.user_data, t);
      CHECK(first.missing("aborted"));
      ailo_record_metadata small{"tenant", "quota", AILO_RECORD_RESPONSE,
                                 {},       {},      8};
      t = nullptr;
      CHECK(first.api.reserve(first.api.user_data, &small, &t, nullptr) ==
            AILO_OK);
      CHECK(first.api.write(first.api.user_data, t, AILO_RECORD_OUTPUT,
                            body.data(), body.size(),
                            nullptr) == AILO_OUT_OF_RANGE);
      first.api.abort(first.api.user_data, t);
      CHECK(first.missing("quota"));
      t = first.reserve("expired", "tenant", 1);
      first.write(t, AILO_RECORD_OUTPUT, "{}");
      first.commit(t);
      CHECK(first.missing("expired"));
      t = first.reserve("expired-chat", "tenant", 1, AILO_RECORD_CHAT);
      first.write(t, AILO_RECORD_OUTPUT, "{}");
      first.commit(t);
      CHECK(first.missing("expired-chat", AILO_RECORD_CHAT));
      t = first.conversation("conversation");
      first.state(t, 1);
      first.write(t, AILO_RECORD_OUTPUT,
                  "{\"id\":\"conversation\",\"created_at\":1,\"metadata\":{}}");
      first.commit(t);
      t = first.conversation("conversation", 1);
      ailo_conversation_change conflicting{"tenant",
                                           "conversation",
                                           AILO_CONVERSATION_APPEND,
                                           ailo_u64_from_ulong(1),
                                           1024,
                                           nullptr,
                                           nullptr,
                                           nullptr,
                                           0};
      void *conflict = nullptr;
      CHECK(second.api.amend(second.api.user_data, &conflicting, &conflict,
                             nullptr) == AILO_BUSY &&
            !conflict);
      auto other = second.conversation("independent");
      second.state(other, 1);
      second.write(other, AILO_RECORD_OUTPUT, "{\"id\":\"independent\"}");
      second.commit(other);
      first.api.abort(first.api.user_data, t);
      const ailo_record_metadata response{"tenant",
                                          "response-two",
                                          AILO_RECORD_RESPONSE,
                                          ailo_u64_from_ulong(2),
                                          {},
                                          2 * 1024 * 1024};
      auto append = [&] {
        auto tx = first.conversation("conversation", 1, &response);
        first.state(tx, 2);
        first.write(tx, AILO_RECORD_OUTPUT,
                    "{\"id\":\"response-two\",\"model\":\"tiny\"}");
        first.write(tx, AILO_RECORD_INPUT, "{\"input\":[],\"output\":[]}");
        first.write(tx, AILO_RECORD_METADATA, "{}");
        first.write(tx, AILO_RECORD_CONVERSATION_ITEMS,
                    "[{\"id\":\"message-one\",\"wire\":{\"type\":\"message\","
                    "\"id\":\"message-one\",\"content\":\"hello\"},"
                    "\"canonical\":{\"type\":\"message\",\"id\":\"message-"
                    "one\",\"role\":\"user\",\"content\":\"hello\"}}]");
        return tx;
      };
      t = append();
      fail_marker = true;
      CHECK(first.api.commit(first.api.user_data, t, nullptr) ==
            AILO_IO_FAILED);
      first.api.abort(first.api.user_data, t);
      auto config = ailo_client_default_config();
      auto policy = ailo_openai_default_config();
      policy.namespace_id = "tenant";
      config.openai = &policy;
      config.source.local_path = argv[2];
      config.lazy = 1;
      ailo_client *raw = nullptr;
      CHECK(ailo_client_new(&config, &raw, nullptr) == AILO_OK);
      const std::unique_ptr<ailo_client, decltype(&ailo_client_destroy)> client(
          raw, ailo_client_destroy);
      t = append();
      cancel_marker = client.get();
      CHECK(commit_local_repository(
                t, static_cast<ailo::client::state *>(client->state),
                nullptr) == AILO_CANCELLED &&
            !cancel_marker.load());
      first.api.abort(first.api.user_data, t);
      CHECK(first.missing("response-two"));
      cancel_marker = client.get();
      ailo_api_info deletion{};
      CHECK(ailo_client_response_delete(
                client.get(), "response-one",
                [](void *, const void *, size_t) { return 1; }, nullptr,
                &deletion, nullptr) == AILO_CANCELLED &&
            !deletion.started && !cancel_marker.load() &&
            !first.missing("response-one"));
      // Maintenance must preserve the prior descriptors and avoid opening
      // persistent index documents for live aliases, even after a failed
      // publication replaced their alias documents.
      measure_maintenance_gets = true;
      collect_repository(first.owner);
      measure_maintenance_gets = false;
      CHECK(maintenance_index_gets == 0);
      current = first.open("conversation", AILO_RECORD_CONVERSATION);
      CHECK(
          first.read(current, AILO_RECORD_INPUT).find("\"ailo_revision\":1") !=
          std::string::npos);
      first.close(current);
      mode(work / "config/ailo/pouch.key", 0600);
      mode(work / "config/ailo", 0700);
      mode(work / "state/ailo", 0700);
      key = file(work / "config/ailo/pouch.key");
      CHECK(!key.empty());
    }
    // Reopen after the deliberately interrupted multi-record publication.
    {
      repository r;
      CHECK(!r.missing("response-one") && r.missing("response-two") &&
            r.missing("aborted") && r.missing("expired") &&
            r.missing("expired-chat", AILO_RECORD_CHAT));
      auto old = r.open("conversation", AILO_RECORD_CONVERSATION);
      CHECK(r.read(old, AILO_RECORD_INPUT).find("\"ailo_revision\":1") !=
            std::string::npos);
      r.close(old);
      const ailo_record_metadata response{"tenant",
                                          "response-two",
                                          AILO_RECORD_RESPONSE,
                                          ailo_u64_from_ulong(2),
                                          {},
                                          2 * 1024 * 1024};
      auto t = r.conversation("conversation", 1, &response);
      r.state(t, 2);
      r.write(t, AILO_RECORD_OUTPUT,
              "{\"id\":\"response-two\",\"model\":\"tiny\"}");
      r.write(t, AILO_RECORD_INPUT, "{}");
      r.write(t, AILO_RECORD_METADATA, "{}");
      r.write(t, AILO_RECORD_CONVERSATION_ITEMS,
              "[{\"id\":\"message-one\",\"wire\":{\"type\":\"message\",\"id\":"
              "\"message-one\",\"content\":\"hello\"},\"canonical\":{\"type\":"
              "\"message\",\"id\":\"message-one\",\"content\":\"hello\"}}]");
      r.commit(t);
      auto stored = r.open("response-two");
      CHECK(r.read(stored).find("response-two") != std::string::npos);
      r.close(stored);
      ailo_conversation_query q{
          "tenant", "conversation", nullptr, nullptr, 1, 0, 0};
      void *items = nullptr;
      CHECK(r.api.query(r.api.user_data, &q, &items, nullptr) == AILO_OK);
      CHECK(r.read(items).find("message-one") != std::string::npos);
      r.close(items);
      q.canonical = 1;
      CHECK(r.api.query(r.api.user_data, &q, &items, nullptr) == AILO_OK);
      CHECK(r.read(items).find("hello") != std::string::npos);
      r.close(items);
      CHECK(file(work / "config/ailo/pouch.key") == key);
      q.id = "independent";
      q.item_id = "message-one";
      items = nullptr;
      CHECK(r.api.query(r.api.user_data, &q, &items, nullptr) ==
                AILO_NOT_FOUND &&
            !items);
      const char *ids[] = {"message-one"};
      ailo_conversation_change duplicate{"tenant",
                                         "conversation",
                                         AILO_CONVERSATION_APPEND,
                                         ailo_u64_from_ulong(2),
                                         1024,
                                         nullptr,
                                         nullptr,
                                         ids,
                                         1};
      t = nullptr;
      CHECK(r.api.amend(r.api.user_data, &duplicate, &t, nullptr) ==
                AILO_INVALID_ARGUMENT &&
            !t);
    }
    for (const auto &entry :
         fs::recursive_directory_iterator(work / "state/ailo"))
      if (entry.is_regular_file())
        CHECK(file(entry.path()).find("sentinel-secret-payload") ==
              std::string::npos);
    // Missing original keys fail closed instead of generating a replacement.
    fs::rename(work / "config/ailo/pouch.key", work / "config/ailo/saved.key");
    {
      repository r;
      void *out = nullptr;
      ailo_u64 expiry{};
      CHECK(r.api.open(r.api.user_data, "tenant", AILO_RECORD_RESPONSE,
                       "response-one", &out, &expiry,
                       nullptr) == AILO_IO_FAILED &&
            !out);
      CHECK(!fs::exists(work / "config/ailo/pouch.key"));
      auto c = ailo_client_default_config();
      c.source.local_path = argv[2];
      c.lazy = 1;
      c.backend = AILO_BACKEND_CPU;
      auto api = ailo_openai_default_config();
      api.namespace_id = "tenant";
      c.openai = &api;
      ailo_client *client = nullptr;
      ailo_error error{};
      ailo_api_info info{};
      CHECK(ailo_client_new(&c, &client, &error) == AILO_OK);
      CHECK(client->response_retrieve(
                client, "response-one",
                [](void *, const void *, size_t) { return 1; }, nullptr, &info,
                &error) == AILO_IO_FAILED);
      CHECK(std::string(error.message).find("restore the original key") !=
            std::string::npos);
      ailo_client_destroy(client);
    }
    fs::rename(work / "config/ailo/saved.key", work / "config/ailo/pouch.key");
    unsetenv("XDG_STATE_HOME");
    unsetenv("XDG_CONFIG_HOME");
    {
      repository r;
      auto t = r.reserve("fallback");
      r.write(t, AILO_RECORD_OUTPUT, "{}");
      r.commit(t);
      CHECK(fs::exists(work / "home/.local/state/ailo") &&
            fs::exists(work / "home/.config/ailo/pouch.key"));
    }
    // The released SDK converts an uncompressed root on open. Preserve the
    // encryption key and original state bytes across conversion and reopen.
    {
      const auto root = (work / "uncompressed").string();
      const auto key_dir = (work / "uncompressed-key").string();
      const auto secret = key_dir + "/pouch.key";
      CHECK(::mkdir(root.c_str(), 0700) == 0);
      CHECK(::mkdir(key_dir.c_str(), 0700) == 0);
      lc_error error{};
      char *endpoint = nullptr;
      CHECK(lc_pouch_endpoint_build(root.c_str(), nullptr, 0, &endpoint,
                                    &error) == LC_OK);
      const char *endpoints[] = {endpoint};
      lc_pouch_settings settings;
      lc_pouch_settings_init(&settings);
      settings.set_mask = LC_POUCH_SETTING_CRYPTO_KEY_FILE |
                          LC_POUCH_SETTING_CRYPTO_GENERATE_KEY_FILE |
                          LC_POUCH_SETTING_COMPRESSION;
      settings.crypto_key_file = secret.c_str();
      settings.crypto_generate_key_file = 1;
      settings.compression = "none";
      lc_client_config setup;
      lc_client_config_init(&setup);
      setup.endpoints = endpoints;
      setup.endpoint_count = 1;
      setup.default_namespace = "fixture";
      setup.pouch_settings = &settings;
      lc_client *client = nullptr;
      CHECK(lc_client_open(&setup, &client, &error) == LC_OK);
      lc_acquire_req request{};
      request.ns = "fixture";
      request.key = "original";
      request.owner = "test";
      request.ttl_seconds = 60;
      lc_lease *lease = nullptr;
      CHECK(client->acquire(client, &request, &lease, &error) == LC_OK);
      const char payload[] = "{\"legacy\":\"retained\"}";
      lc_source *source = nullptr;
      CHECK(lc_source_from_memory(payload, sizeof(payload) - 1, &source,
                                  &error) == LC_OK);
      lc_update_opts update{};
      update.content_type = "application/json";
      CHECK(lease->update(lease, source, &update, &error) == LC_OK);
      source->close(source);
      CHECK(lease->release(lease, nullptr, &error) == LC_OK);
      client->close(client);
      lc_error_cleanup(&error);
      const auto original_key = file(secret);
      CHECK(file(fs::path(root) / "manifest").find("compression=none") !=
            std::string::npos);
      CHECK(!original_key.empty());
      auto config = ailo_openai_default_config();
      config.state_directory = root.c_str();
      config.encryption_key_file = secret.c_str();
      {
        repository r(config);
        auto transaction = r.reserve("compressed");
        r.write(transaction, AILO_RECORD_OUTPUT, body);
        r.commit(transaction);
        auto stored = r.open("compressed");
        CHECK(r.read(stored) == body);
        r.close(stored);
      }
      CHECK(file(fs::path(root) / "manifest").find("compression=zlib") !=
            std::string::npos);
      CHECK(file(secret) == original_key);
      CHECK(!fs::exists(fs::path(root) / ".compression-ready"));
      CHECK(!fs::exists(fs::path(root) / ".compression-work"));
      // Omission inherits the converted mode rather than converting it back.
      settings.set_mask &= ~LC_POUCH_SETTING_COMPRESSION;
      CHECK(lc_client_open(&setup, &client, &error) == LC_OK);
      std::string retained;
      lc_sink sink{};
      sink.impl = &retained;
      sink.write = [](lc_sink *s, const void *p, size_t n, lc_error *) {
        static_cast<std::string *>(s->impl)->append(
            static_cast<const char *>(p), n);
        return 1;
      };
      lc_get_res result{};
      CHECK(client->get_in_namespace(client, "fixture", "original", nullptr,
                                     &sink, &result, &error) == LC_OK);
      CHECK(retained == payload);
      lc_get_res_cleanup(&result);
      client->close(client);
      lc_error_cleanup(&error);
      lc_pouch_endpoint_free(endpoint);
      {
        repository r(config);
        auto stored = r.open("compressed");
        CHECK(r.read(stored) == body);
        r.close(stored);
      }
      CHECK(file(secret) == original_key);
    }
    // Actual model generation through the public receiver, using default Pouch.
    {
      auto c = ailo_client_default_config();
      c.source.local_path = argv[2];
      c.lazy = 1;
      c.backend = AILO_BACKEND_CPU;
      c.context_tokens = 512;
      c.threads = 1;
      auto api = ailo_openai_default_config();
      const auto root = (work / "real pouch %?#").string(),
                 secret = (work / "real-key/pouch.key").string();
      api.state_directory = root.c_str();
      api.encryption_key_file = secret.c_str();
      c.openai = &api;
      ailo_client *client = nullptr;
      ailo_error error{};
      ailo_api_info info{};
      std::string output;
      auto sink = [](void *u, const void *p, size_t n) {
        static_cast<std::string *>(u)->append(static_cast<const char *>(p), n);
        return 1;
      };
      CHECK(ailo_client_new(&c, &client, &error) == AILO_OK);
      CHECK(!fs::exists(root));
      const std::string chat =
          "{\"model\":\"local-model\",\"messages\":[{\"role\":\"user\","
          "\"content\":\"Hi\"}],\"stream\":true,\"max_completion_tokens\":1,"
          "\"temperature\":0}";
      CHECK(client->chat_completions(client, chat.data(), chat.size(), sink,
                                     &output, &info, &error) == AILO_OK &&
            !info.stored && !fs::exists(root) && !fs::exists(secret));
      output.clear();
      const std::string stored_chat = "{\"store\":true," + chat.substr(1);
      CHECK(client->chat_completions(client, stored_chat.data(),
                                     stored_chat.size(), sink, &output, &info,
                                     &error) == AILO_OK &&
            info.stored);
      const std::string chat_id = info.id;
      output.clear();
      const std::string request = "{\"input\":\"Hi\",\"stream\":true,\"max_"
                                  "output_tokens\":1,\"temperature\":0}";
      CHECK(client->responses(client, request.data(), request.size(), sink,
                              &output, &info, &error) == AILO_OK);
      CHECK(info.stored &&
            output.find("response.output_text.delta") != std::string::npos);
      const std::string id = info.id;
      output.clear();
      const std::string conversation_body = "{}";
      CHECK(client->conversation_create(client, conversation_body.data(),
                                        conversation_body.size(), sink, &output,
                                        &info, &error) == AILO_OK);
      const std::string conversation_id = info.id;
      ailo_client_destroy(client);
      output.clear();
      CHECK(ailo_client_new(&c, &client, &error) == AILO_OK);
      CHECK(client->conversation_retrieve(client, conversation_id.c_str(), sink,
                                          &output, &info, &error) == AILO_OK &&
            output.find(conversation_id) != std::string::npos);
      output.clear();
      CHECK(client->chat_retrieve(client, chat_id.c_str(), 0, sink, &output,
                                  &info, &error) == AILO_OK &&
            output.find(chat_id) != std::string::npos);
      output.clear();
      CHECK(client->response_retrieve(client, id.c_str(), sink, &output, &info,
                                      &error) == AILO_OK &&
            output.find(id) != std::string::npos);
      ailo_client_destroy(client);
      const auto absent = (work / "zdr-pouch").string(),
                 absent_key = (work / "zdr-key/pouch.key").string();
      api.state_directory = absent.c_str();
      api.encryption_key_file = absent_key.c_str();
      api.zero_data_retention = 1;
      CHECK(ailo_client_new(&c, &client, &error) == AILO_OK);
      output.clear();
      CHECK(client->responses(client, request.data(), request.size(), sink,
                              &output, &info, &error) == AILO_OK &&
            !info.stored);
      ailo_client_destroy(client);
      CHECK(!fs::exists(absent) && !fs::exists(absent_key));
      c.openai = nullptr;
      unsetenv("HOME");
      unsetenv("XDG_STATE_HOME");
      unsetenv("XDG_CONFIG_HOME");
      CHECK(ailo_client_new(&c, &client, &error) == AILO_OK);
      ailo_client_destroy(client);
    }
    std::cout << "Encrypted Pouch persistence, snapshots, pagination, "
                 "namespace isolation, cancellation, reservation conflicts, "
                 "atomic failure/recovery and XDG fallbacks passed\n";
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
