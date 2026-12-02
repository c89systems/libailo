/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/vision_yolo26.h"
#include "ailo_client_internal.hpp"
#include "ailo_image_decode_internal.hpp"
#include "ailo_model_defaults.hpp"
#include "ailo_store_internal.hpp"
#include "ailo_vision_yolo26_internal.hpp"
#include <MNN/Interpreter.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <climits>
#include <cmath>
#include <cstring>
#include <fstream>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))

namespace {
using ailo::client::failure;
using ailo::client::receiver_mutex;
using ailo::client::storage::value;
constexpr size_t mib = 1024 * 1024;
constexpr size_t rows = 300, fields = 6;
constexpr size_t label_count = 4096;

void require(bool ok, const char *message,
             ailo_status status = AILO_INVALID_ARGUMENT) {
  if (!ok)
    throw failure(status, message);
}

struct owned_result : ailo_vision_yolo26_result {
  std::vector<ailo_vision_detection> items;
  std::vector<std::string> labels;
  owned_result()
      : ailo_vision_yolo26_result{0, 0, 0, nullptr,
                                  ailo_vision_yolo26_result_free} {}
};

std::vector<char> read_model(const std::string &path, size_t limit) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  require(bool(file), "Cannot open YOLO26 model", AILO_IO_FAILED);
  const auto size = file.tellg();
  require(size > 0, "Empty or unreadable YOLO26 model", AILO_MODEL_FAILED);
  require(static_cast<uint64_t>(size) <= limit,
          "YOLO26 model exceeds its byte limit", AILO_OUT_OF_RANGE);
  file.seekg(0);
  std::vector<char> data(static_cast<size_t>(size));
  require(bool(file.read(data.data(), size)) && file.peek() == EOF,
          "Cannot read complete YOLO26 model", AILO_IO_FAILED);
  return data;
}

std::vector<std::string> model_labels(MNN::Interpreter &model) {
  const char *text = model.bizCode();
  constexpr size_t limit = 128 * 1024;
  const size_t length = text ? strnlen(text, limit + 1) : 0;
  require(length && length <= limit,
          "Missing or excessive YOLO26 export metadata", AILO_MODEL_FAILED);
  try {
    const auto meta =
        ailo::client::storage::parse(std::string(text, length), limit);
    const auto &args = meta.at("args");
    require(
        meta.at("task").str() == "detect" &&
            meta.at("end2end").kind == value::boolean &&
            meta.at("end2end").text == "true" &&
            args.at("nms").kind == value::boolean &&
            args.at("nms").text == "false" &&
            args.at("dynamic").kind == value::boolean &&
            args.at("dynamic").text == "false",
        "Expected a static YOLO26 one-to-one detection export with nms=false",
        AILO_MODEL_FAILED);
    const auto &names = meta.at("names");
    require(names.kind == value::object && !names.fields.empty() &&
                names.fields.size() <= label_count,
            "Invalid YOLO26 class metadata", AILO_MODEL_FAILED);
    std::vector<std::string> result(names.fields.size());
    for (size_t id = 0; id < result.size(); ++id) {
      result[id] = names.at(std::to_string(id)).str();
      require(!result[id].empty() && result[id].size() <= 1024 &&
                  result[id].find('\0') == std::string::npos,
              "Invalid YOLO26 class name", AILO_MODEL_FAILED);
    }
    return result;
  } catch (const failure &e) {
    if (e.status == AILO_NO_MEMORY || e.status == AILO_MODEL_FAILED)
      throw;
    throw failure(AILO_MODEL_FAILED, "Invalid YOLO26 export metadata");
  }
}

bool fp32(const MNN::Tensor &tensor) {
  const auto type = tensor.getType();
  return type.code == halide_type_float && type.bits == 32 && type.lanes == 1;
}

