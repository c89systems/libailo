#include "ailo_store_internal.hpp"
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <lc/lc.h>
#include <openssl/crypto.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <thread>
#include <tuple>
#include <unistd.h>

namespace ailo {
namespace client {
namespace storage {
namespace {
constexpr size_t chunk_size = 32768;
constexpr size_t index_limit = 2 * 1024 * 1024;
// Descriptors can index 4096 rows with 256-byte IDs. Reserve space for
// escaped IDs, each row's chunk references and the record metadata.
constexpr size_t descriptor_limit = 16 * 1024 * 1024;
constexpr int item_protocol = 3;
constexpr uint64_t conversation_retention = 90 * 24 * 60 * 60;
constexpr char unknown_write[] =
    "Pouch write outcome is unknown. Reopen the store";
namespace fs = std::filesystem;
[[noreturn]] void fail(const char *s, ailo_status status = AILO_IO_FAILED) {
  throw failure(status, s);
}
void check_publication_cancelled(const state *request) {
  if (request && request->is_cancelled())
    fail("Cancelled before Pouch publication", AILO_CANCELLED);
}
void checked(int rc, lc_error &error) {
  std::unique_ptr<lc_error, decltype(&lc_error_cleanup)> cleanup(
      &error, lc_error_cleanup);
  if (rc == LC_OK)
    return;
  const auto status = rc == LC_ERR_NOMEM ? AILO_NO_MEMORY : AILO_IO_FAILED;
  std::string message = "Pouch storage operation failed";
  if (error.message && *error.message)
    message += std::string(": ") + error.message;
  throw failure(status, message);
}
std::string unique(const char *prefix) {
  ailo_api_info info{};
  api_identity(info, prefix);
  return info.id;
}
std::string alias(const std::string &ns, int protocol, const std::string &id) {
  const auto text = ns + '\0' + std::to_string(protocol) + '\0' + id;
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char *>(text.data()), text.size(),
         digest);
  std::string key = "a-";
  for (auto b : digest) {
    key += "0123456789abcdef"[b >> 4];
    key += "0123456789abcdef"[b & 15];
  }
  return key;
}
const char *space(const std::string &key) {
  return key.compare(0, 2, "b-") == 0 ? "ailo-data" : "ailo-index";
}
std::string absolute(const std::string &s) {
  if (s.empty() || s.front() != '/')
    fail("Pouch paths must be absolute", AILO_INVALID_ARGUMENT);
  return fs::path(s).lexically_normal().string();
}
std::string xdg(const char *name, const char *fallback) {
  const char *p = std::getenv(name);
  if (p && *p && *p == '/')
    return absolute(std::string(p) + "/ailo");
  p = std::getenv("HOME");
  if (!p || *p != '/')
    fail("An absolute HOME or XDG directory is required for Pouch",
         AILO_INVALID_ARGUMENT);
  return absolute(std::string(p) + fallback + "/ailo");
}
void directory(const std::string &s) {
  std::error_code ec;
  if (!fs::exists(s, ec)) {
    fs::create_directories(fs::path(s).parent_path(), ec);
    if (ec || (::mkdir(s.c_str(), 0700) && errno != EEXIST))
      fail("Cannot create private Pouch directory");
  }
  struct stat st{};
  if (::lstat(s.c_str(), &st) || !S_ISDIR(st.st_mode) ||
      st.st_uid != ::geteuid() || (st.st_mode & 077))
    fail("Pouch directories must be owned by this user and have mode 0700");
}
bool contains_store_data(fs::path root, const fs::path &key) {
  // An empty directory chain reserved for the key is not a Pouch store.
  const fs::directory_iterator end;
  for (;;) {
    auto entry = fs::directory_iterator(root);
    if (entry == end)
      return false;
    const auto child = entry->path();
    const auto type = entry->symlink_status();
    const auto tail = key.lexically_relative(child);
    if (++entry != end || !fs::is_directory(type) || tail.empty() ||
        tail == "." || *tail.begin() == "..")
      return true;
    root = child;
  }
}
struct transaction;
struct reader {
  std::shared_ptr<record> snapshot;
  std::vector<blob> selected;
  std::vector<std::shared_ptr<record>> pins;
  bool array = false;
};
using item_position = std::tuple<std::string, std::string, uint64_t>;
item_position position(const record &item) {
  return {item.ns, item.parent, item.ordinal};
}
using chat_position = std::tuple<std::string, uint64_t, std::string>;
chat_position chat_key(const record &chat) {
  return {chat.ns, chat.created, chat.id};
}
struct store {
  std::mutex mutex;
  std::condition_variable wake;
  bool stopping = false;
  lc_client *client = nullptr;
  std::string root, key_file;
  std::function<uint64_t()> clock;
  std::map<std::string, std::shared_ptr<record>> records;
  // Rebuilt from durable aliases on open and published with them in memory.
  std::map<item_position, std::shared_ptr<record>> item_order;
  std::map<chat_position, std::shared_ptr<record>> chat_order;
  std::vector<std::weak_ptr<record>> versions;
  std::set<std::string> reservations, active_objects, objects;
  size_t reserved_bytes = 0;
  std::array<unsigned char, 32> replay_key{};
  bool replay_key_loaded = false;
  bool write_outcome_unknown = false;
  std::thread maintenance;
  explicit store(std::string, std::string, std::function<uint64_t()>);
  uint64_t now() const { return clock(); }
  void require_consistent() const {
    if (write_outcome_unknown)
      fail(unknown_write);
  }
  ~store();
  void initialize();
  bool get(const std::string &, byte_sink, const char *ns = nullptr);
  std::string get(const std::string &, size_t maximum = index_limit);
  void put(const std::string &, std::string_view, const char *ns = nullptr,
           const state *request = nullptr, uint64_t deadline = 0);
  void remove(const std::string &);
  std::vector<std::string> keys(const char *, const char *);
  void read(const blob &, byte_sink);
  void publish(const std::vector<std::shared_ptr<record>> &,
               const std::vector<std::string> & = {}, uint64_t = 0,
               const state *request = nullptr);
  void collect();
  bool archive_id_in_use(const std::string &key);
  void pin(const std::shared_ptr<record> &r) { versions.push_back(r); }
  std::shared_ptr<record> find(const char *, int, const char *, uint64_t);
};
struct builder {
  store &owner;
  blob result;
  std::string pending;
  std::set<std::string> *allocated;
  explicit builder(store &s, std::set<std::string> *keys = nullptr)
      : owner(s), allocated(keys) {
    pending.reserve(chunk_size);
  }
  void flush() {
    if (pending.empty())
      return;
    const auto key = unique("b-");
    std::string encoded((pending.size() + 2) / 3 * 4, '\0');
    size_t size = 0;
    if (lonejson_base64_encode(pending.data(), pending.size(),
                               LONEJSON_BASE64_STANDARD, encoded.data(),
                               encoded.size(), &size,
                               nullptr) != LONEJSON_STATUS_OK)
      fail("Cannot encode Pouch storage chunk");
    value v;
    v.fields["kind"] = value(std::string("chunk"));
    v.fields["data"] = value(std::move(encoded));
    owner.active_objects.insert(key);
    if (allocated)
      allocated->insert(key);
    owner.put(key, encode(v, 65536));
    result.chunks.push_back(key);
    pending.clear();
  }
  void write(const void *bytes, size_t size) {
    const char *p = static_cast<const char *>(bytes);
    result.size += size;
    while (size) {
      const size_t n = std::min(size, chunk_size - pending.size());
      pending.append(p, n);
      p += n;
      size -= n;
      if (pending.size() == chunk_size)
        flush();
    }
  }
  blob finish() {
    flush();
    return result;
  }
};
struct transaction {
  std::shared_ptr<store> owner;
  std::shared_ptr<record> base, result, response;
  std::map<int, std::unique_ptr<builder>> parts;
  std::set<std::string> held, objects;
  size_t maximum = 0, bytes = 0;
  std::string removed;
  bool conversation = false;
  ailo_conversation_action action = AILO_CONVERSATION_CREATE;
  explicit transaction(std::shared_ptr<store> s, size_t n)
      : owner(std::move(s)), maximum(n) {}
  ~transaction() {
    for (const auto &key : held)
      owner->reservations.erase(key);
    for (const auto &p : parts)
      for (const auto &key : p.second->result.chunks)
        owner->active_objects.erase(key);
    for (const auto &key : objects)
      owner->active_objects.erase(key);
    owner->reserved_bytes -= maximum;
  }
  void hold(const std::string &key) {
    if (owner->reservations.count(key))
      fail("Pouch record already has an active writer", AILO_BUSY);
    held.insert(key);
    owner->reservations.insert(key);
  }
  void admit() {
    struct statvfs disk{};
    if (::statvfs(owner->root.c_str(), &disk))
      fail("Cannot inspect Pouch storage capacity");
    const uint64_t free = uint64_t(disk.f_bavail) * disk.f_frsize;
    if (maximum > SIZE_MAX - owner->reserved_bytes ||
        uint64_t(maximum) + owner->reserved_bytes > free / 2)
      fail("Pouch has insufficient unreserved storage capacity",
           AILO_OUT_OF_RANGE);
    owner->reserved_bytes += maximum;
  }
};
// Streaming extraction of wire/canonical row values. Only IDs are accumulated.
std::vector<row> rows(store &s, const blob &input, bool paired,
                      std::set<std::string> &allocated) {
  std::vector<row> result;
  std::unique_ptr<builder> wire, canonical;
  std::unique_ptr<wire_json> wout, cout;
  row current;
  events parser(
      [&](event e, const path &p, std::string_view v) {
        if (e == event::object && p.size() == 1) {
          current = {};
          if (!paired) {
            wire = std::make_unique<builder>(s, &allocated);
            wout = std::make_unique<wire_json>(
                [&](const void *x, size_t n) { wire->write(x, n); });
          }
        }
        if (e == event::string_chunk && p.size() == 2 && p[1] == "id") {
          if (v.size() > 256 - current.id.size())
            fail("Stored item ID exceeds its limit");
          current.id.append(v);
        }
        if (paired && p.size() == 2 && e == event::object &&
            (p[1] == "wire" || p[1] == "canonical")) {
          if (p[1] == "wire") {
            wire = std::make_unique<builder>(s, &allocated);
            wout = std::make_unique<wire_json>(
                [&](const void *x, size_t n) { wire->write(x, n); });
          } else {
            canonical = std::make_unique<builder>(s, &allocated);
            cout = std::make_unique<wire_json>(
                [&](const void *x, size_t n) { canonical->write(x, n); });
          }
        }
        if (!paired && p.size() >= 1 && wout)
          forward(*wout, e, v);
        if (paired && p.size() >= 2) {
          if (p[1] == "wire" && wout)
            forward(*wout, e, v);
          if (p[1] == "canonical" && cout)
            forward(*cout, e, v);
        }
        if (e == event::object_end && p.size() == 1) {
          if (current.id.empty() || !wout)
            fail("Invalid stored item row");
          wout->finish();
          current.wire = wire->finish();
          wout.reset();
          wire.reset();
          if (cout) {
            cout->finish();
            current.canonical = canonical->finish();
            cout.reset();
            canonical.reset();
          }
          for (const auto *b : {&current.wire, &current.canonical})
            for (const auto &key : b->chunks)
              allocated.insert(key);
          result.push_back(std::move(current));
        }
      },
      input.size);
  s.read(input, [&](const void *p, size_t n) { parser.push(p, n); });
  parser.finish();
  return result;
}
void attributes(store &s, record &r) {
  for (auto part : {AILO_RECORD_OUTPUT, AILO_RECORD_METADATA}) {
    auto found = r.parts.find(part);
    if (found == r.parts.end())
      continue;
    std::string text;
    events parser(
        [&](event e, const path &p, std::string_view v) {
          const bool select = p.size() == 1 &&
                              (part == AILO_RECORD_METADATA || p[0] == "model");
          if (!select)
            return;
          if (e == event::string)
            text.clear();
          if (e == event::string_chunk) {
            if (v.size() > 4096 - text.size())
              fail("Stored metadata exceeds its limit");
            text.append(v);
          }
          if (e == event::string_end) {
            if (part == AILO_RECORD_METADATA)
              r.metadata[p[0]] = text;
            else
              r.model = text;
          }
        },
        found->second.size);
    s.read(found->second, [&](const void *p, size_t n) { parser.push(p, n); });
    parser.finish();
  }
}
void store::put(const std::string &key, std::string_view text, const char *ns,
                const state *request, uint64_t deadline) {
  require_consistent();
  if (deadline && deadline <= now())
    fail("Conversation expired before publication", AILO_NOT_FOUND);
  lc_error error{};
  lc_acquire_req req{};
  req.ns = ns ? ns : space(key);
  req.key = key.c_str();
  req.owner = "libailo";
  req.ttl_seconds = 60;
  lc_lease *lease = nullptr;
  checked(client->acquire(client, &req, &lease, &error), error);
  lc_source *source = nullptr;
  auto rollback = [&] {
    lc_release_req options{};
    options.rollback = 1;
    lc_error ignored{};
    const bool released = lease->release(lease, &options, &ignored) == LC_OK;
    if (!released)
      lease->close(lease);
    lease = nullptr;
    lc_error_cleanup(&ignored);
    return released;
  };
  auto check_deadline_and_cancellation = [&] {
    const bool expired = deadline && deadline <= now();
    check_publication_cancelled(request);
    if (expired)
      fail("Conversation expired before publication", AILO_NOT_FOUND);
  };
  try {
    checked(lc_source_from_memory(text.data(), text.size(), &source, &error),
            error);
    lc_update_opts opts{};
    opts.content_type = "application/json";
    if (!ns)
      objects.insert(key);
    check_deadline_and_cancellation();
    checked(lease->update(lease, source, &opts, &error), error);
    const lc_version staged_version = lease->version;
    source->close(source);
    source = nullptr;
    // Pouch stages an ordinary lease update. The non-rollback release decides
    // and publishes it. Cancellation or expiry during staging must roll back.
    check_deadline_and_cancellation();
    if (deadline && lease->lease_expires_at_unix <= 0)
      fail("Pouch returned a lease without a deadline");
    if (deadline &&
        deadline < static_cast<uint64_t>(lease->lease_expires_at_unix)) {
      // Shorten the existing implicit transaction only when its native lease
      // would outlive the record. Pouch checks this absolute deadline under
      // the vote lock, including when release waits after our last check.
      lc_txn_participant participant{};
      participant.ns = lease->ns;
      participant.key = lease->key;
      lc_txn_decision_req prepare{};
      prepare.txn_id = lease->txn_id;
      prepare.participants = &participant;
      prepare.participant_count = 1;
      prepare.expires_at_unix = static_cast<lc_unix_seconds>(deadline);
      lc_txn_decision_res prepared{};
      const auto status =
          client->txn_prepare(client, &prepare, &prepared, &error);
      const bool ready =
          prepared.state && !std::strcmp(prepared.state, "prepare");
      lc_txn_decision_res_cleanup(&prepared);
      checked(status, error);
      if (!ready)
        fail("Pouch could not apply the publication deadline");
      check_deadline_and_cancellation();
    }
    std::exception_ptr release_failure;
    const auto rc = lease->release(lease, nullptr, &error);
    bool released = rc == LC_OK;
    if (released)
      lease = nullptr;
    try {
      checked(rc, error);
    } catch (...) {
      release_failure = std::current_exception();
      // A rollback request cannot reverse an already durable COMMIT, but can
      // roll back an undecided write or finish replay of a committed decision.
      released = rollback();
    }

    // Even successful release can have rolled back an expired lease. Check
    // public metadata without fetching the staged document or its payload.
    lc_describe_req describe_request{req.ns, req.key};
    lc_describe_res observation{};
    const auto observed =
        client->describe(client, &describe_request, &observation, &error);
    const bool absent = observed == LC_ERR_SERVER && error.http_status == 404;
    const bool settled = absent || (observed == LC_OK && !observation.lease_id);
    const bool published =
        observed == LC_OK && settled && observation.version == staged_version;
    lc_describe_res_cleanup(&observation);
    if (!settled || (!released && !published)) {
      write_outcome_unknown = true;
      const std::unique_ptr<lc_error, decltype(&lc_error_cleanup)> cleanup(
          &error, lc_error_cleanup);
      std::string message = unknown_write;
      if (observed != LC_OK && !absent && error.message && *error.message) {
        message += std::string(" (") + error.message + ")";
      } else if (release_failure) {
        try {
          std::rethrow_exception(release_failure);
        } catch (const std::exception &cause) {
          message += std::string(" (") + cause.what() + ")";
        }
      }
      throw failure(AILO_IO_FAILED, message);
    }
    lc_error_cleanup(&error);
    if (!published) {
      if (release_failure)
        std::rethrow_exception(release_failure);
      check_deadline_and_cancellation();
      fail("Pouch released a write without publishing it");
    }
  } catch (...) {
    if (source)
      source->close(source);
    if (lease)
      rollback();
    throw;
  }
}
bool store::get(const std::string &key, byte_sink output, const char *ns) {
  struct target {
    byte_sink &output;
    std::exception_ptr error;
  } t{output, {}};
  lc_sink sink{};
  sink.impl = &t;
  sink.write = [](lc_sink *s, const void *p, size_t n, lc_error *) {
    auto &t = *static_cast<target *>(s->impl);
    try {
      t.output(p, n);
      return 1;
    } catch (...) {
      t.error = std::current_exception();
      return 0;
    }
  };
  lc_get_res result{};
  lc_error error{};
  const int rc =
      client->get_in_namespace(client, ns ? ns : space(key), key.c_str(),
                               nullptr, &sink, &result, &error);
  const bool found = !result.no_content;
  lc_get_res_cleanup(&result);
  if (t.error) {
    lc_error_cleanup(&error);
    std::rethrow_exception(t.error);
  }
  checked(rc, error);
  return found;
}
std::string store::get(const std::string &key, size_t maximum) {
  std::string text;
  if (!get(key, [&](const void *p, size_t n) {
        if (n > maximum - text.size())
          fail("Pouch index record exceeds its byte limit");
        text.append(static_cast<const char *>(p), n);
      }))
    return {};
  return text;
}
void store::remove(const std::string &key) {
  lc_error error{};
  lc_acquire_req req{};
  lc_lease *lease = nullptr;
  req.ns = space(key);
  req.key = key.c_str();
  req.owner = "libailo";
  req.ttl_seconds = 60;
  checked(client->acquire(client, &req, &lease, &error), error);
  try {
    checked(lease->remove(lease, nullptr, &error), error);
    checked(lease->release(lease, nullptr, &error), error);
  } catch (...) {
    lc_release_req rollback{};
    rollback.rollback = 1;
    if (lease->release(lease, &rollback, &error) != LC_OK)
      lease->close(lease);
    lc_error_cleanup(&error);
    throw;
  }
  // An expired lease can report successful release after rolling back the
  // removal. Keep the key in the retry inventory until the body is gone.
  if (get(key, [](const void *, size_t) {}))
    fail("Pouch released a removal without publishing it");
  objects.erase(key);
}
std::vector<std::string> store::keys(const char *ns, const char *selector) {
  struct capture {
    std::vector<std::string> keys;
    std::string key;
    std::exception_ptr error;
  } c;
  lc_query_key_handler handler{};
  handler.begin = [](void *u, lc_error *) {
    static_cast<capture *>(u)->key.clear();
    return 1;
  };
  handler.chunk = [](void *u, const char *p, size_t n, lc_error *) {
    auto &c = *static_cast<capture *>(u);
    try {
      if (n > 256 - c.key.size())
        fail("Invalid Pouch key");
      c.key.append(p, n);
      return 1;
    } catch (...) {
      c.error = std::current_exception();
      return 0;
    }
  };
  handler.end = [](void *u, lc_error *) {
    auto &c = *static_cast<capture *>(u);
    try {
      c.keys.push_back(c.key);
      return 1;
    } catch (...) {
      c.error = std::current_exception();
      return 0;
    }
  };
  std::string cursor;
  do {
    lc_query_req req{};
    req.ns = ns;
    req.engine = "scan";
    req.selector_json = selector;
    req.limit = 256;
    req.cursor = cursor.empty() ? nullptr : cursor.c_str();
    lc_query_res result{};
    lc_error error{};
    const int rc =
        client->query_keys(client, &req, &handler, &c, &result, &error);
    cursor = result.cursor ? result.cursor : "";
    lc_query_res_cleanup(&result);
    if (c.error) {
      lc_error_cleanup(&error);
      std::rethrow_exception(c.error);
    }
    checked(rc, error);
  } while (!cursor.empty());
  return c.keys;
}
void store::read(const blob &b, byte_sink sink) {
  size_t total = 0;
  std::unique_ptr<unsigned char[]> bytes;
  if (!b.chunks.empty())
    bytes.reset(new unsigned char[chunk_size]);
  for (const auto &key : b.chunks) {
    const auto text = get(key);
    if (text.empty())
      fail("Pouch payload chunk is missing");
    const auto encoded = parse(text, 65536).at("data").str();
    size_t n = 0;
    if (lonejson_base64_decode(encoded.data(), encoded.size(),
                               LONEJSON_BASE64_STANDARD, bytes.get(),
                               chunk_size, &n, nullptr) != LONEJSON_STATUS_OK ||
        n > b.size - total)
      fail("Invalid Pouch payload chunk");
    sink(bytes.get(), n);
    total += n;
  }
  if (total != b.size)
    fail("Incomplete Pouch payload");
}
std::shared_ptr<record> store::find(const char *ns, int protocol,
                                    const char *id, uint64_t now) {
  require_consistent();
  auto p = records.find(alias(ns, protocol, id));
  if (p == records.end() || (p->second->expires && p->second->expires <= now))
    fail("Stored record was not found", AILO_NOT_FOUND);
  return p->second;
}
void store::publish(const std::vector<std::shared_ptr<record>> &changed,
                    const std::vector<std::string> &removed,
                    uint64_t previous_expiry, const state *request) {
  const auto marker = unique("c-");
  // Stage nodes only for changed aliases before publishing the durable marker.
  decltype(records) staged;
  std::vector<std::pair<std::string, value>> aliases;
  for (const auto &r : changed) {
    r->descriptor = unique("d-");
    r->marker = marker;
    r->alias = alias(r->ns, r->protocol, r->id);
    put(r->descriptor, encode(describe(*r), descriptor_limit));
    value a;
    a.fields["kind"] = value(std::string("alias"));
    a.fields["current"] = value(r->descriptor);
    a.fields["commit"] = value(marker);
    a.fields["previous"] =
        value(records.count(r->alias) ? records.at(r->alias)->descriptor : "");
    aliases.emplace_back(r->alias, std::move(a));
    staged[r->alias] = r;
    pin(r);
  }
  for (const auto &key : removed) {
    value a;
    a.fields["kind"] = value(std::string("alias"));
    a.fields["current"] = value(std::string());
    a.fields["commit"] = value(marker);
    a.fields["previous"] =
        value(records.count(key) ? records.at(key)->descriptor : "");
    aliases.emplace_back(key, std::move(a));
    staged.erase(key);
  }
  decltype(item_order) ordered;
  decltype(chat_order) chats;
  for (const auto &entry : staged)
    if (entry.second->protocol == item_protocol) {
      auto where = position(*entry.second);
      if (item_order.count(where) ||
          !ordered.emplace(std::move(where), entry.second).second)
        fail("Duplicate conversation item position");
    } else if (entry.second->protocol == AILO_RECORD_CHAT) {
      if (!chats.emplace(chat_key(*entry.second), entry.second).second)
        fail("Duplicate Chat completion position");
    }
  std::vector<item_position> retired;
  std::vector<chat_position> retired_chats;
  // Edits can rewrite the response header. Retire the previous key even if
  // its position was unchanged, while existing readers keep the old record.
  for (const auto &entry : chats) {
    const auto previous = records.find(entry.second->alias);
    if (previous != records.end())
      retired_chats.push_back(chat_key(*previous->second));
  }
  for (const auto &key : removed) {
    const auto previous = records.find(key);
    if (previous == records.end())
      continue;
    if (previous->second->protocol == item_protocol)
      retired.push_back(position(*previous->second));
    if (previous->second->protocol == AILO_RECORD_CHAT)
      retired_chats.push_back(chat_key(*previous->second));
  }
  for (const auto &a : aliases)
    put(a.first, encode(a.second));
  // Check both the old lifetime and the new descriptor's lifetime when
  // publishing the shared marker. Until then all staged aliases fall back to
  // their previous descriptors, including on reopen.
  auto deadline = previous_expiry;
  for (const auto &r : changed)
    if (r->protocol == AILO_RECORD_CONVERSATION && r->expires &&
        (!deadline || r->expires < deadline))
      deadline = r->expires;
  // One durable KV publication governs all response/conversation/item aliases.
  put(marker, "{\"kind\":\"commit\"}", nullptr, request, deadline);
  // The staged maps use the same allocator. Merge moves new nodes, leaving
  // replacements to apply through existing entries without allocating.
  records.merge(staged);
  for (auto &entry : staged)
    records.find(entry.first)->second = std::move(entry.second);
  for (const auto &key : removed)
    records.erase(key);
  item_order.merge(ordered);
  for (const auto &where : retired)
    item_order.erase(where);
  for (const auto &where : retired_chats)
    chat_order.erase(where);
  chat_order.merge(chats);
}

bool store::archive_id_in_use(const std::string &key) {
  const auto found = records.find(key);
  if (found == records.end())
    return false;
  const auto &record = *found->second;
  const auto parent =
      record.protocol == item_protocol
          ? records.find(
                alias(record.ns, AILO_RECORD_CONVERSATION, record.parent))
          : found;
  if (parent == records.end() || !parent->second->expires ||
      parent->second->expires > now() || reservations.count(parent->first))
    return true;

  // Only an expired family that conflicts with this ID needs retirement on
  // admission. Use its ordered item range and publish the removals together.
  // Previously admitted snapshots still pin their own descriptors and data.
  const auto &conversation = *parent->second;
  auto row = item_order.lower_bound({conversation.ns, conversation.id, 0});
  const auto last =
      item_order.upper_bound({conversation.ns, conversation.id, UINT64_MAX});
  std::vector<std::string> retired{parent->first};
  for (; row != last; ++row) {
    if (reservations.count(row->second->alias))
      return true;
    retired.push_back(row->second->alias);
  }
  publish({}, retired);
  return false;
}

store::store(std::string path, std::string key, std::function<uint64_t()> time)
    : root(std::move(path)), key_file(std::move(key)), clock(std::move(time)) {
  directory(root);
  if (!fs::exists(key_file) &&
      contains_store_data(root, fs::weakly_canonical(key_file)))
    fail("Pouch key is missing for an existing store; restore the original key "
         "file");
  directory(fs::path(key_file).parent_path().string());
  try {
    initialize();
    maintenance = std::thread([this] {
      std::unique_lock<std::mutex> lock(mutex);
      while (!wake.wait_for(lock, std::chrono::seconds(60),
                            [&] { return stopping; })) {
        try {
          collect();
        } catch (...) { /* Retry maintenance after transient I/O errors. */
        }
      }
    });
  } catch (...) {
    if (client) {
      client->close(client);
      client = nullptr;
    }
    throw;
  }
}
void store::initialize() {
  lc_error error{};
  char *raw_endpoint = nullptr;
  checked(
      lc_pouch_endpoint_build(root.c_str(), nullptr, 0, &raw_endpoint, &error),
      error);
  std::unique_ptr<char, decltype(&lc_pouch_endpoint_free)> endpoint(
      raw_endpoint, lc_pouch_endpoint_free);
  const char *endpoints[] = {endpoint.get()};
  lc_pouch_settings settings{};
  lc_pouch_settings_init(&settings);
  settings.set_mask =
      LC_POUCH_SETTING_DURABLE_SYNC | LC_POUCH_SETTING_CRYPTO_KEY_FILE |
      LC_POUCH_SETTING_CRYPTO_GENERATE_KEY_FILE |
      LC_POUCH_SETTING_QUERY_INDEXING | LC_POUCH_SETTING_COMPRESSION;
  settings.durable_sync = 1;
  settings.crypto_key_file = key_file.c_str();
  settings.crypto_generate_key_file = 1;
  settings.query_indexing_enabled = 0;
  settings.compression = "zlib";
  lc_client_config config{};
  lc_client_config_init(&config);
  config.endpoints = endpoints;
  config.endpoint_count = 1;
  config.pouch_settings = &settings;
  config.default_namespace = "ailo-index";
  checked(lc_client_open(&config, &client, &error), error);
  // No selector means Pouch enumerates metadata without opening payloads or
  // allocating query-parser state on borrowed application/Lua threads.
  for (const auto &key : keys("ailo-index", nullptr))
    objects.insert(key);
  for (const auto &key : keys("ailo-data", nullptr))
    objects.insert(key);
  for (const auto &key : objects)
    if (key.compare(0, 2, "a-") == 0) {
      const auto text = get(key);
      if (text.empty())
        continue; // An interrupted first put has no published body.
      const auto a = parse(text);
      const auto mark = a.at("commit").str();
      const bool committed = !get(mark).empty();
      const auto desc = a.at(committed ? "current" : "previous").str();
      if (desc.empty())
        continue;
      const auto descriptor = get(desc, descriptor_limit);
      if (descriptor.empty())
        fail("Pouch record descriptor is missing");
      auto r = describe(parse(descriptor, descriptor_limit));
      r->alias = key;
      r->descriptor = desc;
      r->marker = committed ? mark : "";
      if (alias(r->ns, r->protocol, r->id) != key)
        fail("Pouch record identity does not match its index");
      records.emplace(key, r);
      if (r->protocol == item_protocol &&
          !item_order.emplace(position(*r), r).second)
        fail("Duplicate conversation item position");
      if (r->protocol == AILO_RECORD_CHAT &&
          !chat_order.emplace(chat_key(*r), r).second)
        fail("Duplicate Chat completion position");
      pin(r);
    }
  collect();
}
store::~store() {
  {
    std::lock_guard<std::mutex> lock(mutex);
    stopping = true;
    wake.notify_all();
  }
  if (maintenance.joinable())
    maintenance.join();
  if (client)
    client->close(client);
  OPENSSL_cleanse(replay_key.data(), replay_key.size());
}
void store::collect() {
  require_consistent();
  std::vector<std::string> expired;
  std::set<std::pair<std::string, std::string>> conversations;
  const auto time = now();
  for (const auto &p : records)
    if (p.second->expires && p.second->expires <= time &&
        !reservations.count(p.first)) {
      expired.push_back(p.first);
      if (p.second->protocol == AILO_RECORD_CONVERSATION)
        conversations.emplace(p.second->ns, p.second->id);
    }
  for (const auto &p : records)
    if (p.second->protocol == item_protocol &&
        conversations.count({p.second->ns, p.second->parent}) &&
        !reservations.count(p.first))
      expired.push_back(p.first);
  if (!expired.empty())
    publish({}, expired);
  std::set<std::string> live = active_objects;
  for (const auto &p : records)
    live.insert(p.first);
  auto keep_blob = [&](const blob &b) {
    live.insert(b.chunks.begin(), b.chunks.end());
  };
  for (auto it = versions.begin(); it != versions.end();) {
    if (auto r = it->lock()) {
      live.insert(r->descriptor);
      if (!r->marker.empty())
        live.insert(r->marker);
      for (const auto &p : r->parts)
        keep_blob(p.second);
      for (const auto &p : r->pages)
        for (const auto &row : p.second) {
          keep_blob(row.wire);
          keep_blob(row.canonical);
        }
      ++it;
    } else
      it = versions.erase(it);
  }
  // Every remaining alias has a resident record. Recovery and publication
  // pin its descriptor and committed marker above. An interrupted alias
  // update can only fall back to that same resident descriptor.
  // Remove unused aliases before collecting tombstones and payloads so a
  // crash cannot make a removed alias fall back to its previous descriptor.
  auto all = objects;
  for (const auto &key : all)
    if (key.compare(0, 2, "a-") == 0 && !live.count(key))
      remove(key);
  all = objects;
  for (const auto &key : all)
    if (!live.count(key) && !reservations.count(key))
      remove(key);
}
std::shared_ptr<record> fresh(const ailo_record_metadata &m) {
  auto r = std::make_shared<record>();
  r->ns = m.namespace_id;
  r->id = m.id;
  r->protocol = m.protocol;
  r->created = detail::to_native(m.created_at);
  r->expires = detail::to_native(m.expires_at);
  return r;
}
void complete(transaction &tx, const state *request) {
  auto &s = *tx.owner;
  const auto time = s.now();
  const auto previous_expiry =
      tx.conversation && tx.base ? tx.base->expires : 0;
  if (previous_expiry && previous_expiry <= time)
    fail("Conversation expired before commit", AILO_NOT_FOUND);
  for (const auto &p : tx.parts) {
    auto b = p.second->finish();
    if (!tx.conversation)
      tx.result->parts[p.first] = std::move(b);
    else if (p.first == AILO_RECORD_CONVERSATION_STATE)
      tx.result->parts[AILO_RECORD_INPUT] = std::move(b);
    else if (p.first == AILO_RECORD_OUTPUT && !tx.response)
      tx.result->parts[p.first] = std::move(b);
  }
  std::vector<std::shared_ptr<record>> changed;
  std::vector<std::string> removed;
  if (tx.conversation) {
    auto &r = *tx.result;
    if (tx.response) {
      tx.response->parts.clear();
      for (const auto &p : tx.parts)
        if (p.first != AILO_RECORD_CONVERSATION_STATE &&
            p.first != AILO_RECORD_CONVERSATION_ITEMS)
          tx.response->parts[p.first] = p.second->result;
      // Response OUTPUT belongs to the response, never the conversation header.
      if (tx.base)
        r.parts[AILO_RECORD_OUTPUT] = tx.base->parts.at(AILO_RECORD_OUTPUT);
      changed.push_back(tx.response);
    }
    if (!tx.removed.empty())
      removed.push_back(alias(r.ns, item_protocol, tx.removed));
    auto found = tx.parts.find(AILO_RECORD_CONVERSATION_ITEMS);
    r.ordinal = tx.base ? tx.base->ordinal : 0;
    std::set<std::string> new_ids;
    if (found != tx.parts.end())
      for (auto &item : rows(s, found->second->result, true, tx.objects)) {
        auto child = std::make_shared<record>();
        child->ns = r.ns;
        child->id = item.id;
        child->parent = r.id;
        child->protocol = item_protocol;
        child->ordinal = ++r.ordinal;
        const auto key = alias(r.ns, item_protocol, item.id);
        if (s.archive_id_in_use(key) || !new_ids.insert(key).second)
          fail("Conversation item IDs must be unique within the namespace",
               AILO_INVALID_ARGUMENT);
        if (s.reservations.count(key) && !tx.held.count(key))
          fail("Conversation item ID is reserved", AILO_BUSY);
        child->parts[AILO_RECORD_OUTPUT] = item.wire;
        if (item.canonical.size)
          child->parts[AILO_RECORD_INPUT] = item.canonical;
        changed.push_back(std::move(child));
      }
    r.revision = tx.base ? tx.base->revision + 1 : 1;
    if (tx.action == AILO_CONVERSATION_DELETE) {
      // Explicit deletion retains the independently readable archive.
      r.expires = 0;
    } else if (tx.action == AILO_CONVERSATION_CREATE ||
               (tx.action == AILO_CONVERSATION_APPEND && !new_ids.empty())) {
      if (time > UINT64_MAX - conversation_retention)
        fail("Conversation retention deadline exceeds its range",
             AILO_OUT_OF_RANGE);
      r.expires = time + conversation_retention;
    }
  }
  changed.push_back(tx.result);
  for (auto &r : changed)
    if (r->protocol == AILO_RECORD_CHAT ||
        r->protocol == AILO_RECORD_RESPONSE) {
      r->metadata.clear();
      attributes(s, *r);
      for (auto part :
           {AILO_RECORD_CHAT_MESSAGES, AILO_RECORD_RESPONSE_INPUT_ITEMS})
        if (r->parts.count(part) && tx.parts.count(part))
          r->pages[part] = rows(s, r->parts.at(part), false, tx.objects);
    }
  // Check final retained size too: metadata edits cannot bypass the quota by
  // retaining untouched sections from their previous version.
  for (const auto &r : changed)
    if (r->protocol != item_protocol) {
      size_t n = 0;
      for (const auto &p : r->parts) {
        if (p.second.size > tx.maximum - n)
          fail("Stored record exceeds its byte limit", AILO_OUT_OF_RANGE);
        n += p.second.size;
      }
    }
  s.publish(changed, removed, previous_expiry, request);
}
struct provider {
  std::string root, key_file;
  std::function<uint64_t()> clock;
  std::shared_ptr<store> instance;
  std::mutex mutex;
  explicit provider(const ailo_openai_config &c, std::function<uint64_t()> time)
      : root(c.state_directory ? absolute(c.state_directory) : ""),
        key_file(c.encryption_key_file ? absolute(c.encryption_key_file) : ""),
        clock(time ? std::move(time) : std::function<uint64_t()>(api_now)) {}
  std::shared_ptr<store> get() {
    std::lock_guard<std::mutex> lock(mutex);
    if (instance)
      return instance;
    if (root.empty())
      root = xdg("XDG_STATE_HOME", "/.local/state");
    if (key_file.empty())
      key_file = xdg("XDG_CONFIG_HOME", "/.config") + "/pouch.key";
    static std::mutex registry_mutex;
    static std::map<std::string, std::weak_ptr<store>> registry;
    std::lock_guard<std::mutex> guard(registry_mutex);
    directory(root);
    root = fs::canonical(root).string();
    if (auto existing = registry[root].lock()) {
      if (existing->key_file != key_file)
        fail("Pouch root is already open with a different key file",
             AILO_INVALID_ARGUMENT);
      return instance = std::move(existing);
    }
    instance = std::make_shared<store>(root, key_file, clock);
    registry[root] = instance;
    return instance;
  }
};
template <class F> ailo_status boundary(ailo_error *error, F work) noexcept {
  try {
    work();
    return AILO_OK;
  } catch (const failure &f) {
    return ailo_error_set(error, f.status, f.what());
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Pouch repository allocation failed");
  } catch (...) {
    return ailo_error_set(error, AILO_IO_FAILED,
                          "Pouch repository operation failed");
  }
}
std::unique_ptr<transaction> begin(std::shared_ptr<store> s, size_t size) {
  s->require_consistent();
  auto tx = std::make_unique<transaction>(std::move(s), 0);
  tx->maximum = size;
  // Destructor only releases admitted bytes.
  try {
    tx->admit();
  } catch (...) {
    tx->maximum = 0;
    throw;
  }
  return tx;
}
void select(reader &out, const std::vector<row> &rows, const char *after,
            size_t limit, bool descending) {
  bool ready = !after;
  auto add = [&](const row &r) {
    if (!ready) {
      if (r.id == after)
        ready = true;
      return;
    }
    if (!limit || out.selected.size() < limit + 1)
      out.selected.push_back(r.wire);
  };
  if (descending)
    for (auto it = rows.rbegin(); it != rows.rend(); ++it)
      add(*it);
  else
    for (const auto &r : rows)
      add(r);
  if (!ready)
    fail("Stored query cursor was not found", AILO_NOT_FOUND);
  out.array = true;
}
void select_chats(store &s, reader &out, const ailo_record_query &q) {
  if (q.protocol != AILO_RECORD_CHAT)
    fail("Stored collection queries require Chat", AILO_INVALID_ARGUMENT);
  const auto now = detail::to_native(q.now);
  std::vector<std::pair<std::string, std::string_view>> filters;
  filters.reserve(q.metadata_count);
  for (size_t i = 0; i < q.metadata_count; ++i) {
    const auto &f = q.metadata[i];
    filters.emplace_back(std::string(f.key, f.key_size),
                         std::string_view(f.value, f.value_size));
  }
  const auto matches = [&](const record &r) {
    if ((r.expires && r.expires <= now) || (q.model && r.model != q.model))
      return false;
    for (const auto &filter : filters) {
      const auto field = r.metadata.find(filter.first);
      if (field == r.metadata.end() || field->second != filter.second)
        return false;
    }
    return true;
  };
  const auto &order = s.chat_order;
  const std::string ns = q.namespace_id;
  auto first = order.lower_bound({ns, 0, ""});
  // Appending a NUL gives the first key past this exact C-string namespace.
  auto last = order.lower_bound({ns + '\0', 0, ""});
  if (q.after) {
    const auto cursor = s.find(q.namespace_id, q.protocol, q.after, now);
    if (!matches(*cursor))
      fail("Stored query cursor was not found", AILO_NOT_FOUND);
    if (q.descending)
      last = order.lower_bound(chat_key(*cursor));
    else
      first = order.upper_bound(chat_key(*cursor));
  }
  while (first != last && (!q.limit || out.selected.size() <= q.limit)) {
    const auto &r = (q.descending ? --last : first++)->second;
    if (matches(*r)) {
      out.selected.push_back(r->parts.at(AILO_RECORD_OUTPUT));
      out.pins.push_back(r);
    }
  }
  out.array = true;
}
} // namespace
} // namespace storage
using namespace storage;
ailo_status commit_local_repository(void *transaction_handle,
                                    const state *request, ailo_error *error) {
  return storage::boundary(error, [&] {
    auto tx = static_cast<transaction *>(transaction_handle);
    auto s = tx->owner;
    std::lock_guard<std::mutex> lock(s->mutex);
    check_publication_cancelled(request);
    complete(*tx, request);
    delete tx;
  });
}
ailo_status erase_local_repository(void *owner, const char *ns,
                                   ailo_record_protocol protocol,
                                   const char *id, const state *request,
                                   ailo_error *error) {
  return storage::boundary(error, [&] {
    auto s = static_cast<provider *>(owner)->get();
    std::lock_guard<std::mutex> lock(s->mutex);
    check_publication_cancelled(request);
    const auto record = s->find(ns, protocol, id, s->now());
    if (s->reservations.count(record->alias))
      fail("Stored record is busy", AILO_BUSY);
    s->publish({}, {record->alias}, record->expires, request);
  });
}

std::shared_ptr<void> default_repository(const ailo_openai_config &config,
                                         ailo_record_repository &api,
                                         std::function<uint64_t()> clock) {
  auto p = std::make_shared<provider>(config, std::move(clock));
  api.user_data = p.get();
  api.reserve = [](void *u, const ailo_record_metadata *m, void **result,
                   ailo_error *e) {
    return storage::boundary(e, [&] {
      auto s = static_cast<provider *>(u)->get();
      std::lock_guard<std::mutex> lock(s->mutex);
      auto tx = begin(s, m->max_bytes);
      tx->result = fresh(*m);
      auto key = alias(m->namespace_id, m->protocol, m->id);
      if (s->records.count(key))
        fail("Stored response ID already exists", AILO_INVALID_ARGUMENT);
      tx->hold(key);
      *result = tx.release();
    });
  };
  api.write = [](void *, void *t, ailo_record_section part, const void *p,
                 size_t n, ailo_error *e) {
    return storage::boundary(e, [&] {
      auto &tx = *static_cast<transaction *>(t);
      std::lock_guard<std::mutex> lock(tx.owner->mutex);
      if (n > tx.maximum - tx.bytes)
        fail("Stored record exceeds its byte limit", AILO_OUT_OF_RANGE);
      auto &b = tx.parts[part];
      if (!b)
        b = std::make_unique<builder>(*tx.owner, &tx.objects);
      b->write(p, n);
      tx.bytes += n;
    });
  };
  api.commit = [](void *, void *t, ailo_error *e) {
    return commit_local_repository(t, nullptr, e);
  };
  api.abort = [](void *, void *t) {
    if (t) {
      auto tx = static_cast<transaction *>(t);
      auto s = tx->owner;
      std::lock_guard<std::mutex> lock(s->mutex);
      delete tx;
    }
  };
  api.open = [](void *u, const char *ns, ailo_record_protocol protocol,
                const char *id, void **out, ailo_u64 *expiry, ailo_error *e) {
    return storage::boundary(e, [&] {
      auto s = static_cast<provider *>(u)->get();
      std::lock_guard<std::mutex> lock(s->mutex);
      auto r = std::make_unique<reader>();
      r->snapshot = s->find(ns, protocol, id, s->now());
      *expiry = detail::from_unsigned(r->snapshot->expires);
      *out = r.release();
    });
  };
  api.read = [](void *u, void *r, ailo_record_section part,
                ailo_output_sink sink, void *user, ailo_error *e) {
    return storage::boundary(e, [&] {
      auto s = static_cast<provider *>(u)->get();
      auto &input = *static_cast<reader *>(r);
      byte_sink output = [&](const void *p, size_t n) {
        int rc = sink(user, p, n);
        if (rc <= 0)
          fail("Stored output sink rejected bytes",
               rc ? AILO_SINK_FAILED : AILO_CANCELLED);
      };
      // Immutable chunks and pinned record versions allow slow readers without
      // holding the commit mutex or blocking independent conversations.
      if (input.array) {
        output("[", 1);
        bool comma = false;
        for (const auto &b : input.selected) {
          if (comma)
            output(",", 1);
          s->read(b, output);
          comma = true;
        }
        output("]", 1);
      } else {
        auto b = input.snapshot->parts.find(part);
        if (b == input.snapshot->parts.end())
          fail("Stored section was not found", AILO_NOT_FOUND);
        s->read(b->second, output);
      }
    });
  };
  api.close = [](void *, void *r) { delete static_cast<reader *>(r); };
  api.erase = [](void *u, const char *ns, ailo_record_protocol protocol,
                 const char *id, ailo_error *e) {
    return erase_local_repository(u, ns, protocol, id, nullptr, e);
  };
  api.amend = [](void *u, const ailo_conversation_change *c, void **out,
                 ailo_error *e) {
    return storage::boundary(e, [&] {
      auto s = static_cast<provider *>(u)->get();
      std::lock_guard<std::mutex> lock(s->mutex);
      auto tx = begin(s, c->max_bytes);
      const auto key = alias(c->namespace_id, AILO_RECORD_CONVERSATION, c->id);
      if (c->action == AILO_CONVERSATION_CREATE && s->archive_id_in_use(key))
        fail("Conversation already exists", AILO_BUSY);
      tx->hold(key);
      if (c->action == AILO_CONVERSATION_CREATE) {
        tx->result = std::make_shared<record>();
        tx->result->ns = c->namespace_id;
        tx->result->id = c->id;
        tx->result->protocol = AILO_RECORD_CONVERSATION;
      } else {
        tx->base =
            s->find(c->namespace_id, AILO_RECORD_CONVERSATION, c->id, s->now());
        if (tx->base->revision != detail::to_native(c->revision))
          fail("Conversation revision changed", AILO_BUSY);
        tx->result = std::make_shared<record>(*tx->base);
      }
      tx->conversation = true;
      tx->action = c->action;
      for (size_t n = 0; n < c->input_count; ++n) {
        const auto item =
            alias(c->namespace_id, item_protocol, c->input_ids[n]);
        if (s->archive_id_in_use(item))
          fail("Conversation item ID already exists", AILO_INVALID_ARGUMENT);
        tx->hold(item);
      }
      if (c->item_id) {
        auto item = s->find(c->namespace_id, item_protocol, c->item_id, 0);
        if (item->parent != c->id)
          fail("Conversation item was not found", AILO_NOT_FOUND);
        tx->removed = c->item_id;
      }
      if (c->response) {
        tx->response = fresh(*c->response);
        const auto response =
            alias(c->namespace_id, AILO_RECORD_RESPONSE, c->response->id);
        if (s->records.count(response))
          fail("Response ID already exists", AILO_INVALID_ARGUMENT);
        tx->hold(response);
      }
      *out = tx.release();
    });
  };
  api.query = [](void *u, const ailo_conversation_query *q, void **out,
                 ailo_error *e) {
    return storage::boundary(e, [&] {
      auto s = static_cast<provider *>(u)->get();
      std::lock_guard<std::mutex> lock(s->mutex);
      auto r = std::make_unique<reader>();
      r->snapshot =
          s->find(q->namespace_id, AILO_RECORD_CONVERSATION, q->id, s->now());
      const auto section =
          q->canonical ? AILO_RECORD_INPUT : AILO_RECORD_OUTPUT;
      if (q->item_id) {
        auto item = s->find(q->namespace_id, item_protocol, q->item_id, 0);
        const auto part = item->parts.find(section);
        if (item->parent != q->id || q->after || part == item->parts.end())
          fail("Conversation item was not found", AILO_NOT_FOUND);
        r->array = true;
        r->selected.push_back(part->second);
        r->pins.push_back(std::move(item));
        *out = r.release();
        return;
      }
      const auto &order = s->item_order;
      auto first = order.lower_bound({q->namespace_id, q->id, 0});
      auto last = order.upper_bound({q->namespace_id, q->id, UINT64_MAX});
      if (q->after) {
        const auto cursor =
            s->find(q->namespace_id, item_protocol, q->after, 0);
        if (cursor->parent != q->id || !cursor->parts.count(section))
          fail("Stored query cursor was not found", AILO_NOT_FOUND);
        if (q->descending)
          last = order.lower_bound(position(*cursor));
        else
          first = order.upper_bound(position(*cursor));
      }
      while (first != last && (!q->limit || r->selected.size() <= q->limit)) {
        const auto &item = (q->descending ? --last : first++)->second;
        const auto part = item->parts.find(section);
        if (part != item->parts.end()) {
          r->selected.push_back(part->second);
          r->pins.push_back(item);
        }
      }
      r->array = true;
      *out = r.release();
    });
  };
  api.scan = [](void *u, const ailo_record_query *q, void **out,
                ailo_u64 *expiry, ailo_error *e) {
    return storage::boundary(e, [&] {
      auto s = static_cast<provider *>(u)->get();
      std::lock_guard<std::mutex> lock(s->mutex);
      s->require_consistent();
      auto r = std::make_unique<reader>();
      *expiry = {};
      if (q->id) {
        r->snapshot = s->find(q->namespace_id, q->protocol, q->id,
                              detail::to_native(q->now));
        *expiry = detail::from_unsigned(r->snapshot->expires);
        auto page = r->snapshot->pages.find(q->section);
        const std::vector<row> empty;
        select(*r, page == r->snapshot->pages.end() ? empty : page->second,
               q->after, q->limit, q->descending);
      } else {
        select_chats(*s, *r, *q);
      }
      *out = r.release();
    });
  };
  api.edit = [](void *u, const ailo_record_edit *edit, void **out,
                void **snapshot, ailo_u64 *expiry, ailo_error *e) {
    return storage::boundary(e, [&] {
      auto s = static_cast<provider *>(u)->get();
      std::lock_guard<std::mutex> lock(s->mutex);
      auto tx = begin(s, edit->max_bytes);
      tx->base = s->find(edit->namespace_id, edit->protocol, edit->id,
                         detail::to_native(edit->now));
      tx->hold(alias(edit->namespace_id, edit->protocol, edit->id));
      tx->result = std::make_shared<record>(*tx->base);
      auto r = std::make_unique<reader>();
      r->snapshot = tx->base;
      *expiry = detail::from_unsigned(tx->base->expires);
      *snapshot = r.release();
      *out = tx.release();
    });
  };
  return p;
}

void repository_replay_key(const std::shared_ptr<void> &owner,
                           std::array<unsigned char, 32> &output) {
  auto s = static_cast<provider *>(owner.get())->get();
  std::lock_guard<std::mutex> lock(s->mutex);
  s->require_consistent();
  if (!s->replay_key_loaded) {
    // Pouch encrypts this private metadata with the configured store key. Its
    // namespace keeps it outside the API record index and retention sweep.
    constexpr char scope[] = "ailo-server";
    constexpr char name[] = "responses-replay-key";
    struct key_document {
      std::array<char, 46> bytes{}; // Two JSON quotes and 44 Base64 characters.
      ~key_document() { OPENSSL_cleanse(bytes.data(), bytes.size()); }
    } document;
    size_t size = 0;
    const bool present = s->get(
        name,
        [&](const void *bytes, size_t count) {
          if (count > document.bytes.size() - size)
            fail("Invalid Responses replay key in Pouch");
          std::memcpy(document.bytes.data() + size, bytes, count);
          size += count;
        },
        scope);
    if (present) {
      size_t decoded = 0;
      if (size != document.bytes.size() || document.bytes.front() != '"' ||
          document.bytes.back() != '"' ||
          lonejson_base64_decode(document.bytes.data() + 1, size - 2,
                                 LONEJSON_BASE64_STANDARD, s->replay_key.data(),
                                 s->replay_key.size(), &decoded,
                                 nullptr) != LONEJSON_STATUS_OK ||
          decoded != s->replay_key.size())
        fail("Invalid Responses replay key in Pouch");
    } else {
      size_t encoded = 0;
      if (RAND_bytes(s->replay_key.data(), s->replay_key.size()) != 1 ||
          lonejson_base64_encode(s->replay_key.data(), s->replay_key.size(),
                                 LONEJSON_BASE64_STANDARD,
                                 document.bytes.data() + 1,
                                 document.bytes.size() - 2, &encoded,
                                 nullptr) != LONEJSON_STATUS_OK ||
          encoded != document.bytes.size() - 2)
        fail("Cannot generate Responses replay key");
      document.bytes.front() = document.bytes.back() = '"';
      s->put(name, {document.bytes.data(), document.bytes.size()}, scope);
    }
    s->replay_key_loaded = true;
  }
  output = s->replay_key;
}

void collect_repository(const std::shared_ptr<void> &owner) {
  auto s = static_cast<provider *>(owner.get())->get();
  std::lock_guard<std::mutex> lock(s->mutex);
  s->collect();
}
} // namespace client
} // namespace ailo
