/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/roboflow.h"
#include "ailo_roboflow_internal.hpp"
#include "ailo_serving_internal.hpp"
#include "worker_stack.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <new>
#include <openssl/evp.h>
#include <set>
namespace rf = ailo::roboflow;
namespace {
struct alignas(std::max_align_t) allocation_header {
  size_t workspace_bytes;
};
thread_local bool measure_workspace = false;
thread_local size_t live_workspace = 0;
thread_local size_t peak_workspace = 0;
void *allocate(size_t bytes) {
  if (bytes > SIZE_MAX - sizeof(allocation_header))
    throw std::bad_alloc();
  auto *header = static_cast<allocation_header *>(
      std::malloc(sizeof(allocation_header) + bytes));
  if (!header)
    throw std::bad_alloc();
  new (header) allocation_header{measure_workspace ? bytes : 0};
  live_workspace += header->workspace_bytes;
  peak_workspace = std::max(peak_workspace, live_workspace);
  return header + 1;
}
void deallocate(void *ptr) noexcept {
  if (ptr) {
    auto *header = static_cast<allocation_header *>(ptr) - 1;
    live_workspace -= header->workspace_bytes;
    std::free(header);
  }
}
struct workspace_probe {
  workspace_probe() {
    live_workspace = peak_workspace = 0;
    measure_workspace = true;
  }
  ~workspace_probe() { measure_workspace = false; }
};
} // namespace
void *operator new(size_t bytes) { return allocate(bytes); }
void *operator new[](size_t bytes) { return allocate(bytes); }
void operator delete(void *ptr) noexcept { deallocate(ptr); }
void operator delete[](void *ptr) noexcept { deallocate(ptr); }
void operator delete(void *ptr, size_t) noexcept { deallocate(ptr); }
void operator delete[](void *ptr, size_t) noexcept { deallocate(ptr); }