struct runtime {
  std::unique_ptr<MNN::Interpreter, decltype(&MNN::Interpreter::destroy)> model{
      nullptr, MNN::Interpreter::destroy};
  MNN::Session *session = nullptr;
  MNN::Tensor *input = nullptr, *output = nullptr;
  std::unique_ptr<MNN::Tensor> host_input, host_output;
  std::vector<std::string> labels;
  size_t width = 0, height = 0;
  ailo_backend_policy backend = AILO_BACKEND_CPU;
};

struct letterbox {
  double scale;
  int width, height, left, top;
  letterbox(int iw, int ih, int ow, int oh)
      : scale(std::min(double(ow) / iw, double(oh) / ih)),
        width(std::max(1, int(std::nearbyint(iw * scale)))),
        height(std::max(1, int(std::nearbyint(ih * scale)))),
        left((ow - width) / 2), top((oh - height) / 2) {}
};

float sample(const unsigned char *rgb, int w, int h, size_t stride, int channel,
             double x, double y) {
  x = std::clamp(x, 0., double(w - 1));
  y = std::clamp(y, 0., double(h - 1));
  const int x0 = int(x), x1 = std::min(w - 1, x0 + 1);
  const int y0 = int(y), y1 = std::min(h - 1, y0 + 1);
  const double dx = x - x0, dy = y - y0;
  const auto pixel = [&](int px, int py) {
    return rgb[size_t(py) * stride + size_t(px) * 3 + channel];
  };
  // Ultralytics letterboxes RGB8 before division by 255. Quantize the
  // interpolated pixel before normalizing to preserve that input contract.
  const double a = pixel(x0, y0) * (1 - dx) + pixel(x1, y0) * dx;
  const double b = pixel(x0, y1) * (1 - dx) + pixel(x1, y1) * dx;
  return float(std::floor(a * (1 - dy) + b * dy + .5) / 255.);
}
} // namespace

struct yolo26_state {
  ailo_vision_yolo26 shell{this,
                           ailo_vision_yolo26_load,
                           ailo_vision_yolo26_unload,
                           ailo_vision_yolo26_get_info,
                           ailo_vision_yolo26_detect,
                           ailo_vision_yolo26_cancel,
                           ailo_vision_yolo26_destroy};
  ailo_vision_yolo26_config config;
  ailo::client::source_copy source;
  std::unique_ptr<runtime> loaded;
  receiver_mutex mutex;
  std::atomic<uint64_t> epoch{0};
  uint64_t operation_epoch = 0;
  const std::function<bool()> *parent_cancelled = nullptr;

