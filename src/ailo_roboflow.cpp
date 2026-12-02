/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/version.h"
#include "ailo_image_decode_internal.hpp"
#include "ailo_roboflow_internal.hpp"
#include "ailo_roboflow_routes.hpp"
#include "ailo_serving_internal.hpp"
#include "ailo_vision_rfdetr_internal.hpp"
#include "ailo_vision_yolo26_internal.hpp"
#include <algorithm>
#include <cstring>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))
namespace rf = ailo::roboflow;
using ailo::client::failure;
using ailo::client::receiver_mutex;
namespace {
constexpr size_t mib = 1024 * 1024;
struct model_entry {
  std::string id;
  ailo_vision_rfdetr *rfdetr{};
  ailo_vision_yolo26 *yolo26{};
};
void check(ailo_status s, const ailo_error &error) {
  if (s != AILO_OK)
    throw failure(s, error.message);
}
int http_status(ailo_status s) {
  switch (s) {
  case AILO_INVALID_JSON:
    return 422;
  case AILO_INVALID_ARGUMENT:
    return 400;
  case AILO_UNKNOWN_MODEL:
  case AILO_NOT_FOUND:
    return 404;
  case AILO_UNSUPPORTED:
    return 501;
  case AILO_BUSY:
    return 503;
  case AILO_NO_MEMORY:
  case AILO_OUT_OF_RANGE:
    return 507;
  default:
    return 500;
  }
}
bool encoded(std::string_view s) {
  return (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 255 &&
          static_cast<unsigned char>(s[1]) == 216 &&
          static_cast<unsigned char>(s[2]) == 255) ||
         (s.size() >= 8 &&
          s.substr(0, 8) == std::string_view("\x89PNG\r\n\x1a\n", 8));
}
struct decoded_image {
  std::vector<unsigned char> pixels;
  size_t width = 0, height = 0;
  double preprocessing = 0;
};
} // namespace
struct roboflow_state {
  ailo_roboflow_handler shell{this, ailo_roboflow_handler_handle,
                              ailo_roboflow_handler_cancel,
                              ailo_roboflow_handler_destroy};
  ailo_roboflow_config config;
  std::vector<model_entry> models;
  std::string identity;
  receiver_mutex mutex;
  std::atomic<uint64_t> epoch{0};
  roboflow_state(const ailo_roboflow_config &c,
                 const ailo_roboflow_yolo26_model *yolo26, size_t count)
      : config(c), identity(rf::uuid()) {
    if ((!c.models && c.model_count) || c.model_count > 4096 ||
        (!yolo26 && count) || count > 4096 - c.model_count ||
        c.resolver_timeout_ms < 0)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Invalid Roboflow model registry or resolver timeout");
    if (!config.resolver_timeout_ms)
      config.resolver_timeout_ms = 30000;
    if (!config.max_body_bytes)
      config.max_body_bytes = 32 * mib;
    if (!config.max_target_bytes)
      config.max_target_bytes = 16 * 1024;
    if (!config.max_images)
      config.max_images = 8;
    if (!config.max_decoded_bytes)
      config.max_decoded_bytes = 128 * mib;
    if (!config.max_response_bytes)
      config.max_response_bytes = 128 * mib;
    if (config.max_target_bytes > 16 * 1024 || config.max_images > 4096)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Excessive Roboflow target or batch limit");
    const auto bind = [&](const char *model_id, ailo_vision_rfdetr *rfdetr,
                          ailo_vision_yolo26 *detector) {
      if ((!rfdetr && !detector) || !model_id || !*model_id ||
          strnlen(model_id, 4097) > 4096)
        throw failure(AILO_INVALID_ARGUMENT, "Invalid Roboflow model binding");
      std::string id(model_id);
      ailo::client::require_utf8(id.data(), id.size());
      for (const unsigned char ch : id)
        if (ch < 32 || ch == 127 || ch == '?' || ch == '#')
          throw failure(AILO_INVALID_ARGUMENT, "Invalid Roboflow model ID");
      for (const auto &other : models)
        if (other.id == id || (rfdetr && other.rfdetr == rfdetr) ||
            (detector && other.yolo26 == detector))
          throw failure(AILO_INVALID_ARGUMENT,
                        "Duplicate Roboflow model binding");
      models.push_back({std::move(id), rfdetr, detector});
    };
    for (size_t i = 0; i < c.model_count; ++i)
      bind(c.models[i].model_id, c.models[i].context, nullptr);
    for (size_t i = 0; i < count; ++i)
      bind(yolo26[i].model_id, nullptr, yolo26[i].context);
    config.models = nullptr; // No borrowed view of the constructor's array.
  }
  model_entry &find(const std::string &id) {
    for (auto &m : models)
      if (m.id == id)
        return m;
    throw rf::rejection(404, AILO_UNKNOWN_MODEL, "Model is not configured");
  }
};
namespace {
struct call {
  roboflow_state &owner;
  const ailo_http_transport &transport;
  ailo_roboflow_info &info;
  uint64_t epoch;
  const std::atomic<bool> *disconnected;
  size_t written = 0;
  bool aborted = false;
  ailo_status transport_failure = AILO_OK;
  std::string buffer;
  call(roboflow_state &o, const ailo_http_transport &t, ailo_roboflow_info &i,
       uint64_t e, const std::atomic<bool> *closed)
      : owner(o), transport(t), info(i), epoch(e), disconnected(closed) {
    buffer.reserve(4096);
  }
  ~call() {
    abort();
  } // Also covers an allocation failure while forming an error.
  bool cancelled() const {
    return (disconnected && disconnected->load()) ||
           owner.epoch.load() != epoch;
  }
  void checkpoint() const {
    if (cancelled())
      throw failure(AILO_CANCELLED, "Roboflow request cancelled");
  }
  void accepted(int n) {
    if (n > 0)
      return;
    transport_failure = n == 0 ? AILO_CANCELLED : AILO_SINK_FAILED;
    throw failure(transport_failure, "HTTP transport stopped");
  }
  void begin(int status, const char *allow = nullptr) {
    checkpoint();
    info.http_status = status;
    info.started = 1;
    ailo_http_response response{status,          "application/json",
                                allow,           "no-store",
                                info.request_id, status == 503 ? "1" : nullptr};
    accepted(transport.begin(transport.user_data, &response));
  }
  void flush() {
    checkpoint();
    if (buffer.empty())
      return;
    accepted(
        transport.write(transport.user_data, buffer.data(), buffer.size()));
    const auto before = info.bytes_written.lo;
    info.bytes_written.lo += static_cast<ailo_u32>(buffer.size());
    if (info.bytes_written.lo < before)
      ++info.bytes_written.hi;
    buffer.clear();
  }
  void write(const void *p, size_t n) {
    checkpoint();
    if (n > owner.config.max_response_bytes - written)
      throw failure(AILO_OUT_OF_RANGE, "HTTP response exceeds its byte limit");
    written += n;
    const char *data = static_cast<const char *>(p);
    while (n) {
      const size_t part = std::min(n, 4096 - buffer.size());
      buffer.append(data, part);
      data += part;
      n -= part;
      if (buffer.size() == 4096)
        flush();
    }
  }
  void finish() {
    flush();
    checkpoint();
    accepted(transport.finish(transport.user_data));
    info.completed = 1;
  }
  void abort() noexcept {
    if (info.started && !info.completed && !aborted) {
      aborted = true;
      info.aborted = 1;
      transport.abort(transport.user_data);
    }
  }
  rf::wire_json writer() {
    return rf::wire_json([&](const void *p, size_t n) { write(p, n); },
                         owner.config.max_response_bytes);
  }
};
struct model_state {
  bool loaded, masks;
};
model_state capabilities(model_entry &m) {
  ailo_error error{};
  if (m.yolo26) {
    ailo_vision_yolo26_info state{};
    check(ailo_vision_yolo26_get_info(m.yolo26, &state, &error), error);
    return {state.loaded != 0, false};
  }
  char *raw = nullptr;
  check(ailo_vision_rfdetr_capabilities(m.rfdetr, &raw, &error), error);
  std::unique_ptr<char, decltype(&ailo_string_free)> json(raw,
                                                          ailo_string_free);
  const auto v = rf::parse(raw, std::strlen(raw), 4 * mib);
  const auto masks = rf::field(v, "instance_segmentation");
  return {rf::boolean(*rf::field(v, "loaded")), masks && rf::boolean(*masks)};
}
void load(model_entry &m, const std::function<bool()> &cancelled) {
  ailo_error error{};
  check(m.yolo26 ? ailo::vision::yolo26_load(m.yolo26, &error, &cancelled)
                 : ailo::vision::roboflow_load(m.rfdetr, &error, cancelled),
        error);
}
void unload(model_entry &m) {
  ailo_error error{};
  check(m.yolo26 ? ailo_vision_yolo26_unload(m.yolo26, &error)
                 : ailo_vision_rfdetr_unload(m.rfdetr, &error),
        error);
}
void registry(call &c) {
  // Snapshot before headers: BUSY or metadata failure must still produce a
  // complete error response instead of a partly emitted model array.
  std::vector<std::pair<std::string, bool>> entries;
  for (auto &m : c.owner.models) {
    c.checkpoint();
    const auto v = capabilities(m);
    if (v.loaded)
      entries.emplace_back(m.id, v.masks);
  }
  c.begin(200);
  auto out = c.writer();
  out.object();
  out.key("models");
  out.array();
  for (const auto &m : entries) {
    out.object();
    out.key("model_id");
    out.string(m.first);
    out.key("task_type");
    out.string(m.second ? "instance-segmentation" : "object-detection");
    out.end_object();
  }
  out.end_array();
  out.end_object();
  out.finish();
}
decoded_image decode(call &c, rf::input_image &input, size_t &retained,
                     const ailo::vision::image_limits &limits) try {
  const auto started = rf::clock::now();
  std::string bytes;
  if (input.url) {
    if (!c.owner.config.resolver)
      throw rf::rejection(501, AILO_UNSUPPORTED,
                          "URL images require an application media resolver");
    if (input.bytes.size() > c.owner.config.max_target_bytes ||
        (input.bytes.compare(0, 7, "http://") &&
         input.bytes.compare(0, 8, "https://")))
      throw rf::rejection(400, AILO_INVALID_ARGUMENT,
                          "Image URL must use HTTP or HTTPS");
    struct resolution {
      call &active;
      std::string &bytes;
      size_t maximum;
      rf::clock::time_point started;
      std::exception_ptr problem;
    } state{c,
            bytes,
            std::min(c.owner.config.max_body_bytes, limits.encoded),
            rf::clock::now(),
            {}};
    ailo_error error{};
    const auto status = c.owner.config.resolver(
        c.owner.config.resolver_user_data, AILO_MEDIA_URL, input.bytes.c_str(),
        state.maximum, c.owner.config.resolver_timeout_ms,
        [](void *p, const void *data, size_t n) -> int {
          auto &s = *static_cast<resolution *>(p);
          try {
            if (s.problem)
              return -1;
            s.active.checkpoint();
            if (std::chrono::duration_cast<std::chrono::milliseconds>(
                    rf::clock::now() - s.started)
                    .count() > s.active.owner.config.resolver_timeout_ms)
              throw rf::rejection(400, AILO_IO_FAILED,
                                  "Image resolver timed out");
            if ((!data && n) || n > s.maximum - s.bytes.size())
              throw rf::rejection(413, AILO_OUT_OF_RANGE,
                                  "Resolved image exceeds its byte limit");
            if (n)
              s.bytes.append(static_cast<const char *>(data), n);
            return 1;
          } catch (...) {
            s.problem = std::current_exception();
            return -1;
          }
        },
        &state, &error);
    if (state.problem)
      std::rethrow_exception(state.problem);
    c.checkpoint();
    if (std::chrono::duration_cast<std::chrono::milliseconds>(rf::clock::now() -
                                                              state.started)
            .count() > c.owner.config.resolver_timeout_ms)
      throw rf::rejection(400, AILO_IO_FAILED, "Image resolver timed out");
    if (status != AILO_OK) {
      if (status == AILO_CANCELLED)
        throw failure(status, "Image resolution cancelled");
      throw rf::rejection(400, AILO_IO_FAILED, "Image resolution failed");
    }
  } else if (encoded(input.bytes))
    bytes = std::move(input.bytes);
  else
    bytes = rf::base64(input.bytes, [&] { c.checkpoint(); });
  c.checkpoint();
  if (bytes.size() > limits.encoded)
    throw rf::rejection(413, AILO_OUT_OF_RANGE,
                        "Image exceeds the model's encoded byte limit");
  if (!encoded(bytes))
    throw rf::rejection(400, AILO_INVALID_ARGUMENT,
                        "Image must be JPEG or PNG");
  decoded_image result;
  size_t scratch = 0;
  ailo::image::decode(
      bytes.data(), bytes.size(),
      std::min(c.owner.config.max_decoded_bytes / 3, limits.pixels),
      [&](size_t n) {
        c.checkpoint();
        const auto limit = c.owner.config.max_decoded_bytes;
        if (retained > limit || scratch > limit - retained ||
            n > limit - retained - scratch)
          throw rf::rejection(413, AILO_OUT_OF_RANGE,
                              "Decoded batch exceeds its byte limit");
        scratch += n;
        if (scratch > limits.decoded)
          throw rf::rejection(413, AILO_OUT_OF_RANGE,
                              "Image exceeds the model's decoded byte limit");
      },
      [&] { return c.cancelled(); },
      [&](const unsigned char *data, int w, int h) {
        const size_t size = size_t(w) * size_t(h) * 3;
        // The decoder's borrowed RGB buffer coexists with this retained copy.
        const size_t limit = c.owner.config.max_decoded_bytes;
        if (retained > limit || scratch > limit - retained ||
            size > limit - retained - scratch)
          throw rf::rejection(413, AILO_OUT_OF_RANGE,
                              "Decoded batch exceeds its byte limit");
        result.pixels.assign(data, data + size);
        result.width = size_t(w);
        result.height = size_t(h);
        retained += size;
      });
  result.preprocessing =
      std::chrono::duration<double>(rf::clock::now() - started).count();
  return result;
} catch (const ailo::image::pixel_limit &error) {
  throw rf::rejection(413, error.status, error.what());
}
void prediction(rf::wire_json &out, const ailo_vision_detection &d, call &c,
                bool masks, bool rle) {
  c.checkpoint();
  out.object();
  out.key("x");
  out.real((double(d.x1) + d.x2) / 2);
  out.key("y");
  out.real((double(d.y1) + d.y2) / 2);
  out.key("width");
  out.real(double(d.x2) - d.x1);
  out.key("height");
  out.real(double(d.y2) - d.y1);
  out.key("confidence");
  out.real(d.confidence);
  out.key("class");
  out.string(d.class_name);
  out.key("class_id");
  out.number(d.class_id);
  out.key("detection_id");
  out.string(rf::uuid());
  if (masks) {
    if (rle)
      rf::mask_rle(out, d, [&] { c.checkpoint(); });
    else
      rf::mask_polygon(out, d, c.owner.config.max_response_bytes,
                       [&] { c.checkpoint(); });
  }
  out.end_object();
}
void infer(call &c, rf::inference_request request, bool masks, bool legacy) {
  auto &model = c.owner.find(request.model);
  ailo_error error{};
  const std::function<bool()> cancelled = [&] { return c.cancelled(); };
  c.checkpoint();
  if (masks && model.yolo26)
    throw rf::rejection(400, AILO_UNSUPPORTED,
                        "YOLO26 model is configured for object detection");
  ailo::vision::image_limits limits{};
  check(model.yolo26 ? ailo::vision::limits(model.yolo26, limits, &error)
                     : ailo::vision::limits(model.rfdetr, limits, &error),
        error);
  std::vector<decoded_image> images;
  size_t retained = 0;
  for (auto &i : request.images)
    images.push_back(decode(c, i, retained, limits));
  c.checkpoint();
  load(model, cancelled);
  c.checkpoint();
  const bool has_masks = capabilities(model).masks;
  if (legacy)
    masks = has_masks;
  if (masks && !has_masks)
    throw rf::rejection(400, AILO_UNSUPPORTED,
                        "Model has no instance segmentation head");
  request.options.masks = masks;
  auto out = c.writer();
  bool began = false;
  for (size_t i = 0; i < images.size(); ++i) {
    c.checkpoint();
    auto &image = images[i];
    ailo_vision_image input{image.pixels.data(),    image.pixels.size(),
                            AILO_VISION_IMAGE_RGB8, image.width,
                            image.height,           image.width * 3};
    const auto start = rf::clock::now();
    std::unique_ptr<ailo_vision_yolo26_result,
                    decltype(&ailo_vision_yolo26_result_free)>
        yolo(nullptr, ailo_vision_yolo26_result_free);
    std::unique_ptr<ailo_vision_rfdetr_result,
                    decltype(&ailo_vision_rfdetr_result_free)>
        rfdetr(nullptr, ailo_vision_rfdetr_result_free);
    const ailo_vision_detection *detections;
    size_t count;
    if (model.yolo26) {
      // The candidate cap applies before class-name filtering. The native
      // YOLO API uses zero for its default top-k, so also suppress scores.
      const auto top = request.options.max_results ? request.max_candidates : 0;
      const ailo_vision_yolo26_options options{
          top ? request.options.score_threshold : 1.f, top, nullptr, 0};
      ailo_vision_yolo26_result *raw = nullptr;
      check(ailo::vision::yolo26_detect(model.yolo26, &input, &options, &raw,
                                        &error, &cancelled),
            error);
      yolo.reset(raw);
      detections = raw->detections;
      count = raw->count;
    } else {
      ailo_vision_rfdetr_result *raw = nullptr;
      check(ailo::vision::roboflow_detect(
                model.rfdetr, &input, &request.options, &raw, &error,
                {request.max_candidates, request.classes}, &cancelled),
            error);
      rfdetr.reset(raw);
      detections = raw->detections;
      count = raw->count;
    }
    c.checkpoint();
    const double seconds =
        image.preprocessing +
        std::chrono::duration<double>(rf::clock::now() - start).count();
    if (!began) {
      c.begin(200);
      began = true;
      if (request.batch)
        out.array();
    }
    out.object();
    out.key("inference_id");
    out.string(request.id.empty() ? rf::uuid() : request.id);
    out.key("time");
    out.real(seconds);
    out.key("image");
    out.object();
    out.key("width");
    out.number(image.width);
    out.key("height");
    out.number(image.height);
    out.end_object();
    out.key("predictions");
    out.array();
    size_t written = 0;
    for (size_t j = 0; j < count && written < request.options.max_results;
         ++j) {
      const auto &d = detections[j];
      if (model.yolo26 && !request.classes.empty() &&
          std::find(request.classes.begin(), request.classes.end(),
                    d.class_name) == request.classes.end())
        continue;
      prediction(out, d, c, masks, request.rle);
      ++written;
    }
    out.end_array();
    out.end_object();
    c.flush(); // Each completed image can reach the consumer before the next
               // inference.
    std::vector<unsigned char>().swap(image.pixels);
  }
  if (request.batch)
    out.end_array();
  out.finish();
}
ailo_status dispatch(call &c, const ailo_http_request &request) {
  const auto &config = c.owner.config;
  if (!request.method || !request.target ||
      (request.body_size && !request.body))
    throw rf::rejection(400, AILO_INVALID_ARGUMENT, "Invalid HTTP request");
  if (request.body_size > config.max_body_bytes)
    throw rf::rejection(413, AILO_OUT_OF_RANGE,
                        "Request body exceeds its byte limit");
  const auto size = strnlen(request.target, config.max_target_bytes + 1);
  if (size > config.max_target_bytes)
    throw rf::rejection(414, AILO_OUT_OF_RANGE,
                        "Request target exceeds its byte limit");
  if (strnlen(request.method, 17) > 16)
    throw rf::rejection(400, AILO_INVALID_ARGUMENT, "Invalid HTTP method");
  if (request.content_encoding) {
    if (strnlen(request.content_encoding, 65) > 64)
      throw rf::rejection(400, AILO_INVALID_ARGUMENT,
                          "Content encoding is too long");
    if (*request.content_encoding &&
        (rf::media_type(request.content_encoding) != "identity" ||
         std::strchr(request.content_encoding, ';')))
      throw rf::rejection(415, AILO_UNSUPPORTED,
                          "Content encoding is unsupported");
  }
  if (request.content_type && strnlen(request.content_type, 1025) > 1024)
    throw rf::rejection(400, AILO_INVALID_ARGUMENT, "Content type is too long");
  const std::string_view target(request.target, size);
  if (target.empty() || target.front() != '/' ||
      target.find('#') != std::string_view::npos)
    throw rf::rejection(400, AILO_INVALID_ARGUMENT,
                        "Expected an origin-form request target");
  const auto question = target.find('?');
  const auto path = target.substr(0, question);
  const auto parameters = question == std::string_view::npos
                              ? std::map<std::string, std::string>{}
                              : rf::query(target.substr(question + 1));
  const rf::route *route = nullptr;
  std::string allow, legacy_model;
  // Match fixed routes before the project/version template, including 405.
  for (const auto &r : rf::routes)
    if (path == r.path) {
      if (!allow.empty())
        allow += ", ";
      allow += r.method;
      if (!std::strcmp(request.method, r.method))
        route = &r;
    }
  if (allow.empty() && path.size() > 1) {
    const auto slash = path.find('/', 1);
    if (slash != std::string_view::npos && slash > 1 &&
        slash + 1 < path.size() &&
        path.find('/', slash + 1) == std::string_view::npos) {
      legacy_model = rf::decode_component(path.substr(1, slash - 1)) + "/" +
                     rf::decode_component(path.substr(slash + 1));
      for (const auto &r : rf::routes)
        if (std::strcmp(r.path, "/{project}/{version}") == 0) {
          if (!allow.empty())
            allow += ", ";
          allow += r.method;
          if (!std::strcmp(request.method, r.method))
            route = &r;
        }
    }
  }
  if (!route) {
    if (allow.empty())
      throw rf::rejection(404, AILO_NOT_FOUND, "Route not found");
    c.begin(405, allow.c_str());
    auto out = c.writer();
    out.object();
    out.key("message");
    out.string("Method not allowed");
    out.end_object();
    out.finish();
    return AILO_UNSUPPORTED;
  }
  const auto json_body = [&] {
    if (rf::media_type(request.content_type) != "application/json")
      throw rf::rejection(400, AILO_INVALID_ARGUMENT,
                          "application/json is required");
    return rf::parse(request.body, request.body_size, config.max_body_bytes);
  };
  using op = rf::operation;
  switch (route->id) {
  case op::info: {
    c.begin(200);
    auto out = c.writer();
    out.object();
    out.key("name");
    out.string("libailo");
    out.key("version");
    out.string(AILO_VERSION);
    out.key("uuid");
    out.string(c.owner.identity);
    out.end_object();
    out.finish();
    break;
  }
  case op::openapi:
    c.begin(200);
    if (config.resolver)
      c.write(rf::openapi, sizeof(rf::openapi) - 1);
    else
      c.write(rf::openapi_upload, sizeof(rf::openapi_upload) - 1);
    break;
  case op::registry:
    registry(c);
    break;
  case op::add:
  case op::remove: {
    auto &m = c.owner.find(rf::text(json_body(), "model_id"));
    c.checkpoint();
    const std::function<bool()> cancelled = [&] { return c.cancelled(); };
    if (route->id == op::add)
      load(m, cancelled);
    else
      unload(m);
    c.checkpoint();
    registry(c);
    break;
  }
  case op::clear:
    if (request.body_size)
      (void)json_body();
    for (auto &m : c.owner.models) {
      c.checkpoint();
      unload(m);
    }
    c.checkpoint();
    registry(c);
    break;
  case op::object_detection:
  case op::instance_segmentation:
    infer(c, rf::request_json(json_body(), config.max_images),
          route->id == op::instance_segmentation, false);
    break;
  case op::legacy_get:
  case op::legacy_post:
    infer(c, rf::request_legacy(request, legacy_model, parameters), false,
          true);
    break;
  }
  return AILO_OK;
}
ailo_status serve_error(call &c, const failure &error, int http,
                        ailo_error *out, bool public_rejection = false) {
  ailo_error_set(out, error.status, error.what());
  if (c.info.started) {
    // A failure after begin cannot replace the original response framing.
    c.abort();
    return c.transport_failure != AILO_OK ? c.transport_failure : error.status;
  }
  if (error.status == AILO_CANCELLED)
    return error.status;
  try {
    c.begin(http);
    auto json = c.writer();
    json.object();
    const char *message =
        http >= 500 && !(http == 501 && public_rejection)
            ? (http == 503 ? "The inference receiver is busy."
                           : "The server could not complete the request.")
            : error.what();
    if (http == 422) {
      json.key("detail");
      json.array();
      json.object();
      json.key("loc");
      json.array();
      json.string("body");
      json.end_array();
      json.key("msg");
      json.string(message);
      json.key("type");
      json.string("value_error");
      json.end_object();
      json.end_array();
    } else {
      json.key("message");
      json.string(message);
    }
    json.end_object();
    json.finish();
    c.finish();
    return error.status;
  } catch (const failure &e) {
    c.abort();
    return ailo_error_set(out, e.status, e.what());
  } catch (...) {
    c.abort();
    return ailo_error_set(out, AILO_NO_MEMORY, "Cannot write HTTP error");
  }
}
} // namespace
AILO_PUBLIC void ailo_roboflow_config_init(ailo_roboflow_config *c) {
  if (c)
    *c = {};
}
AILO_PUBLIC ailo_status
ailo_roboflow_handler_create(const ailo_roboflow_config *config,
                             ailo_roboflow_handler **out, ailo_error *error) {
  return ailo_roboflow_handler_create_with_yolo26(config, nullptr, 0, out,
                                                  error);
}
AILO_PUBLIC ailo_status ailo_roboflow_handler_create_with_yolo26(
    const ailo_roboflow_config *config,
    const ailo_roboflow_yolo26_model *models, size_t count,
    ailo_roboflow_handler **out, ailo_error *error) {
  if (out)
    *out = nullptr;
  return ailo::client::boundary(error, [&] {
    if (!config || !out)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Roboflow configuration/output are required");
    auto value = std::make_unique<roboflow_state>(*config, models, count);
    *out = &value.release()->shell;
  });
}
ailo_status rf::handle_request(ailo_roboflow_handler *self,
                               const ailo_http_request *request,
                               const ailo_http_transport *transport,
                               ailo_roboflow_info *provided, ailo_error *error,
                               const std::atomic<bool> *disconnected) {
  if (provided)
    *provided = {};
  ailo_error_clear(error);
  if (!self || !request || !transport || !transport->begin ||
      !transport->write || !transport->finish || !transport->abort)
    return ailo_error_set(
        error, AILO_INVALID_ARGUMENT,
        "Roboflow handler, request and complete transport are required");
  ailo_roboflow_info local{};
  auto &info = provided ? *provided : local;
  auto &state = *static_cast<roboflow_state *>(self->state);
  const uint64_t epoch = state.epoch.load();
  try {
    const auto id = rf::uuid();
    std::memcpy(info.request_id, id.c_str(), id.size() + 1);
    call active(state, *transport, info, epoch, disconnected);
    std::unique_lock<receiver_mutex> lock(state.mutex, std::try_to_lock);
    try {
      active.checkpoint();
      if (!lock.owns_lock())
        throw failure(AILO_BUSY, "Roboflow handler is busy");
      const auto status = dispatch(active, *request);
      active.finish();
      return status == AILO_OK
                 ? status
                 : ailo_error_set(error, status, "Method not allowed");
    } catch (const rf::rejection &e) {
      return serve_error(active, e, e.http, error, true);
    } catch (const failure &e) {
      return serve_error(active, e, http_status(e.status), error);
    } catch (const std::bad_alloc &) {
      return serve_error(
          active, failure(AILO_NO_MEMORY, "HTTP request allocation failed"),
          507, error);
    } catch (...) {
      return serve_error(active,
                         failure(AILO_INTERNAL_ERROR, "HTTP request failed"),
                         500, error);
    }
  } catch (...) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Cannot initialize HTTP request");
  }
}
AILO_PUBLIC ailo_status ailo_roboflow_handler_handle(
    ailo_roboflow_handler *self, const ailo_http_request *request,
    const ailo_http_transport *transport, ailo_roboflow_info *info,
    ailo_error *error) {
  return rf::handle_request(self, request, transport, info, error, nullptr);
}
AILO_PUBLIC void ailo_roboflow_handler_cancel(ailo_roboflow_handler *self) {
  if (self)
    static_cast<roboflow_state *>(self->state)->epoch.fetch_add(1);
}
AILO_PUBLIC void ailo_roboflow_handler_destroy(ailo_roboflow_handler *self) {
  if (self)
    delete static_cast<roboflow_state *>(self->state);
}