namespace {
void require(bool b, const char *m) {
  if (!b)
    throw std::runtime_error(m);
}
void ok(ailo_status s, const ailo_error &e) {
  if (s != AILO_OK)
    throw std::runtime_error(std::string(ailo_status_name(s)) + ": " +
                             e.message);
}
std::string read(const char *p) {
  std::ifstream f(p, std::ios::binary);
  require(bool(f), "input file");
  return {std::istreambuf_iterator<char>(f), {}};
}
struct receiver {
  int status = 0, begins = 0, finishes = 0, aborts = 0;
  int fail_begin = 1, fail_write = 1, fail_finish = 1;
  size_t largest = 0;
  std::string body, allow, retry;
  std::function<void()> on_begin, on_write;
  ailo_http_transport transport() {
    return {this,
            [](void *p, const ailo_http_response *r) {
              auto &v = *static_cast<receiver *>(p);
              ++v.begins;
              v.status = r->status;
              v.allow = r->allow ? r->allow : "";
              v.retry = r->retry_after ? r->retry_after : "";
              require(r->content_type &&
                          std::string(r->content_type) == "application/json",
                      "content type");
              require(r->request_id && std::strlen(r->request_id) == 36,
                      "request ID");
              if (v.on_begin)
                v.on_begin();
              return v.fail_begin;
            },
            [](void *p, const void *data, size_t n) {
              auto &v = *static_cast<receiver *>(p);
              v.largest = std::max(v.largest, n);
              if (v.on_write)
                v.on_write();
              if (v.fail_write > 0)
                v.body.append(static_cast<const char *>(data), n);
              return v.fail_write;
            },
            [](void *p) {
              auto &v = *static_cast<receiver *>(p);
              ++v.finishes;
              return v.fail_finish;
            },
            [](void *p) { ++static_cast<receiver *>(p)->aborts; }};
  }
  rf::value json() const {
    return rf::parse(body.data(), body.size(), 128 * 1024 * 1024);
  }
};
struct handler {
  ailo_roboflow_handler *value = nullptr;
  ailo_error error{};
  ailo_roboflow_info info{};
  explicit handler(ailo_roboflow_config config = {},
                   const ailo_roboflow_yolo26_model *yolo = nullptr) {
    if (yolo)
      ok(ailo_roboflow_handler_create_with_yolo26(&config, yolo, 1, &value,
                                                  &error),
         error);
    else
      ok(ailo_roboflow_handler_create(&config, &value, &error), error);
  }
  ~handler() { value->destroy(value); }
  ailo_status invoke(receiver &r, const char *method, const char *target,
                     const std::string &body = "",
                     const char *type = "application/json",
                     const char *encoding = nullptr) {
    ailo_http_request request{method,   target,      type,
                              encoding, body.data(), body.size()};
    auto transport = r.transport();
    return value->handle(value, &request, &transport, &info, &error);
  }
};
std::string encoded(const std::string &s) {
  std::string out(4 * ((s.size() + 2) / 3) + 1, '\0');
  const int n = EVP_EncodeBlock(
      reinterpret_cast<unsigned char *>(&out[0]),
      reinterpret_cast<const unsigned char *>(s.data()), int(s.size()));
  require(n > 0, "base64 encoding");
  out.resize(size_t(n));
  return out;
}
std::string serialize(const std::function<void(rf::wire_json &)> &fn) {
  std::string s;
  rf::wire_json j([&](const void *p, size_t n) {
    s.append(static_cast<const char *>(p), n);
  });
  fn(j);
  j.finish();
  return s;
}
void parser_contract() {
  require(rf::base64("YQ==", [] {}) == "a", "base64 one byte");
  require(rf::base64("YWI=\r\n", [] {}) == "ab", "base64 two bytes");
  require(rf::base64("YWJj", [] {}) == "abc", "base64 three bytes");
  for (const auto bad : {"", "YQ=", "YR==", "YWJ=", "YQ==x", "AA=A", "===="}) {
    bool failed = false;
    try {
      (void)rf::base64(bad, [] {});
    } catch (const rf::rejection &) {
      failed = true;
    }
    require(failed, "invalid base64 accepted");
  }
  const auto q = rf::query("image=https%3A%2F%2Fa%2Fb%3Fc%3D1&name=a+b");
  require(q.at("image") == "https://a/b?c=1" && q.at("name") == "a b",
          "query decoding");
  const char *s =
      "{\"model_id\":\"dog/"
      "1\",\"image\":[{\"type\":\"base64\",\"value\":\"YQ==\"}],\"confidence\":"
      "0.25,\"max_detections\":0,\"class_filter\":[\"dog\"]}";
  const auto r = rf::request_json(rf::parse(s, std::strlen(s), 4096), 8);
  require(r.batch && r.images.size() == 1 && r.options.max_results == 0 &&
              r.options.score_threshold == .25f &&
              r.classes == std::vector<std::string>{"dog"},
          "JSON request fields");
  const std::string capped =
      R"({"model_id":"dog/1","image":{"type":"base64","value":"YQ=="},"max_detections":100,"max_candidates":3})";
  const auto limits =
      rf::request_json(rf::parse(capped.data(), capped.size(), 4096), 8);
  require(limits.max_candidates == 3 && limits.options.max_results == 100,
          "candidate and detection caps are independent");
  const std::string multipart =
      "--ailo\r\nContent-Disposition: form-data; name=notes; filename=\"file\""
      "\r\n\r\nIGNORED\r\n"
      "--ailo\r\ncontent-disposition: form-data; filename=\"x;image.png\"; "
      "NAME = file\r\nContent-Type: "
      "image/png\r\n\r\nPNG-BYTES\r\n--ailo-false\r\n--ailo--\r\n";
  const ailo_http_request upload{
      "POST",  "/dog/1",         "multipart/form-data; boundary=ailo",
      nullptr, multipart.data(), multipart.size()};
  const auto legacy = rf::request_legacy(
      upload, "dog/1",
      rf::query("confidence=0.2&tradeoff=0&maskmode=accurate"));
  require(legacy.images.size() == 1 &&
              legacy.images[0].bytes == "PNG-BYTES\r\n--ailo-false" &&
              std::fabs(legacy.options.score_threshold - .2f) < 1e-6,
          "legacy multipart/query");
  auto truncated = upload;
  truncated.body_size -= 4; // Leave the delimiter prefix, without its close.
  bool rejected = false;
  try {
    (void)rf::request_legacy(truncated, "dog/1", {});
  } catch (const ailo::client::failure &error) {
    rejected = error.status == AILO_INVALID_ARGUMENT;
  }
  require(rejected, "missing multipart close");
  const std::string form = "note=upload&%69mage=YWI%3D";
  const ailo_http_request form_request{
      "POST",  "/dog/1",    "application/x-www-form-urlencoded",
      nullptr, form.data(), form.size()};
  require(rf::request_legacy(form_request, "dog/1", {}).images[0].bytes ==
              "YWI=",
          "legacy form field");
  auto raw = form_request;
  raw.body = "YWI=";
  raw.body_size = 4;
  require(rf::request_legacy(raw, "dog/1", {}).images[0].bytes == "YWI=",
          "legacy raw base64 preserves padding");
  require(rf::request_legacy(form_request, "dog/1",
                             rf::query("confidence=50&overlap=30"))
                  .options.score_threshold == .5f,
          "legacy percentage confidence");
  require(rf::request_legacy(form_request, "dog/1",
                             rf::query("confidence=12.3456789"))
                  .options.score_threshold == .123456789f,
          "legacy percentage precision");
  for (const auto q : {"confidence=1", "confidence=0"})
    require(rf::request_legacy(form_request, "dog/1", rf::query(q))
                    .options.score_threshold == .01f,
            "legacy confidence floor");
  require(
      rf::request_legacy(form_request, "dog/1", rf::query("confidence=default"))
              .options.score_threshold == .4f,
      "Roboflow built-in default confidence");
  for (const auto bad :
       {"{\"model_id\":\"x\",\"image\":[]}",
        "{\"model_id\":\"x\",\"image\":{},\"confidence\":2}"}) {
    bool rejected = false;
    try {
      (void)rf::request_json(rf::parse(bad, std::strlen(bad), 4096), 8);
    } catch (const rf::rejection &e) {
      rejected = e.http == 422;
    }
    require(rejected, "request schema validation");
  }
}
std::vector<unsigned char> unpack_rle(const rf::value &rle) {
  const auto &shape = rle.at("size").elements;
  const auto h = shape[0].integer(), w = shape[1].integer();
  const auto counts = rle.at("counts").str();
  std::vector<int64_t> runs;
  for (size_t i = 0; i < counts.size();) {
    int64_t n = 0;
    unsigned shift = 0, c;
    do {
      require(i < counts.size() && shift < 60, "RLE framing");
      c = unsigned(static_cast<unsigned char>(counts[i++])) - 48;
      require(c < 64, "RLE alphabet");
      n |= int64_t(c & 31) << shift;
      shift += 5;
    } while (c & 32);
    if (c & 16)
      n |= -(int64_t(1) << shift);
    if (runs.size() > 2)
      n += runs[runs.size() - 2];
    require(n >= 0, "negative RLE run");
    runs.push_back(n);
  }
  std::vector<unsigned char> pixels(size_t(w * h));
  size_t cursor = 0;
  for (size_t i = 0; i < runs.size(); ++i) {
    require(uint64_t(runs[i]) <= pixels.size() - cursor, "RLE extent");
    for (int64_t n = 0; n < runs[i]; ++n, ++cursor)
      pixels[(cursor % h) * w + cursor / h] = i % 2 ? 255 : 0;
  }
  require(cursor == pixels.size(), "RLE total");
  return pixels;
}
void masks_contract() {
  size_t checkpoints = 0;
  const auto checkpoint = [&] { ++checkpoints; };
  std::vector<unsigned char> mask(12 * 10);
  for (size_t y = 2; y <= 7; ++y)
    for (size_t x = 3; x <= 9; ++x)
      mask[y * 12 + x] = 255;
  ailo_vision_detection d{};
  d.mask = mask.data();
  d.mask_width = d.mask_stride = 12;
  d.mask_height = 10;
  const auto polygon = serialize([&](auto &j) {
    j.object();
    rf::mask_polygon(j, d, 4096, checkpoint);
    j.end_object();
  });
  const auto p = rf::parse(polygon.data(), polygon.size(), 4096);
  const auto &points = p.at("points").elements;
  require(points.size() == 4, "rectangle polygon must have four corners");
  std::set<std::pair<unsigned, unsigned>> corners;
  for (const auto &x : points)
    corners.emplace(unsigned(x.at("x").integer()),
                    unsigned(x.at("y").integer()));
  require(corners ==
              std::set<std::pair<unsigned, unsigned>>{
                  {3, 2}, {9, 2}, {9, 7}, {3, 7}},
          "polygon pixel-centre geometry");
  for (int mode = 0; mode < 4; ++mode) {
    if (mode == 1)
      std::fill(mask.begin(), mask.end(), 0);
    if (mode == 2)
      std::fill(mask.begin(), mask.end(), 255);
    if (mode == 3)
      for (size_t i = 0; i < mask.size(); ++i)
        mask[i] = (i % 5 == 0 || i % 7 == 0) ? 255 : 0;
    const auto s = serialize([&](auto &j) {
      j.object();
      rf::mask_rle(j, d, checkpoint);
      j.end_object();
    });
    require(unpack_rle(rf::parse(s.data(), s.size(), 4096).at("rle")) == mask,
            "RLE pixel identity");
  }
  mask.assign(30 * 30, 0);
  for (size_t x = 5; x <= 18; ++x)
    for (size_t y = 5 + x % 2; y <= 11; ++y)
      mask[y * 30 + x] = 255;
  d.mask = mask.data();
  d.mask_width = d.mask_height = d.mask_stride = 30;
  const auto render = [&](size_t limit) {
    return serialize([&](auto &j) {
      j.object();
      rf::mask_polygon(j, d, limit, checkpoint);
      j.end_object();
    });
  };
  constexpr auto point_bytes = 2 * sizeof(int);
  const size_t tight_limit = mask.size() + 16 * point_bytes;
  const auto tight = render(tight_limit);
  require(tight == render(4096) && rf::parse(tight.data(), tight.size(), 4096)
                                           .at("points")
                                           .elements.size() == 16,
          "Polygon growth uses all available point capacity");
  rf::wire_json count([](const void *, size_t) {}, tight_limit);
  count.object();
  {
    workspace_probe probe;
    rf::mask_polygon(count, d, tight_limit, checkpoint);
  }
  count.end_object();
  count.finish();
  require(live_workspace == 0 && peak_workspace >= mask.size() &&
              peak_workspace <= tight_limit,
          "Peak polygon workspace fits its configured limit");
  try {
    render(mask.size() + 8 * point_bytes);
    throw std::runtime_error("Polygon exceeded its point workspace");
  } catch (const ailo::client::failure &error) {
    require(error.status == AILO_OUT_OF_RANGE, "Polygon growth limit");
  }
  require(checkpoints > 0, "mask cancellation checkpoints");
}
void masks_fixture(const char *path) {
  const auto bytes = read(path);
  const auto fixture = rf::parse(bytes.data(), bytes.size(), 4 * 1024 * 1024);
  require(fixture.at("opencv").str() == "4.11.0" &&
              fixture.at("numpy").str() == "1.26.4",
          "contour oracle versions");
  size_t index = 0;
  for (const auto &c : fixture.at("cases").elements) {
    const auto w = c.at("width").integer(), h = c.at("height").integer();
    const auto packed = c.at("pixels").str();
    require(packed.size() == w * h, "mask fixture extent");
    std::vector<unsigned char> pixels;
    for (char bit : packed)
      pixels.push_back(bit == '1' ? 255 : 0);
    ailo_vision_detection d{};
    d.mask = pixels.data();
    d.mask_width = d.mask_stride = w;
    d.mask_height = h;
    const auto json = serialize([&](auto &j) {
      j.object();
      rf::mask_polygon(j, d, 65536, [] {});
      j.end_object();
    });
    const auto actual =
        rf::parse(json.data(), json.size(), 65536).at("points").elements;
    const auto expected = c.at("points").elements;
    bool equivalent = expected.empty() && actual.empty();
    if (actual.size() == expected.size())
      for (size_t start = 0; start < actual.size(); ++start)
        for (int direction : {-1, 1}) {
          bool same = true;
          for (size_t i = 0; i < actual.size(); ++i) {
            const size_t n = direction > 0
                                 ? (start + i) % actual.size()
                                 : (start + actual.size() - i) % actual.size();
            same &= actual[n].at("x").integer() ==
                        expected[i].elements[0].integer() &&
                    actual[n].at("y").integer() ==
                        expected[i].elements[1].integer();
          }
          equivalent |= same;
        }
    if (!equivalent)
      throw std::runtime_error("OpenCV contour mismatch at fixture " +
                               std::to_string(index) + ": " + json);
    ++index;
  }
  std::printf("Roboflow contours match OpenCV on %zu fixtures\n", index);
}
void references(const rf::value &node, const rf::value &root) {
  if (node.kind == rf::value::object) {
    for (const auto &entry : node.fields) {
      if (entry.first == "$ref") {
        const auto ref = entry.second.str();
        require(ref.compare(0, 2, "#/") == 0, "external OpenAPI reference");
        const rf::value *target = &root;
        size_t pos = 2;
        while (pos < ref.size()) {
          const auto slash = ref.find('/', pos);
          target = &target->at(ref.substr(pos, slash - pos));
          if (slash == std::string::npos)
            break;
          pos = slash + 1;
        }
        require(target != &root, "empty OpenAPI reference");
      }
      references(entry.second, root);
    }
  } else if (node.kind == rf::value::array)
    for (const auto &item : node.elements)
      references(item, root);
}
void openapi_contract(const char *path) {
  ailo_roboflow_config options{};
  options.resolver = [](void *, ailo_media_reference, const char *, size_t,
                        long, ailo_media_sink, void *,
                        ailo_error *) { return AILO_UNSUPPORTED; };
  handler h(options);
  receiver response;
  ok(h.invoke(response, "GET", "/openapi.json"), h.error);
  require(response.body == read(path),
          "served OpenAPI differs from checked-in specification");
  const auto spec = response.json();
  references(spec, spec);
  size_t operations = 0;
  for (const auto &entry : spec.at("paths").fields) {
    for (const auto method : {"get", "post"}) {
      const auto p = rf::field(entry.second, method);
      if (!p)
        continue;
      ++operations;
      require(!p->at("operationId").str().empty(),
              "OpenAPI operation identity");
    }
    if (entry.first == "/{project}/{version}")
      continue;
    receiver wrong;
    require(
        h.invoke(wrong, "DELETE", entry.first.c_str()) == AILO_UNSUPPORTED &&
            wrong.status == 405 && !wrong.allow.empty() && wrong.finishes == 1,
        "OpenAPI route is not dispatched");
  }
  require(operations == 10, "OpenAPI operation inventory");
  handler uploads;
  receiver response_upload;
  ok(uploads.invoke(response_upload, "GET", "/openapi.json"), uploads.error);
  const auto upload = response_upload.json();
  references(upload, upload);
  const auto &legacy = upload.at("paths").at("/{project}/{version}");
  require(!rf::field(legacy, "get") && rf::field(legacy, "post"),
          "URL-only GET is absent from the upload profile");
  for (const auto &parameter : legacy.at("parameters").elements)
    require(parameter.at("name").str() != "image", "URL query is unsupported");
  const auto &types = upload.at("components")
                          .at("schemas")
                          .at("Image")
                          .at("properties")
                          .at("type")
                          .at("enum")
                          .elements;
  require(types.size() == 1 && types.front().str() == "base64",
          "Only base64 image objects are supported");
}
void contract() {
  parser_contract();
  masks_contract();
  // Explicit lengths must not turn a malformed fixture into a parser overread.
  for (const auto s : {"YQ==", "YWI=", "YWJj"})
    require(!rf::base64(s, [] {}).empty(), "base64");
  handler h;
  receiver first, second;
  ok(h.invoke(first, "GET", "/info"), h.error);
  ok(h.invoke(second, "GET", "/info?api_key=private"), h.error);
  require(first.json().at("uuid").str() == second.json().at("uuid").str(),
          "stable server identity");
  require(first.finishes == 1 && !first.aborts && h.info.completed,
          "successful framing");
  receiver registry;
  ok(h.invoke(registry, "GET", "/model/registry"), h.error);
  require(registry.json().at("models").elements.empty(), "empty registry");
  receiver spec;
  ok(h.invoke(spec, "GET", "/openapi.json"), h.error);
  require(spec.json().at("openapi").str() == "3.1.0" && spec.largest <= 4096,
          "OpenAPI streamed chunks");
  for (const auto method : {"POST", "DELETE"}) {
    receiver r;
    require(h.invoke(r, method, "/info") == AILO_UNSUPPORTED &&
                r.status == 405 && r.allow == "GET" && r.finishes == 1 &&
                !r.aborts,
            "method rejection framing");
  }
  receiver unknown;
  require(h.invoke(unknown, "GET", "/missing") == AILO_NOT_FOUND &&
              unknown.status == 404,
          "unknown route");
  receiver model;
  require(h.invoke(model, "POST", "/model/add",
                   "{\"model_id\":\"not-configured/1\"}") ==
                  AILO_UNKNOWN_MODEL &&
              model.status == 404,
          "unknown model");
  ailo_error vision_error{};
  ailo_vision_rfdetr_config cold_config{};
  cold_config.source.local_path = "/dev/null";
  cold_config.lazy = 1;
  ailo_vision_rfdetr *cold_model = nullptr;
  ok(ailo_vision_rfdetr_create(&cold_config, &cold_model, &vision_error),
     vision_error);
  std::unique_ptr<ailo_vision_rfdetr, decltype(&ailo_vision_rfdetr_destroy)>
      cold_owner(cold_model, ailo_vision_rfdetr_destroy);
  const ailo_roboflow_model cold_binding{"cold/1", cold_model};
  ailo_roboflow_config cold_handler{};
  cold_handler.models = &cold_binding;
  cold_handler.model_count = 1;
  handler cold(cold_handler);
  receiver malformed_image;
  require(
      cold.invoke(
          malformed_image, "POST", "/infer/object_detection",
          R"({"model_id":"cold/1","image":{"type":"base64","value":"!"}})") ==
              AILO_INVALID_ARGUMENT &&
          malformed_image.status == 400 &&
          malformed_image.body.find("Invalid base64 image") !=
              std::string::npos,
      "invalid image is rejected before loading unavailable weights");
  receiver case_type;
  require(h.invoke(case_type, "POST", "/model/add",
                   "{\"model_id\":\"unknown/1\"}",
                   "Application/JSON; charset=utf-8",
                   "IDENTITY") == AILO_UNKNOWN_MODEL &&
              case_type.status == 404,
          "case-insensitive media type/encoding");
  for (const auto s : {"{", "[]", "{}", "{\"model_id\":1}",
                       "{\"model_id\":\"x\",\"model_id\":\"y\"}"}) {
    receiver r;
    require(h.invoke(r, "POST", "/model/add", s) != AILO_OK &&
                r.status == 422 && r.finishes == 1 && !r.aborts,
            "schema error");
    require(!r.json().at("detail").elements.empty(), "validation body");
  }
  for (int kind = 0; kind < 3; ++kind)
    for (const int failure : {0, -1}) {
      receiver r;
      if (!kind)
        r.fail_begin = failure;
      else if (kind == 1)
        r.fail_write = failure;
      else
        r.fail_finish = failure;
      require(h.invoke(r, "GET", "/info") ==
                  (failure ? AILO_SINK_FAILED : AILO_CANCELLED),
              "transport status");
      require(r.begins == 1 && r.aborts == 1 && !h.info.completed,
              "failed transport abort exactly once");
    }
  receiver cancelled;
  cancelled.on_begin = [&] { h.value->cancel(h.value); };
  require(h.invoke(cancelled, "GET", "/info") == AILO_CANCELLED &&
              cancelled.aborts == 1,
          "cancelled response");
  receiver reused;
  ok(h.invoke(reused, "GET", "/info"), h.error);
  receiver outer;
  outer.on_begin = [&] {
    receiver inner;
    auto t = inner.transport();
    ailo_roboflow_info info{};
    ailo_error error{};
    const ailo_http_request request{"GET",   "/info", nullptr,
                                    nullptr, nullptr, 0};
    const std::atomic<bool> disconnected{true};
    require(rf::handle_request(h.value, &request, &t, &info, &error,
                               &disconnected) == AILO_CANCELLED &&
                !inner.begins,
            "disconnect before handler admission");
    require(ailo_roboflow_handler_handle(h.value, &request, &t, &info,
                                         &error) == AILO_BUSY &&
                inner.finishes == 1 && info.http_status == 503 &&
                inner.retry == "1",
            "reentry busy");
  };
  ok(h.invoke(outer, "GET", "/info"), h.error);
  ailo_roboflow_config small{};
  small.max_body_bytes = 4;
  handler bounded(small);
  receiver too_big;
  require(bounded.invoke(too_big, "POST", "/model/add", "12345") ==
                  AILO_OUT_OF_RANGE &&
              too_big.status == 413,
          "body bound");
  receiver encoding;
  require(h.invoke(encoding, "POST", "/model/add", "{}", "application/json",
                   "gzip") == AILO_UNSUPPORTED &&
              encoding.status == 415,
          "encoding bound");
  receiver unsupported;
  require(h.invoke(unsupported, "POST", "/infer/instance_segmentation",
                   "{\"model_id\":\"x\",\"mask_decode_mode\":\"fast\","
                   "\"image\":{\"type\":\"base64\",\"value\":\"YQ==\"}}") ==
                  AILO_UNSUPPORTED &&
              unsupported.status == 501 &&
              unsupported.body.find("accurate") != std::string::npos,
          "unsupported public options must be actionable");
  ailo_roboflow_config limited{};
  limited.max_response_bytes = 1;
  handler limited_output(limited);
  receiver overflow;
  require(
      limited_output.invoke(overflow, "GET", "/info") == AILO_OUT_OF_RANGE &&
          overflow.begins == 1 && overflow.aborts == 1 && !overflow.finishes,
      "response budget failure aborts exactly once");
}
void inference(const char *path, const char *root, bool masks,
               const char *other_image, bool vulkan) {
  ailo_error error{};
  ailo_vision_rfdetr_config config{};
  config.source.local_path = path;
  config.backend = vulkan ? AILO_BACKEND_VULKAN : AILO_BACKEND_CPU;
  config.lazy = 1;
  config.threads = 2;
  ailo_vision_rfdetr *raw = nullptr;
  ok(ailo_vision_rfdetr_create(&config, &raw, &error), error);
  std::unique_ptr<ailo_vision_rfdetr, decltype(&ailo_vision_rfdetr_destroy)>
      context(raw, ailo_vision_rfdetr_destroy);
  const ailo_roboflow_model binding{"dog/1", raw};
  ailo_roboflow_config options{};
  options.models = &binding;
  options.model_count = 1;
  struct resolver_state {
    std::string bytes;
    ailo_roboflow_handler *handler = nullptr;
    bool cancel = false, excess = false;
    size_t calls = 0;
  } resolver{read(other_image)};
  options.resolver_user_data = &resolver;
  options.resolver = [](void *p, ailo_media_reference kind, const char *url,
                        size_t maximum, long timeout, ailo_media_sink sink,
                        void *user, ailo_error *) -> ailo_status {
    auto &s = *static_cast<resolver_state *>(p);
    if (kind != AILO_MEDIA_URL || !url || timeout <= 0)
      return AILO_INVALID_ARGUMENT;
    ++s.calls;
    if (s.excess)
      return sink(user, s.bytes.data(), maximum + 1) <= 0 ? AILO_OUT_OF_RANGE
                                                          : AILO_INTERNAL_ERROR;
    for (size_t at = 0; at < s.bytes.size();) {
      const auto n = std::min(size_t(97), s.bytes.size() - at);
      if (sink(user, s.bytes.data() + at, n) <= 0)
        return AILO_CANCELLED;
      at += n;
      if (s.cancel) {
        ailo_roboflow_handler_cancel(s.handler);
        return AILO_OK;
      }
    }
    return AILO_OK;
  };
  handler h(options);
  resolver.handler = h.value;
  receiver before;
  ok(h.invoke(before, "GET", "/model/registry"), h.error);
  require(before.json().at("models").elements.empty(), "lazy registry");
  receiver add;
  ok(h.invoke(add, "POST", "/model/add", "{\"model_id\":\"dog/1\"}"), h.error);
  require(add.json().at("models").elements.size() == 1, "load registry");
  const auto bytes = read((std::string(root) + "/source.png").c_str());
  {
    auto limited = config;
    limited.max_image_pixels = 1;
    ailo_vision_rfdetr *small = nullptr;
    ok(ailo_vision_rfdetr_create(&limited, &small, &error), error);
    std::unique_ptr<ailo_vision_rfdetr, decltype(&ailo_vision_rfdetr_destroy)>
        small_context(small, ailo_vision_rfdetr_destroy);
    const ailo_roboflow_model limited_model{"dog/1", small};
    auto limit_options = options;
    limit_options.models = &limited_model;
    handler limited_handler(limit_options);
    receiver oversized;
    require(limited_handler.invoke(oversized, "POST", "/dog/1", bytes,
                                   "image/png") == AILO_OUT_OF_RANGE &&
                oversized.status == 413 && oversized.finishes == 1 &&
                oversized.body.find("pixel limit") != std::string::npos,
            "pixel ceiling reports an actionable request limit");
  }
  const auto body = serialize([&](auto &j) {
    j.object();
    j.key("model_id");
    j.string("dog/1");
    j.key("image");
    j.object();
    j.key("type");
    j.string("base64");
    j.key("value");
    j.string(encoded(bytes));
    j.end_object();
    j.key("confidence");
    j.real(.5);
    j.key("max_detections");
    j.number(10);
    if (masks) {
      j.key("response_mask_format");
      j.string("rle");
    }
    j.end_object();
  });
  receiver detected;
  ok(h.invoke(detected, "POST",
              masks ? "/infer/instance_segmentation"
                    : "/infer/object_detection",
              body),
     h.error);
  const auto response = detected.json();
  const auto &predictions = response.at("predictions").elements;
  require(!predictions.empty() && predictions.size() <= 10,
          "native HTTP predictions");
  const auto width = response.at("image").at("width").integer(),
             height = response.at("image").at("height").integer();
  require(width == 720 && height == 1280 &&
              response.at("time").kind == rf::value::number,
          "HTTP image metadata");
  std::ifstream reference(std::string(root) + "/reference.txt");
  size_t rw, rh, queries, classes, mw, mh, count;
  require(
      bool(reference >> rw >> rh >> queries >> classes >> mw >> mh >> count) &&
          rw == width && rh == height && count == predictions.size(),
      "HTTP reference header/count");
  const auto reference_masks =
      masks ? read((std::string(root) + "/selected.masks").c_str()) : "";
  for (size_t i = 0; i < count; ++i) {
    unsigned category;
    double confidence, x1, y1, x2, y2;
    std::string name;
    require(bool(reference >> category >> confidence >> x1 >> y1 >> x2 >> y2 >>
                 std::quoted(name)),
            "reference row");
    const rf::value *matched = nullptr;
    double best = 0;
    for (const auto &p : predictions) {
      if (p.at("class_id").integer() != category)
        continue;
      const double w = rf::real(p.at("width")), h = rf::real(p.at("height"));
      const double px = rf::real(p.at("x")) - w / 2,
                   py = rf::real(p.at("y")) - h / 2;
      const double intersect =
          std::max(0., std::min(x2, px + w) - std::max(x1, px)) *
          std::max(0., std::min(y2, py + h) - std::max(y1, py));
      const double overlap =
          intersect / ((x2 - x1) * (y2 - y1) + w * h - intersect);
      if (overlap > best) {
        best = overlap;
        matched = &p;
      }
    }
    require(matched && best >= .98 && matched->at("class").str() == name &&
                std::fabs(rf::real(matched->at("confidence")) - confidence) <=
                    .005,
            "HTTP reference labels/scores/boxes");
    if (masks) {
      const auto pixels = unpack_rle(matched->at("rle"));
      require(reference_masks.size() == count * pixels.size(),
              "reference masks extent");
      size_t intersection = 0, total = 0;
      for (size_t k = 0; k < pixels.size(); ++k) {
        const bool a = pixels[k] != 0,
                   b = reference_masks[i * pixels.size() + k] != 0;
        intersection += a && b;
        total += a || b;
      }
      require(total && double(intersection) / total >= .97,
              "HTTP RLE reference mask IoU");
    }
  }
  double previous = 1;
  std::set<std::string> ids;
  for (const auto &p : predictions) {
    const auto score = rf::real(p.at("confidence"));
    require(score > .5 && score <= previous, "prediction ordering");
    previous = score;
    require(ids.insert(p.at("detection_id").str()).second,
            "unique detection IDs");
    require(rf::real(p.at("width")) >= 0 && rf::real(p.at("height")) >= 0,
            "box extents");
    if (masks)
      require(unpack_rle(p.at("rle")).size() == width * height,
              "HTTP mask extent");
  }
  receiver legacy;
  ok(h.invoke(legacy, "POST", "/dog/1?confidence=50&max_detections=10", bytes,
              "image/png"),
     h.error);
  require(legacy.json().at("predictions").elements.size() == predictions.size(),
          "legacy prediction parity");
  auto capped_body = body;
  capped_body.insert(capped_body.size() - 1, R"(,"max_candidates":1)");
  receiver capped;
  ok(h.invoke(capped, "POST",
              masks ? "/infer/instance_segmentation"
                    : "/infer/object_detection",
              capped_body),
     h.error);
  require(capped.json().at("predictions").elements.size() == 1,
          "RF-DETR candidate cap applies before output");
  const auto batch_body = serialize([&](auto &j) {
    j.object();
    j.key("model_id");
    j.string("dog/1");
    j.key("image");
    j.array();
    for (int i = 0; i < 2; ++i) {
      j.object();
      j.key("type");
      j.string(i ? "url" : "base64");
      j.key("value");
      j.string(i ? "https://fixture.invalid/red.jpg" : encoded(bytes));
      j.end_object();
    }
    j.end_array();
    j.key("max_detections");
    j.number(3);
    j.end_object();
  });
  receiver batch;
  ok(h.invoke(batch, "POST",
              masks ? "/infer/instance_segmentation"
                    : "/infer/object_detection",
              batch_body),
     h.error);
  const auto ordered =
      ailo::client::storage::parse(batch.body, 128 * 1024 * 1024);
  require(
      ordered.kind == rf::value::array && ordered.elements.size() == 2 &&
          ordered.elements[0].at("image").at("width").integer() == width &&
          (ordered.elements[1].at("image").at("width").integer() != width ||
           ordered.elements[1].at("image").at("height").integer() != height),
      "batch preserves image order");
  require(resolver.calls == 1 && batch.largest <= 4096,
          "batch resolver/chunk bounds");
  receiver url;
  ok(h.invoke(url, "GET",
              "/dog/1?image=https%3A%2F%2Ffixture.invalid%2Fred.jpg"),
     h.error);
  resolver.excess = true;
  receiver excessive;
  require(h.invoke(excessive, "GET",
                   "/dog/1?image=https://fixture.invalid/red.jpg") ==
                  AILO_OUT_OF_RANGE &&
              excessive.status == 413 && excessive.finishes == 1,
          "resolver byte bound");
  resolver.excess = false;
  resolver.cancel = true;
  receiver cancelled;
  require(h.invoke(cancelled, "GET",
                   "/dog/1?image=https://fixture.invalid/red.jpg") ==
                  AILO_CANCELLED &&
              !cancelled.begins,
          "resolver cancellation before response");
  resolver.cancel = false;
  const auto filtered_body = serialize([&](auto &j) {
    j.object();
    j.key("model_id");
    j.string("dog/1");
    j.key("confidence");
    j.real(0);
    j.key("class_filter");
    j.array();
    j.string("not-a-model-class");
    j.end_array();
    j.key("image");
    j.object();
    j.key("type");
    j.string("base64");
    j.key("value");
    j.string(encoded(bytes));
    j.end_object();
    j.end_object();
  });
  receiver filtered;
  ok(h.invoke(filtered, "POST",
              masks ? "/infer/instance_segmentation"
                    : "/infer/object_detection",
              filtered_body),
     h.error);
  require(filtered.json().at("predictions").elements.empty(),
          "class filtering precedes mask allocation");
  receiver remove;
  ok(h.invoke(remove, "POST", "/model/remove", "{\"model_id\":\"dog/1\"}"),
     h.error);
  require(remove.json().at("models").elements.empty(), "unload registry");
  std::printf("Roboflow %s predictions=%zu bytes=%zu max_chunk=%zu\n",
              masks ? "segmentation" : "detection", predictions.size(),
              detected.body.size(), detected.largest);
}
void yolo_inference(const char *model_path, const char *image_path) {
  ailo_error error{};
  ailo_vision_yolo26_config yc{};
  yc.source.local_path = model_path;
  yc.lazy = 1;
  ailo_vision_yolo26 *yolo = nullptr;
  ok(ailo_vision_yolo26_create(&yc, &yolo, &error), error);
  std::unique_ptr<ailo_vision_yolo26, decltype(&ailo_vision_yolo26_destroy)>
      yolo_owner(yolo, ailo_vision_yolo26_destroy);
  ailo_vision_rfdetr_config rc{};
  rc.source.local_path =
      model_path; // Borrow a second, lazy model without loading it.
  rc.lazy = 1;
  ailo_vision_rfdetr *rfdetr = nullptr;
  ok(ailo_vision_rfdetr_create(&rc, &rfdetr, &error), error);
  std::unique_ptr<ailo_vision_rfdetr, decltype(&ailo_vision_rfdetr_destroy)>
      rfdetr_owner(rfdetr, ailo_vision_rfdetr_destroy);
  const ailo_roboflow_model rb{"rfdetr/1", rfdetr};
  const ailo_roboflow_yolo26_model yb{"nano/1", yolo},
      duplicate{"rfdetr/1", yolo};
  ailo_roboflow_config config{};
  config.models = &rb;
  config.model_count = 1;
  ailo_roboflow_handler *out = nullptr;
  require(ailo_roboflow_handler_create_with_yolo26(
              &config, &duplicate, 1, &out, &error) == AILO_INVALID_ARGUMENT &&
              !out,
          "Mixed registry rejects duplicate model IDs");
  handler h(config, &yb);
  receiver registry;
  ok(h.invoke(registry, "GET", "/model/registry"), h.error);
  require(registry.json().at("models").elements.empty(), "Lazy mixed registry");
  const std::string model = "{\"model_id\":\"nano/1\"}";
  receiver add;
  ok(h.invoke(add, "POST", "/model/add", model), h.error);
  const auto loaded = add.json().at("models").elements;
  require(loaded.size() == 1 && loaded[0].at("model_id").str() == "nano/1" &&
              loaded[0].at("task_type").str() == "object-detection",
          "YOLO26 registry reports detection task");
  const auto bytes = read(image_path), b64 = encoded(bytes);
  const std::string image = "{\"type\":\"base64\",\"value\":\"" + b64 + "\"}";
  const std::string prefix =
      "{\"id\":\"yolo-test\",\"model_id\":\"nano/1\",\"confidence\":0.35,";
  const auto input = prefix + "\"image\":" + image + "}";
  receiver detected;
  ok(h.invoke(detected, "POST", "/infer/object_detection", input), h.error);
  const auto body = detected.json();
  const auto items = body.at("predictions").elements;
  require(h.info.completed && detected.largest <= 4096 &&
              body.at("inference_id").str() == "yolo-test" &&
              body.at("image").at("width").integer() == 720 &&
              body.at("image").at("height").integer() == 1280 &&
              items.size() == 2,
          "YOLO26 Roboflow prediction framing");
  const auto &dog = items[0];
  require(dog.at("class").str() == "dog" &&
              dog.at("class_id").integer() == 16 &&
              std::fabs(rf::real(dog.at("confidence")) - .801831) <= .01 &&
              std::fabs(rf::real(dog.at("x")) - 354.42) <= 2 &&
              std::fabs(rf::real(dog.at("width")) - 583.65) <= 2 &&
              dog.at("detection_id").str().size() == 36 &&
              !rf::field(dog, "points"),
          "YOLO26 prediction wire shape and pixels");
  receiver task;
  require(h.invoke(task, "POST", "/infer/instance_segmentation", input) ==
                  AILO_UNSUPPORTED &&
              task.status == 400 && task.finishes == 1,
          "YOLO26 inference rejects segmentation task");
  receiver batch;
  ok(h.invoke(batch, "POST", "/infer/object_detection",
              prefix +
                  "\"max_candidates\":2,\"max_detections\":1,"
                  "\"class_filter\":[\"person\"],\"image\":[" +
                  image + "," + image + "]}"),
     h.error);
  const auto outputs = ailo::client::storage::parse(batch.body, 65536);
  require(outputs.elements.size() == 2 && batch.largest <= 4096,
          "YOLO26 batch");
  for (const auto &v : outputs.elements) {
    const auto filtered = v.at("predictions").elements;
    require(filtered.size() == 1 && filtered[0].at("class").str() == "person",
            "YOLO26 class filter is applied to every image");
  }
  receiver filtered_cap;
  ok(h.invoke(filtered_cap, "POST", "/infer/object_detection",
              prefix +
                  "\"max_candidates\":1,\"max_detections\":1,"
                  "\"class_filter\":[\"person\"],\"image\":" +
                  image + "}"),
     h.error);
  require(filtered_cap.json().at("predictions").elements.empty(),
          "YOLO26 does not backfill excluded candidates");
  receiver legacy;
  ok(h.invoke(legacy, "POST", "/nano/1?confidence=35&max_candidates=1", bytes,
              "image/png"),
     h.error);
  require(legacy.json().at("predictions").elements.size() == 1,
          "YOLO26 legacy candidate cap");
  receiver disconnect;
  disconnect.fail_write = 0;
  require(h.invoke(disconnect, "POST", "/infer/object_detection", input) ==
                  AILO_CANCELLED &&
              disconnect.aborts == 1 && !disconnect.finishes,
          "Disconnect aborts the YOLO26 stream");
  receiver clear;
  ok(h.invoke(clear, "POST", "/model/clear"), h.error);
  require(clear.json().at("models").elements.empty(),
          "Clear unloads mixed registry");
  ailo_vision_yolo26_info status{};
  ok(ailo_vision_yolo26_get_info(yolo, &status, &error), error);
  require(!status.loaded, "Clear releases YOLO26 runtime");
  receiver remove;
  ok(h.invoke(remove, "POST", "/model/remove", model), h.error);
  require(remove.json().at("models").elements.empty(),
          "YOLO26 remove is idempotent");
}
} // namespace
int main(int argc, char **argv) {
  try {
    ailo_test::on_small_worker([&] {
      if (argc == 1)
        contract();
      else if (argc == 3 && std::string(argv[1]) == "--masks")
        masks_fixture(argv[2]);
      else if (argc == 3 && std::string(argv[1]) == "--openapi")
        openapi_contract(argv[2]);
      else if (argc == 4 && std::string(argv[1]) == "--yolo26")
        yolo_inference(argv[2], argv[3]);
      else if (argc == 5 || argc == 6)
        inference(argv[1], argv[2], std::string(argv[3]) == "segmentation",
                  argv[4], argc == 6 && std::string(argv[5]) == "vulkan");
      else
        throw std::runtime_error("arguments");
    });
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