  explicit yolo26_state(const ailo_vision_yolo26_config &cfg)
      : config(cfg), source(cfg.source) {
    require(ailo::model::has_source(cfg.source),
            "Provide the source of a prepared YOLO26 MNN model");
    require(cfg.backend == AILO_BACKEND_AUTO ||
                cfg.backend == AILO_BACKEND_CPU ||
                cfg.backend == AILO_BACKEND_VULKAN,
            "Unknown YOLO26 backend");
#ifndef AILO_NATIVE_VULKAN
    require(cfg.backend != AILO_BACKEND_VULKAN,
            "YOLO26 Vulkan backend is not built", AILO_UNSUPPORTED);
#endif
    require(cfg.threads >= 0 && cfg.threads <= 256,
            "YOLO26 thread count must be 0 to 256");
    config.source = source.value;
    if (!config.threads)
      config.threads = 2;
    if (!config.max_model_bytes)
      config.max_model_bytes = 256 * mib;
    if (!config.max_encoded_bytes)
      config.max_encoded_bytes = 16 * mib;
    if (!config.max_image_pixels)
      config.max_image_pixels = 16000000;
    if (!config.max_decoded_bytes)
      config.max_decoded_bytes = 128 * mib;
    require(config.max_model_bytes <= INT_MAX &&
                config.max_encoded_bytes <= INT_MAX &&
                config.max_image_pixels <= 64000000,
            "YOLO26 byte or pixel limit exceeds supported bounds",
            AILO_OUT_OF_RANGE);
    char *path = nullptr;
    ailo_error error{};
    const auto status = ailo_artifact_cache_path(&source.value, &path, &error);
    ailo_string_free(path);
    require(status == AILO_OK, error.message, status);
  }
  bool cancelled() const {
    return epoch.load() != operation_epoch ||
           (parent_cancelled && (*parent_cancelled)());
  }
  void checkpoint() const {
    require(!cancelled(), "YOLO26 operation cancelled", AILO_CANCELLED);
  }
  void load() {
    if (loaded)
      return;
    checkpoint();
    auto request = source.value;
    if (!request.local_path || !*request.local_path) {
      const auto limit = ailo::detail::to_native(request.max_bytes);
      if (!limit || limit > config.max_model_bytes)
        request.max_bytes = ailo::detail::from_unsigned(config.max_model_bytes);
    }
    request.user_data = this;
    request.progress = [](void *opaque, unsigned file, unsigned files,
                          ailo_u64 got, ailo_u64 total) {
      auto &self = *static_cast<yolo26_state *>(opaque);
      const auto &input = self.source.value;
      if (self.cancelled())
        return 0;
      return input.progress
                 ? input.progress(input.user_data, file, files, got, total)
                 : 1;
    };
    char *path = nullptr;
    ailo_error error{};
    const auto status = ailo_artifact_acquire(&request, &path, &error);
    const std::unique_ptr<char, decltype(&ailo_string_free)> resolved(
        path, ailo_string_free);
    require(status == AILO_OK, error.message, status);
    auto next = std::make_unique<runtime>();
    {
      const auto bytes = read_model(path, config.max_model_bytes);
      checkpoint();
      // The verified MNN buffer loader copies the local artifact and cannot
      // derive a supplemental .weight path from the file name.
      next->model.reset(
          MNN::Interpreter::createFromBuffer(bytes.data(), bytes.size()));
    }
    require(bool(next->model), "MNN rejected the YOLO26 model format",
            AILO_MODEL_FAILED);
    next->labels = model_labels(*next->model);
    checkpoint();
    MNN::BackendConfig backend;
    backend.precision = MNN::BackendConfig::Precision_High;
    MNN::ScheduleConfig schedule;
    const bool vulkan = config.backend == AILO_BACKEND_VULKAN;
    schedule.type = vulkan ? MNN_FORWARD_VULKAN : MNN_FORWARD_CPU;
    schedule.numThread = config.threads;
    schedule.backendConfig = &backend;
    next->model->setSessionMode(MNN::Interpreter::Session_Resize_Defer);
    next->session = next->model->createSession(schedule);
    require(next->session, "Cannot create YOLO26 MNN session",
            AILO_MODEL_FAILED);
    int actual = -1;
    // createSession(ScheduleConfig) creates one pipeline. BACKENDS writes one
    // entry per pipeline, and MNN may choose CPU if Vulkan is unavailable.
    require(next->model->getSessionInfo(next->session,
                                        MNN::Interpreter::BACKENDS, &actual) &&
                (vulkan ? actual == MNN_FORWARD_VULKAN
                        : actual == MNN_FORWARD_CPU ||
                              actual == MNN_FORWARD_CPU_EXTENSION),
            "MNN did not select the requested YOLO26 backend",
            AILO_UNSUPPORTED);
    next->backend = vulkan ? AILO_BACKEND_VULKAN : AILO_BACKEND_CPU;
    next->input = next->model->getSessionInput(next->session, "images");
    require(next->input &&
                next->model->getSessionInputAll(next->session).size() == 1 &&
                fp32(*next->input) &&
                next->input->getDimensionType() == MNN::Tensor::CAFFE,
            "YOLO26 must have one FP32 NCHW input named images",
            AILO_MODEL_FAILED);
    const auto shape = next->input->shape();
    require(shape.size() == 4 && shape[0] == 1 && shape[1] == 3 &&
                shape[2] >= 128 && shape[3] >= 128 && shape[2] <= 1280 &&
                shape[3] <= 1280 && shape[2] % 32 == 0 && shape[3] % 32 == 0,
            "Invalid YOLO26 static batch-1 input geometry", AILO_MODEL_FAILED);
    next->height = size_t(shape[2]);
    next->width = size_t(shape[3]);
    next->model->resizeSession(next->session);
    int resize = -1;
    require(next->model->getSessionInfo(
                next->session, MNN::Interpreter::RESIZE_STATUS, &resize) &&
                resize == 0,
            "MNN could not prepare YOLO26 tensors", AILO_MODEL_FAILED);
    next->output = next->model->getSessionOutput(next->session, "output0");
    require(next->output &&
                next->model->getSessionOutputAll(next->session).size() == 1 &&
                fp32(*next->output) &&
                next->output->shape() ==
                    std::vector<int>({1, int(rows), int(fields)}),
            "YOLO26 must return FP32 detections shaped [1,300,6]",
            AILO_MODEL_FAILED);
    next->host_input =
        std::make_unique<MNN::Tensor>(next->input, MNN::Tensor::CAFFE);
    next->host_output =
        std::make_unique<MNN::Tensor>(next->output, MNN::Tensor::CAFFE);
    require(next->host_input->host<float>() && next->host_output->host<float>(),
            "Cannot allocate YOLO26 host tensors", AILO_NO_MEMORY);
    checkpoint();
    loaded = std::move(next);
  }
  void detect(const unsigned char *rgb, int w, int h, size_t stride,
              const ailo_vision_yolo26_options &options, owned_result &result) {
    load();
    auto &net = *loaded;
    const int ow = int(net.width), oh = int(net.height);
    const letterbox box(w, h, ow, oh);
    auto *input = net.host_input->host<float>();
    std::fill_n(input, net.width * net.height * 3, 114.f / 255);
    for (int y = 0; y < box.height; ++y) {
      checkpoint();
      for (int x = 0; x < box.width; ++x)
        for (int c = 0; c < 3; ++c)
          input[(size_t(c) * oh + box.top + y) * ow + box.left + x] =
              sample(rgb, w, h, stride, c, (x + .5) * w / box.width - .5,
                     (y + .5) * h / box.height - .5);
    }
    // MNN's graph can reuse and overwrite the session's input buffer.
    require(net.input->copyFromHostTensor(net.host_input.get()) &&
                net.model->runSession(net.session) == MNN::NO_ERROR &&
                net.output->copyToHostTensor(net.host_output.get()),
            "YOLO26 MNN inference or transfer failed", AILO_MODEL_FAILED);
    checkpoint();
    result.width = size_t(w);
    result.height = size_t(h);
    const float *output = net.host_output->host<float>();
    std::vector<ailo_vision_detection> selected;
    for (size_t i = 0; i < rows; ++i) {
      const float *d = output + i * fields;
      require(std::all_of(d, d + fields,
                          [](float n) { return std::isfinite(n); }) &&
                  d[4] >= 0 && d[4] <= 1 && d[5] >= 0 &&
                  d[5] < net.labels.size() && d[5] == std::floor(d[5]),
              "Invalid YOLO26 detection tensor values", AILO_MODEL_FAILED);
      if (d[4] <= options.score_threshold)
        continue;
      const auto id = static_cast<ailo_u32>(d[5]);
      if (options.class_count &&
          std::find(options.class_ids, options.class_ids + options.class_count,
                    id) == options.class_ids + options.class_count)
        continue;
      const auto coord = [&](size_t i, int offset, int limit) {
        return float(
            std::clamp((d[i] - offset) / box.scale, 0., double(limit)));
      };
      ailo_vision_detection det{id,
                                nullptr,
                                d[4],
                                coord(0, box.left, w),
                                coord(1, box.top, h),
                                coord(2, box.left, w),
                                coord(3, box.top, h),
                                nullptr,
                                0,
                                0,
                                0};
      if (det.x1 < det.x2 && det.y1 < det.y2)
        selected.push_back(det);
    }
    // The one-to-one head has already selected candidates. Only filter and
    // rank the emitted rows. Applying a second suppression pass loses boxes.
    std::stable_sort(selected.begin(), selected.end(),
                     [](const auto &a, const auto &b) {
                       return a.confidence > b.confidence;
                     });
    if (options.max_results && selected.size() > options.max_results)
      selected.resize(options.max_results);
    result.labels.reserve(selected.size());
    for (const auto &d : selected)
      result.labels.push_back(net.labels[d.class_id]);
    result.items = std::move(selected);
    for (size_t i = 0; i < result.items.size(); ++i)
      result.items[i].class_name = result.labels[i].c_str();
    result.count = result.items.size();
    result.detections = result.items.data();
  }
};

