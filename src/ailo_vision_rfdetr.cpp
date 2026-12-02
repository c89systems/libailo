/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * Public boundary for the separately attributed Apache-2.0 RF-DETR fork. */
#include "ailo/vision_rfdetr.h"
#include "ailo_bounded_json_internal.hpp"
#include "ailo_client_internal.hpp"
#include "ailo_image_decode_internal.hpp"
#include "ailo_logging_internal.hpp"
#include "ailo_model_defaults.hpp"
#include "ailo_vision_rfdetr_internal.hpp"
#include "backend.hpp"
#include "common.hpp"
#include "image_io.hpp"
#include "model_loader.hpp"
#include "postprocess.hpp"
#include "rfdetr_model.hpp"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <limits>
#include <sys/stat.h>

#define AILO_PUBLIC extern "C" __attribute__((visibility("default")))
namespace {
using ailo::client::failure;
using ailo::client::receiver_mutex;
constexpr size_t mib = 1024 * 1024;
size_t add(size_t a, size_t b) {
  if (b > SIZE_MAX - a)
    throw failure(AILO_OUT_OF_RANGE, "RF-DETR memory size overflow");
  return a + b;
}
size_t mul(size_t a, size_t b) {
  if (a && b > SIZE_MAX / a)
    throw failure(AILO_OUT_OF_RANGE, "RF-DETR memory size overflow");
  return a * b;
}
void require(bool valid, const char *message) {
  if (!valid)
    throw failure(AILO_INVALID_ARGUMENT, message);
}
ailo_status translate(rfdetr_status status) {
  switch (status) {
  case RFDETR_OK:
    return AILO_OK;
  case RFDETR_ERR_INVALID_ARG:
  case RFDETR_ERR_DECODE:
    return AILO_INVALID_ARGUMENT;
  case RFDETR_ERR_OUT_OF_MEMORY:
    return AILO_NO_MEMORY;
  case RFDETR_ERR_RESOURCE_LIMIT:
    return AILO_OUT_OF_RANGE;
  case RFDETR_ERR_CANCELLED:
    return AILO_CANCELLED;
  case RFDETR_ERR_NOT_IMPLEMENTED:
    return AILO_UNSUPPORTED;
  case RFDETR_ERR_FILE_NOT_FOUND:
  case RFDETR_ERR_IO:
    return AILO_IO_FAILED;
  default:
    return AILO_MODEL_FAILED;
  }
}
void check(rfdetr_status status, const std::string &detail = {}) {
  if (status != RFDETR_OK)
    throw failure(translate(status),
                  detail.empty() ? rfdetr_status_str(status) : detail);
}
const char *backend_name(ailo_backend_policy policy) {
  return policy == AILO_BACKEND_CPU      ? "cpu"
         : policy == AILO_BACKEND_VULKAN ? "vulkan"
                                         : "auto";
}
struct loaded_model {
  rfdetr::BackendCtx backend;
  std::unique_ptr<rfdetr::Model, decltype(&rfdetr::model_free)> model{
      nullptr, rfdetr::model_free};
  std::string device, precision;
  size_t transient = 0;
  ~loaded_model() {
    // Native buffers must be released before their device/backend owners.
    model.reset();
    rfdetr::free_backend_ctx(backend);
  }
};
struct result_owner : ailo_vision_rfdetr_result {
  std::vector<ailo_vision_detection> values;
  std::vector<std::string> names;
  rfdetr_detection *native = nullptr;
  size_t native_count = 0;
  result_owner()
      : ailo_vision_rfdetr_result{0, 0, 0, nullptr,
                                  ailo_vision_rfdetr_result_free} {}
  ~result_owner() { rfdetr_detections_free(native, native_count); }
};
} // namespace
struct rfdetr_state {
  ailo_vision_rfdetr shell{this,
                           ailo_vision_rfdetr_load,
                           ailo_vision_rfdetr_unload,
                           ailo_vision_rfdetr_detect,
                           ailo_vision_rfdetr_capabilities,
                           ailo_vision_rfdetr_devices,
                           ailo_vision_rfdetr_cancel,
                           ailo_vision_rfdetr_destroy};
  ailo::client::source_copy source;
  ailo_vision_rfdetr_config config;
  std::string device, last_error;
  receiver_mutex mutex;
  std::atomic<uint64_t> cancel_epoch{0};
  uint64_t operation_epoch = 0;
  const std::function<bool()> *parent_cancelled = nullptr;
  bool backend_owned = false, progress_failed = false;
  std::unique_ptr<ailo::client::logging_state> logging;
  std::unique_ptr<loaded_model> loaded;
  size_t working_limit = 0;
  explicit rfdetr_state(const ailo_vision_rfdetr_config &, pslog_logger *);
  ~rfdetr_state();
  void backend_init() {
    if (!backend_owned) {
      ailo::detail::backend_acquire();
      backend_owned = true;
    }
  }
  bool is_cancelled() const {
    return cancel_epoch.load() != operation_epoch ||
           (parent_cancelled && (*parent_cancelled)());
  }
  void checkpoint() const {
    if (is_cancelled())
      throw failure(AILO_CANCELLED, "RF-DETR operation cancelled");
  }
  void load(size_t ambient_bytes = 0);
  void detect(const rfdetr_image &, const ailo_vision_rfdetr_options &,
              result_owner &, size_t codec_bytes, bool roboflow,
              const std::vector<std::string> *classes);
};
namespace {
struct parent_cancellation {
  rfdetr_state &self;
  parent_cancellation(rfdetr_state &value,
                      const std::function<bool()> *cancelled)
      : self(value) {
    // Installed only under the native operation lock. Cancel the owning
    // handler's workers without cancelling a different context borrower.
    self.parent_cancelled = cancelled;
  }
  ~parent_cancellation() { self.parent_cancelled = nullptr; }
};
bool abort_operation(void *user) {
  return static_cast<rfdetr_state *>(user)->is_cancelled();
}
void native_log(rfdetr_log_level level, const char *message,
                void *user) noexcept {
  auto &self = *static_cast<rfdetr_state *>(user);
  try {
    if (level == RFDETR_LOG_ERROR)
      self.last_error.assign(message ? message : "",
                             message ? strnlen(message, 1024) : 0);
    const auto scope = ggml_log_scope_get();
    if (scope.callback) {
      const ggml_log_level mapped[] = {GGML_LOG_LEVEL_DEBUG,
                                       GGML_LOG_LEVEL_INFO, GGML_LOG_LEVEL_WARN,
                                       GGML_LOG_LEVEL_ERROR};
      scope.callback(
          mapped[static_cast<unsigned>(level) < 4 ? level : RFDETR_LOG_ERROR],
          message, scope.user_data);
    }
  } catch (...) { /* Diagnostics must not unwind a native worker/callback. */
  }
}
int progress(void *user, unsigned shard, unsigned shards, ailo_u64 bytes,
             ailo_u64 total) {
  auto &self = *static_cast<rfdetr_state *>(user);
  if (self.is_cancelled())
    return 0;
  try {
    const auto &input = self.source.value;
    return !input.progress ||
           input.progress(input.user_data, shard, shards, bytes, total);
  } catch (...) {
    self.progress_failed = true;
    return 0;
  }
}
template <class Work> ailo_status boundary(ailo_error *error, Work work) {
  return ailo::client::boundary(error, [&] {
    try {
      work();
    } catch (const std::length_error &) {
      throw failure(AILO_OUT_OF_RANGE,
                    "RF-DETR allocation extent exceeds supported bounds");
    }
  });
}
template <class Work>
ailo_status operation(ailo_vision_rfdetr *shell, ailo_error *error,
                      ailo::client::log_phase phase, Work work) {
  if (!shell)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "A live RF-DETR context is required");
  auto *self = static_cast<rfdetr_state *>(shell->state);
  return boundary(error, [&] {
    // Capture before taking the mutex: a cancel after another caller observes
    // BUSY must not be erased by resetting a boolean inside the new operation.
    // An idle cancel is naturally consumed by the next call's fresh snapshot.
    const auto epoch = self->cancel_epoch.load();
    std::unique_lock<receiver_mutex> lock(self->mutex, std::try_to_lock);
    if (!lock.owns_lock())
      throw failure(AILO_BUSY, "RF-DETR context has an active operation");
    self->operation_epoch = epoch;
    self->last_error.clear();
    ailo::client::log_scope logger(self->logging.get(), phase);
    rfdetr::log_scope native(native_log, self);
    work(*self);
    self->checkpoint();
  });
}
template <class Work>
ailo_status snapshot(ailo_vision_rfdetr *self, char **out, ailo_error *error,
                     ailo::client::log_phase phase, Work work) {
  if (out)
    *out = nullptr;
  if (!out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "RF-DETR snapshot output is required");
  std::unique_ptr<char, decltype(&ailo_string_free)> value(nullptr,
                                                           ailo_string_free);
  const auto status = operation(self, error, phase, [&](auto &context) {
    const auto text = work(context);
    char *buffer = nullptr;
    ailo::client::owned_json(text, &buffer);
    value.reset(buffer);
  });
  // Cancellation can arrive after serialization. Publish only after the final
  // operation checkpoint, so failure always leaves the caller's output empty.
  if (status == AILO_OK)
    *out = value.release();
  return status;
}
void validate_options(const ailo_vision_rfdetr_options &options) {
  require(std::isfinite(options.score_threshold) &&
              options.score_threshold >= 0 && options.score_threshold <= 1 &&
              std::isfinite(options.mask_threshold) &&
              options.mask_threshold >= 0 && options.mask_threshold <= 1,
          "RF-DETR score/mask thresholds must be finite values in [0,1]");
  require(options.max_results <= UINT32_MAX && options.class_count <= 65536 &&
              (options.class_ids || !options.class_count),
          "Invalid RF-DETR result limit or class allowlist");
}
void validate_image(const rfdetr_state &self, const ailo_vision_image &image) {
  require(image.data && image.bytes, "RF-DETR requires nonempty image bytes");
  if (image.format == AILO_VISION_IMAGE_ENCODED) {
    require(!image.width && !image.height && !image.stride,
            "Encoded images do not accept RGB dimensions or stride");
    if (image.bytes > self.config.max_encoded_bytes)
      throw failure(AILO_OUT_OF_RANGE, "Encoded image exceeds its byte limit");
  } else {
    require(image.format == AILO_VISION_IMAGE_RGB8 && image.width &&
                image.height && image.width <= INT_MAX &&
                image.height <= INT_MAX && image.stride <= INT_MAX &&
                image.width <= image.stride / 3,
            "Invalid RGB8 image dimensions or stride");
    const size_t extent =
        add(mul(image.height - 1, image.stride), mul(image.width, 3));
    require(extent <= image.bytes,
            "RGB8 image bytes do not contain its last complete row");
    if (image.width > self.config.max_image_pixels / image.height ||
        mul(mul(image.width, image.height), 3) > self.config.max_decoded_bytes)
      throw failure(AILO_OUT_OF_RANGE,
                    "RGB8 image exceeds its pixel/decoded byte limit");
  }
}
} // namespace
rfdetr_state::~rfdetr_state() {
  std::unique_lock<receiver_mutex> lock(mutex);
  ailo::client::log_scope logger(logging.get(),
                                 ailo::client::log_phase::destroy);
  rfdetr::log_scope native(native_log, this);
  loaded.reset();
  if (backend_owned)
    ailo::detail::backend_release();
}
rfdetr_state::rfdetr_state(const ailo_vision_rfdetr_config &input,
                           pslog_logger *logger)
    : source(
          ailo::model::with_default(input.source, ailo::model::rfdetr_default)),
      config(input) {
  require(input.backend >= AILO_BACKEND_AUTO &&
              input.backend <= AILO_BACKEND_VULKAN && input.threads >= 0 &&
              input.threads <= 256,
          "Invalid RF-DETR backend/thread configuration");
  if (input.device) {
    const size_t n = strnlen(input.device, 256);
    require(n == 39 && !std::memcmp(input.device, "vulkan:", 7),
            "RF-DETR device must be a Vulkan UUID identity");
    for (size_t i = 7; i < n; ++i)
      require((input.device[i] >= '0' && input.device[i] <= '9') ||
                  (input.device[i] >= 'a' && input.device[i] <= 'f'),
              "RF-DETR device UUID must use lowercase hexadecimal");
    device.assign(input.device, n);
    require(config.backend != AILO_BACKEND_CPU,
            "CPU placement cannot include a Vulkan device");
  }
  require(!source.value.split_shards,
          "RF-DETR requires a single GGUF artifact");
  config.source = source.value;
  config.device = device.empty() ? nullptr : device.c_str();
  if (!config.threads)
    config.threads = 4;
  if (!config.max_encoded_bytes)
    config.max_encoded_bytes = 16 * mib;
  if (!config.max_image_pixels)
    config.max_image_pixels = 16000000;
  if (!config.max_decoded_bytes)
    config.max_decoded_bytes = 128 * mib;
  if (!config.max_result_bytes)
    config.max_result_bytes = 128 * mib;
  const uint64_t requested = ailo::detail::to_native(input.max_working_bytes);
  const uint64_t limit =
      requested ? requested : UINT64_C(8) * 1024 * 1024 * 1024;
  if (limit > SIZE_MAX || config.max_encoded_bytes > INT_MAX ||
      config.max_image_pixels > 64000000 ||
      config.max_decoded_bytes > SIZE_MAX / 2 ||
      config.max_result_bytes < sizeof(result_owner))
    throw failure(AILO_OUT_OF_RANGE,
                  "RF-DETR resource limits exceed supported bounds");
  working_limit = static_cast<size_t>(limit);
  config.max_working_bytes = ailo::detail::from_unsigned(limit);
  char *path = nullptr;
  ailo_error error{};
  const auto status = ailo_model_cache_path(&source.value, &path, &error);
  ailo_string_free(path);
  if (status != AILO_OK)
    throw failure(status, error.message);
  if (logger)
    logging = std::make_unique<ailo::client::logging_state>(logger, "rfdetr");
}
void rfdetr_state::load(size_t ambient_bytes) {
  if (loaded)
    return;
  checkpoint();
  backend_init();
  ggml_backend_dev_t chosen = nullptr;
  std::string chosen_id;
  // Auto stays on the qualified CPU path; an explicit GPU request is honored.
  if (config.backend == AILO_BACKEND_VULKAN || !device.empty()) {
    for (const auto &candidate : ailo::client::gpu_devices()) {
      if (!device.empty() && candidate.id != device)
        continue;
      if (!candidate.eligible) {
        if (!device.empty())
          throw failure(AILO_UNSUPPORTED, candidate.reason);
        continue;
      }
      chosen = candidate.device;
      chosen_id = candidate.id;
      break;
    }
    if (!chosen)
      throw failure(
          AILO_UNSUPPORTED,
          "Requested RF-DETR Vulkan device is unavailable or ineligible");
  }
  auto acquire = source.value;
  acquire.progress = progress;
  acquire.user_data = this;
  progress_failed = false;
  char *path = nullptr;
  ailo_error error{};
  const auto status = ailo_model_acquire(&acquire, &path, &error);
  std::unique_ptr<char, decltype(&ailo_string_free)> owner(path,
                                                           ailo_string_free);
  if (progress_failed)
    throw failure(AILO_INTERNAL_ERROR,
                  "RF-DETR acquisition callback raised an exception");
  if (status != AILO_OK)
    throw failure(status, error.message);
  checkpoint();
  struct stat file{};
  if (stat(path, &file) || file.st_size < 0)
    throw failure(AILO_IO_FAILED, "Cannot stat RF-DETR GGUF");
  // Admission includes room for parser metadata and tensor upload, before GGUF
  // constructs its native metadata containers. It is not a process RSS limit.
  if (ambient_bytes > working_limit ||
      static_cast<uint64_t>(file.st_size) > (working_limit - ambient_bytes) / 4)
    throw failure(
        AILO_OUT_OF_RANGE,
        "RF-DETR artifact exceeds its working-memory admission limit");
  auto next = std::make_unique<loaded_model>();
  rfdetr_status native = RFDETR_OK;
  next->model.reset(rfdetr::model_load(path, &native));
  check(native, last_error);
  if (!next->model)
    throw failure(AILO_MODEL_FAILED, "RF-DETR model loader returned no model");
  check(rfdetr::model_validate_tensors(*next->model), last_error);
  auto &model = *next->model;
  const auto &c = model.config;
  for (const auto &name : c.class_names) {
    if (name.size() > 65536)
      throw failure(AILO_OUT_OF_RANGE, "RF-DETR class name exceeds 64 KiB");
    ailo::client::require_utf8(name.data(), name.size());
  }
  const size_t bookkeeping =
      rfdetr::backend_ctx_metadata_bytes(chosen != nullptr);
  size_t fixed = add(bookkeeping, add(ggml_get_mem_size(model.meta),
                                      ggml_get_mem_size(model.extras_ctx)));
  fixed = add(fixed, mul(gguf_get_data_offset(model.gguf), 4));
  fixed = add(fixed, mul(static_cast<size_t>(config.threads), 128 * 1024));
  if (fixed > working_limit - ambient_bytes)
    throw failure(AILO_OUT_OF_RANGE,
                  "RF-DETR backend bookkeeping exceeds working-memory limit");
  next->backend = rfdetr::init_backend_ctx(config.threads, &native, chosen);
  check(native, last_error);
  auto &backend = next->backend;
  backend.memory_limit = working_limit;
  backend.cancelled = abort_operation;
  backend.cancel_user = this;
  auto buft = rfdetr::backend_ctx_weight_buft(backend);
  fixed =
      add(fixed,
          add(ggml_backend_alloc_ctx_tensors_from_buft_size(model.meta, buft),
              ggml_backend_alloc_ctx_tensors_from_buft_size(model.extras_ctx,
                                                            buft)));
  backend.fixed_bytes = fixed;
  const size_t tokens =
      mul(c.image_size / c.patch_size, c.image_size / c.patch_size);
  // Reserve host vectors from both graph stages conservatively; graph arenas
  // are disjoint in time, while their reusable compute buffers coexist.
  size_t floats =
      mul(tokens, add(c.num_classes, add(8, mul(2, c.decoder.model_dim))));
  floats = add(floats,
               mul(c.num_queries, add(mul(2, c.num_classes),
                                      add(32, mul(4, c.decoder.model_dim)))));
  if (c.has_segmentation_head)
    floats = add(floats, mul(c.num_queries,
                             mul(c.image_size / c.mask_downsample_ratio,
                                 c.image_size / c.mask_downsample_ratio)));
  floats = add(floats, mul(mul(c.image_size, c.image_size), 3));
  next->transient = add(257 * mib, mul(floats, sizeof(float)));
  size_t embedding = 0;
  auto pe = model.tensors.find("backbone.pos_embed");
  if (pe != model.tensors.end())
    embedding = mul(ggml_nelements(pe->second), 3 * sizeof(float));
  embedding =
      add(embedding, mul(add(tokens, 1), mul(c.backbone.dim, sizeof(float))));
  if (fixed > working_limit - ambient_bytes ||
      add(64 * 1024, embedding) > working_limit - ambient_bytes - fixed ||
      next->transient > working_limit - ambient_bytes - fixed)
    throw failure(AILO_OUT_OF_RANGE,
                  "RF-DETR model scratch exceeds its working-memory limit");
  checkpoint();
  check(rfdetr::model_realize_weights(model,
                                      backend.gpu ? backend.gpu : backend.cpu,
                                      abort_operation, this),
        last_error);
  checkpoint();
  bool f16 = false, quantized = false;
  for (const auto &item : model.tensors) {
    f16 |= item.second->type == GGML_TYPE_F16;
    quantized |= ggml_is_quantized(item.second->type);
  }
  next->precision = quantized ? "quantized_weights"
                    : f16     ? "mixed_f16_f32_weights"
                              : "f32_weights";
  next->device = chosen_id;
  loaded = std::move(next);
}
void rfdetr_state::detect(const rfdetr_image &image,
                          const ailo_vision_rfdetr_options &options,
                          result_owner &result, size_t codec_bytes,
                          bool roboflow,
                          const std::vector<std::string> *classes) {
  load(codec_bytes);
  checkpoint();
  auto &native = *loaded;
  const auto &c = native.model->config;
  if (options.masks && !c.has_segmentation_head)
    throw failure(AILO_UNSUPPORTED,
                  "RF-DETR model has no instance segmentation head");
  for (size_t i = 0; i < options.class_count; ++i)
    require(options.class_ids[i] < c.num_classes,
            "RF-DETR class allowlist contains an unknown class ID");
  auto &backend = native.backend;
  backend.temporary_bytes = add(native.transient, codec_bytes);
  backend.failure = RFDETR_OK;
  backend.cpu_fallback_ops.clear();
  backend.gpu_nodes = backend.cpu_nodes = 0;
  backend.host_to_device_bytes = backend.device_to_host_bytes = 0;
  size_t reserved = add(backend.fixed_bytes, backend.temporary_bytes);
  reserved = add(reserved, add(backend.graph_bytes[0], backend.graph_bytes[1]));
  if (reserved > working_limit)
    throw failure(
        AILO_OUT_OF_RANGE,
        "RF-DETR image and native buffers exceed working-memory limit");
  float *preprocessed = nullptr;
  int w = 0, h = 0;
  check(rfdetr_preprocess(&image, static_cast<int>(c.image_size),
                          static_cast<int>(c.image_size), c.preprocess_mean,
                          c.preprocess_std, c.preprocess_bilinear_no_antialias,
                          &preprocessed, &w, &h));
  std::unique_ptr<float, decltype(&std::free)> pixels(preprocessed, std::free);
  checkpoint();
  auto output = rfdetr::rfdetr_model_forward(*native.model, pixels.get(), w,
                                             backend, options.masks != 0);
  check(backend.failure, last_error);
  checkpoint();
  if (output.class_logits.empty() || output.bbox_cxcywh.empty())
    throw failure(AILO_MODEL_FAILED,
                  "RF-DETR forward produced no model outputs");
  // The native allocation shares this result's budget with its C++ owner and
  // public views; charge the already-live owner before allocating detections.
  const size_t native_budget = config.max_result_bytes - sizeof(result_owner);
  if (options.masks && output.masks.empty())
    throw failure(AILO_MODEL_FAILED, "RF-DETR model omitted requested masks");
  if (roboflow) {
    std::vector<uint32_t> allowed;
    const bool filtered = classes && !classes->empty();
    const auto background = std::find(
        c.class_names.begin(), c.class_names.end(), "background_class83422");
    if (filtered || background != c.class_names.end()) {
      for (size_t i = 0; i < c.class_names.size(); ++i)
        if (c.class_names[i] != "background_class83422" &&
            (!filtered || std::find(classes->begin(), classes->end(),
                                    c.class_names[i]) != classes->end()))
          allowed.push_back(static_cast<uint32_t>(i));
      // A nonempty name filter with no matching labels selects no pairs.
      // UINT32_MAX cannot be a valid logit index (classes <= UINT32_MAX).
      if (allowed.empty())
        allowed.push_back(UINT32_MAX);
    }
    check(rfdetr::select_roboflow(
        output.class_logits.data(), output.bbox_cxcywh.data(),
        options.masks ? output.masks.data() : nullptr, output.mask_w,
        output.mask_h, options.mask_threshold, c.num_queries, c.num_classes,
        options.score_threshold, static_cast<uint32_t>(options.max_results),
        image.width, image.height, native_budget, &result.native,
        &result.native_count, abort_operation, this, allowed.data(),
        allowed.size()));
  } else if (options.masks) {
    if (output.masks.empty())
      throw failure(AILO_MODEL_FAILED, "RF-DETR model omitted requested masks");
    check(rfdetr_select_detections_with_masks(
        output.class_logits.data(), output.bbox_cxcywh.data(),
        output.masks.data(), output.mask_w, output.mask_h,
        options.mask_threshold, c.num_queries, c.num_classes,
        options.score_threshold, static_cast<uint32_t>(options.max_results),
        options.class_ids, options.class_count, image.width, image.height,
        native_budget, &result.native, &result.native_count, abort_operation,
        this));
  } else
    check(rfdetr_select_detections(
        output.class_logits.data(), output.bbox_cxcywh.data(), c.num_queries,
        c.num_classes, options.score_threshold,
        static_cast<uint32_t>(options.max_results), options.class_ids,
        options.class_count, image.width, image.height, native_budget,
        &result.native, &result.native_count, abort_operation, this));
  checkpoint();
  size_t bytes =
      add(sizeof(result_owner),
          mul(result.native_count,
              add(sizeof(rfdetr_detection),
                  add(sizeof(ailo_vision_detection), sizeof(std::string)))));
  for (size_t i = 0; i < result.native_count; ++i) {
    const auto &d = result.native[i];
    bytes = add(bytes, add(c.class_names[d.class_id].size(), 1));
    if (d.mask)
      bytes = add(bytes, mul(d.mask_width, d.mask_height));
  }
  if (bytes > config.max_result_bytes)
    throw failure(AILO_OUT_OF_RANGE,
                  "RF-DETR complete result exceeds its byte limit");
  result.names.reserve(result.native_count);
  result.values.reserve(result.native_count);
  for (size_t i = 0; i < result.native_count; ++i)
    result.names.push_back(c.class_names[result.native[i].class_id]);
  for (size_t i = 0; i < result.native_count; ++i) {
    const auto &d = result.native[i];
    auto category = d.class_id;
    if (roboflow) {
      // Only Roboflow's explicit marker establishes a background slot. Empty
      // COCO labels retain their native IDs; guessing would shift valid labels.
      const auto bg = std::find(c.class_names.begin(), c.class_names.end(),
                                "background_class83422");
      if (bg != c.class_names.end()) {
        const auto index = static_cast<size_t>(bg - c.class_names.begin());
        if (category == index)
          continue;
        if (category > index)
          --category;
      }
    }
    result.values.push_back({category, result.names[i].c_str(), d.score, d.x1,
                             d.y1, d.x2, d.y2, d.mask,
                             static_cast<size_t>(d.mask_width),
                             static_cast<size_t>(d.mask_height),
                             static_cast<size_t>(d.mask_width)});
  }
  result.width = image.width;
  result.height = image.height;
  result.count = result.values.size();
  result.detections = result.values.data();
}
AILO_PUBLIC void
ailo_vision_rfdetr_config_init(ailo_vision_rfdetr_config *config) {
  if (config)
    *config = {};
}
AILO_PUBLIC void
ailo_vision_rfdetr_options_init(ailo_vision_rfdetr_options *options) {
  if (options) {
    *options = {};
    options->score_threshold = .5f;
    options->mask_threshold = .5f;
    options->max_results = 300;
  }
}
AILO_PUBLIC ailo_status
ailo_vision_rfdetr_create(const ailo_vision_rfdetr_config *config,
                          ailo_vision_rfdetr **out, ailo_error *error) {
  return ailo_vision_rfdetr_create_with_logger(config, nullptr, out, error);
}
AILO_PUBLIC ailo_status ailo_vision_rfdetr_create_with_logger(
    const ailo_vision_rfdetr_config *config, pslog_logger *logger,
    ailo_vision_rfdetr **out, ailo_error *error) {
  if (out)
    *out = nullptr;
  if (!config || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "RF-DETR configuration/output are required");
  return boundary(error, [&] {
    auto self = std::make_unique<rfdetr_state>(*config, logger);
    if (!config->lazy) {
      const auto status = ailo_vision_rfdetr_load(&self->shell, error);
      if (status != AILO_OK)
        throw failure(status,
                      error ? error->message : "RF-DETR eager load failed");
    }
    *out = &self.release()->shell;
  });
}
AILO_PUBLIC ailo_status ailo_vision_rfdetr_load(ailo_vision_rfdetr *self,
                                                ailo_error *error) {
  return operation(self, error, ailo::client::log_phase::load,
                   [](auto &value) { value.load(); });
}
AILO_PUBLIC ailo_status ailo_vision_rfdetr_unload(ailo_vision_rfdetr *self,
                                                  ailo_error *error) {
  return operation(self, error, ailo::client::log_phase::destroy,
                   [](auto &value) {
                     // HTTP model removal releases device/weight buffers, not
                     // the borrowed context or its copied source configuration.
                     // Result ownership is independent of this model owner.
                     value.checkpoint();
                     value.loaded.reset();
                   });
}
static ailo_status
detect_impl(ailo_vision_rfdetr *self, const ailo_vision_image *input,
            const ailo_vision_rfdetr_options *parameters,
            ailo_vision_rfdetr_result **out, ailo_error *error, bool roboflow,
            const std::vector<std::string> *classes = nullptr,
            const std::function<bool()> *cancelled = nullptr) {
  if (out)
    *out = nullptr;
  if (!input || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "RF-DETR image/output are required");
  std::unique_ptr<result_owner> result;
  const auto status = operation(
      self, error, ailo::client::log_phase::generate, [&](auto &value) {
        parent_cancellation parent(value, cancelled);
        value.checkpoint();
        ailo_vision_rfdetr_options options{};
        ailo_vision_rfdetr_options_init(&options);
        if (parameters)
          options = *parameters;
        validate_options(options);
        validate_image(value, *input);
        result = std::make_unique<result_owner>();
        if (input->format == AILO_VISION_IMAGE_ENCODED) {
          size_t decoded = 0;
          ailo::image::decode(
              input->data, input->bytes, value.config.max_image_pixels,
              [&](size_t bytes) {
                decoded = add(decoded, bytes);
                if (decoded > value.config.max_decoded_bytes)
                  throw failure(AILO_OUT_OF_RANGE,
                                "RF-DETR codec exceeds its decoded byte limit");
                if (decoded > value.working_limit)
                  throw failure(AILO_OUT_OF_RANGE,
                                "RF-DETR codec exceeds working-memory limit");
                value.checkpoint();
              },
              [&] { return value.is_cancelled(); },
              [&](const unsigned char *data, int w, int h) {
                rfdetr_image image{w,
                                   h,
                                   data,
                                   mul(mul(static_cast<size_t>(w), h), 3),
                                   mul(static_cast<size_t>(w), 3),
                                   abort_operation,
                                   &value};
                value.detect(image, options, *result, decoded, roboflow,
                             classes);
              });
        } else {
          rfdetr_image image{static_cast<int>(input->width),
                             static_cast<int>(input->height),
                             static_cast<const uint8_t *>(input->data),
                             input->bytes,
                             input->stride,
                             abort_operation,
                             &value};
          value.detect(image, options, *result, 0, roboflow, classes);
        }
      });
  if (status == AILO_OK)
    *out = result.release();
  return status;
}
AILO_PUBLIC ailo_status ailo_vision_rfdetr_detect(
    ailo_vision_rfdetr *self, const ailo_vision_image *input,
    const ailo_vision_rfdetr_options *parameters,
    ailo_vision_rfdetr_result **out, ailo_error *error) {
  return detect_impl(self, input, parameters, out, error, false);
}
ailo_status ailo::vision::roboflow_detect(
    ailo_vision_rfdetr *self, const ailo_vision_image *input,
    const ailo_vision_rfdetr_options *parameters,
    ailo_vision_rfdetr_result **out, ailo_error *error,
    const std::vector<std::string> *classes,
    const std::function<bool()> *cancelled) {
  return detect_impl(self, input, parameters, out, error, true, classes,
                     cancelled);
}
ailo_status
ailo::vision::roboflow_load(ailo_vision_rfdetr *self, ailo_error *error,
                            const std::function<bool()> &cancelled) {
  return operation(self, error, ailo::client::log_phase::load,
                   [&](auto &value) {
                     parent_cancellation parent(value, &cancelled);
                     value.checkpoint();
                     value.load();
                     value.checkpoint();
                   });
}
ailo_status ailo::vision::limits(ailo_vision_rfdetr *self, image_limits &out,
                                 ailo_error *error) {
  return operation(
      self, error, ailo::client::log_phase::metadata, [&](auto &value) {
        out = {value.config.max_encoded_bytes, value.config.max_image_pixels,
               value.config.max_decoded_bytes};
      });
}
AILO_PUBLIC ailo_status ailo_vision_rfdetr_capabilities(
    ailo_vision_rfdetr *self, char **out, ailo_error *error) {
  return snapshot(
      self, out, error, ailo::client::log_phase::metadata, [&](auto &value) {
        ailo::client::bounded_json json;
        json.object();
        json.key("engine");
        json.string("rfdetr");
        json.key("loaded");
        json.boolean(bool(value.loaded));
        json.key("detection");
        json.boolean(true);
        json.key("instance_segmentation");
        if (value.loaded)
          json.boolean(value.loaded->model->config.has_segmentation_head);
        else
          json.null();
        json.key("variant");
        if (value.loaded)
          json.string(value.loaded->model->config.variant);
        else
          json.null();
        json.key("num_classes");
        if (value.loaded)
          json.number(value.loaded->model->config.num_classes);
        else
          json.null();
        json.key("requested_backend");
        json.string(backend_name(value.config.backend));
        json.key("requested_device");
        json.nullable(value.device);
        json.key("actual_backend");
        if (value.loaded)
          json.string(value.loaded->backend.gpu ? "vulkan" : "cpu");
        else
          json.null();
        json.key("actual_device");
        if (value.loaded)
          json.string(value.loaded->device.empty() ? "cpu"
                                                   : value.loaded->device);
        else
          json.null();
        json.key("precision");
        if (value.loaded)
          json.string(value.loaded->precision);
        else
          json.null();
        // Qualification is evidence for pinned model/device cases, not a
        // universal runtime property of every GGUF. Report placement and the
        // observed schedule instead of a hard-coded qualification flag.
        json.key("cpu_fallback_operations");
        json.array();
        if (value.loaded && value.loaded->backend.gpu) {
          for (const auto &name : value.loaded->backend.cpu_fallback_ops)
            json.string(name);
          json.string("top_k");
          json.string("postprocessing");
        }
        json.end_array();
        json.key("last_graph_schedule");
        if (!value.loaded || (!value.loaded->backend.gpu_nodes &&
                              !value.loaded->backend.cpu_nodes))
          json.null();
        else {
          const auto &backend = value.loaded->backend;
          json.object();
          json.key("gpu_operations");
          json.number(backend.gpu_nodes);
          json.key("cpu_operations");
          json.number(backend.cpu_nodes);
          json.key("scheduled_host_to_device_bytes");
          json.string(std::to_string(backend.host_to_device_bytes));
          json.key("scheduled_device_to_host_bytes");
          json.string(std::to_string(backend.device_to_host_bytes));
          json.end_object();
        }
        json.key("working_memory_limit_bytes");
        json.string(std::to_string(value.working_limit));
        json.key("native_peak_admitted_bytes");
        if (value.loaded)
          json.string(std::to_string(value.loaded->backend.peak_bytes));
        else
          json.null();
        json.key("max_result_bytes");
        json.number(value.config.max_result_bytes);
        json.end_object();
        value.checkpoint();
        return json.finish();
      });
}
AILO_PUBLIC ailo_status ailo_vision_rfdetr_devices(ailo_vision_rfdetr *self,
                                                   char **out,
                                                   ailo_error *error) {
  return snapshot(self, out, error, ailo::client::log_phase::devices,
                  [&](auto &value) {
                    value.backend_init();
                    value.checkpoint();
                    return ailo::client::devices();
                  });
}
AILO_PUBLIC void ailo_vision_rfdetr_cancel(ailo_vision_rfdetr *self) {
  if (self)
    static_cast<rfdetr_state *>(self->state)->cancel_epoch.fetch_add(1);
}
AILO_PUBLIC void ailo_vision_rfdetr_destroy(ailo_vision_rfdetr *self) {
  if (self)
    delete static_cast<rfdetr_state *>(self->state);
}
AILO_PUBLIC void
ailo_vision_rfdetr_result_free(ailo_vision_rfdetr_result *result) {
  delete static_cast<result_owner *>(result);
}