namespace {
template <typename Work>
ailo_status operate(ailo_vision_yolo26 *shell, ailo_error *error, Work work,
                    const std::function<bool()> *cancelled = nullptr) {
  return ailo::client::boundary(error, [&] {
    require(shell, "A YOLO26 context is required");
    auto *self = static_cast<yolo26_state *>(shell->state);
    const auto epoch = self->epoch.load();
    std::unique_lock<receiver_mutex> lock(self->mutex, std::try_to_lock);
    require(lock.owns_lock(), "YOLO26 context is busy", AILO_BUSY);
    self->operation_epoch = epoch;
    // Only the active request's cancellation can reach a shared model.
    struct clear_parent {
      yolo26_state &context;
      ~clear_parent() { context.parent_cancelled = nullptr; }
    } reset{*self};
    self->parent_cancelled = cancelled;
    self->checkpoint();
    work(*self);
    self->checkpoint();
  });
}
} // namespace
AILO_PUBLIC void
ailo_vision_yolo26_config_init(ailo_vision_yolo26_config *cfg) {
  if (cfg)
    *cfg = {};
}
AILO_PUBLIC void
ailo_vision_yolo26_options_init(ailo_vision_yolo26_options *opt) {
  if (opt)
    *opt = {.25f, rows, nullptr, 0};
}
AILO_PUBLIC ailo_status
ailo_vision_yolo26_create(const ailo_vision_yolo26_config *cfg,
                          ailo_vision_yolo26 **out, ailo_error *error) {
  if (out)
    *out = nullptr;
  return ailo::client::boundary(error, [&] {
    require(cfg && out, "YOLO26 configuration and output are required");
    auto self = std::make_unique<yolo26_state>(*cfg);
    if (!cfg->lazy)
      self->load();
    *out = &self.release()->shell;
  });
}
AILO_PUBLIC ailo_status ailo_vision_yolo26_load(ailo_vision_yolo26 *self,
                                                ailo_error *error) {
  return ailo::vision::yolo26_load(self, error, nullptr);
}
ailo_status ailo::vision::yolo26_load(ailo_vision_yolo26 *self,
                                      ailo_error *error,
                                      const std::function<bool()> *cancelled) {
  return operate(self, error, [](auto &s) { s.load(); }, cancelled);
}
ailo_status ailo::vision::limits(ailo_vision_yolo26 *self, image_limits &limits,
                                 ailo_error *error) {
  return operate(self, error, [&](auto &s) {
    limits = {s.config.max_encoded_bytes, s.config.max_image_pixels,
              s.config.max_decoded_bytes};
  });
}
AILO_PUBLIC ailo_status ailo_vision_yolo26_unload(ailo_vision_yolo26 *self,
                                                  ailo_error *error) {
  return operate(self, error, [](auto &s) { s.loaded.reset(); });
}
AILO_PUBLIC ailo_status ailo_vision_yolo26_get_info(
    ailo_vision_yolo26 *self, ailo_vision_yolo26_info *out, ailo_error *error) {
  if (out)
    *out = {};
  ailo_vision_yolo26_info info{};
  const auto status = operate(self, error, [&](auto &s) {
    require(out, "YOLO26 info output is required");
    if (!s.loaded)
      return;
    const auto &m = *s.loaded;
    float memory = 0;
    m.model->getSessionInfo(m.session, MNN::Interpreter::MEMORY, &memory);
    info = {1, m.backend, m.width, m.height, m.labels.size(), memory};
  });
  if (status == AILO_OK)
    *out = info;
  return status;
}
ailo_status ailo::vision::yolo26_detect(
    ailo_vision_yolo26 *self, const ailo_vision_image *image,
    const ailo_vision_yolo26_options *provided, ailo_vision_yolo26_result **out,
    ailo_error *error, const std::function<bool()> *cancelled) {
  if (out)
    *out = nullptr;
  std::unique_ptr<owned_result> result;
  const auto status = operate(
      self, error,
      [&](auto &s) {
        require(image && image->data && image->bytes && out,
                "YOLO26 image bytes and output are required");
        ailo_vision_yolo26_options options;
        ailo_vision_yolo26_options_init(&options);
        if (provided)
          options = *provided;
        require(std::isfinite(options.score_threshold) &&
                    options.score_threshold >= 0 &&
                    options.score_threshold <= 1 &&
                    options.class_count <= label_count &&
                    (!options.class_count || options.class_ids),
                "Invalid YOLO26 threshold or class allowlist");
        result = std::make_unique<owned_result>();
        if (image->format == AILO_VISION_IMAGE_ENCODED) {
          require(!image->width && !image->height && !image->stride,
                  "Encoded image must have zero RGB dimensions and stride");
          require(image->bytes <= s.config.max_encoded_bytes,
                  "YOLO26 encoded image exceeds its limit", AILO_OUT_OF_RANGE);
          size_t scratch = 0;
          ailo::image::decode(
              image->data, image->bytes, s.config.max_image_pixels,
              [&](size_t bytes) {
                require(bytes <= s.config.max_decoded_bytes - scratch,
                        "YOLO26 decoded image exceeds its limit",
                        AILO_OUT_OF_RANGE);
                scratch += bytes;
                s.checkpoint();
              },
              [&] { return s.cancelled(); },
              [&](const unsigned char *rgb, int w, int h) {
                s.detect(rgb, w, h, size_t(w) * 3, options, *result);
              });
        } else {
          const size_t w = image->width, h = image->height,
                       stride = image->stride;
          require(image->format == AILO_VISION_IMAGE_RGB8 && w && h &&
                      w <= INT_MAX / 3 && h <= INT_MAX && stride >= w * 3 &&
                      image->bytes >= w * 3 &&
                      h - 1 <= (image->bytes - w * 3) / stride,
                  "Invalid YOLO26 RGB image dimensions, stride or bytes");
          require(w <= s.config.max_image_pixels / h &&
                      w <= s.config.max_decoded_bytes / 3 / h,
                  "YOLO26 RGB image exceeds its limit", AILO_OUT_OF_RANGE);
          s.detect(static_cast<const unsigned char *>(image->data), int(w),
                   int(h), stride, options, *result);
        }
      },
      cancelled);
  if (status == AILO_OK)
    *out = result.release();
  return status;
}
AILO_PUBLIC ailo_status ailo_vision_yolo26_detect(
    ailo_vision_yolo26 *self, const ailo_vision_image *image,
    const ailo_vision_yolo26_options *options, ailo_vision_yolo26_result **out,
    ailo_error *error) {
  return ailo::vision::yolo26_detect(self, image, options, out, error, nullptr);
}
AILO_PUBLIC void ailo_vision_yolo26_cancel(ailo_vision_yolo26 *self) {
  if (self)
    static_cast<yolo26_state *>(self->state)->epoch.fetch_add(1);
}
AILO_PUBLIC void ailo_vision_yolo26_destroy(ailo_vision_yolo26 *self) {
  if (self)
    delete static_cast<yolo26_state *>(self->state);
}
AILO_PUBLIC void
ailo_vision_yolo26_result_free(ailo_vision_yolo26_result *result) {
  delete static_cast<owned_result *>(result);
}
