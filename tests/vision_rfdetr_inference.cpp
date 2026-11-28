#include "ailo/vision_rfdetr.h"
#include "backend.hpp"
#include "image_io.hpp"
#include "model_loader.hpp"
#include "rfdetr_model.hpp"
#include "worker_stack.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <sys/resource.h>
#include <vector>

namespace {
void require(bool condition, const std::string &message) {
  if (!condition)
    throw std::runtime_error(message);
}
void ok(ailo_status status, const ailo_error &error) {
  require(status == AILO_OK,
          std::string(ailo_status_name(status)) + ": " + error.message);
}
std::vector<unsigned char> read(const std::filesystem::path &path) {
  std::ifstream stream(path, std::ios::binary);
  require(bool(stream), "Missing reference input: " + path.string());
  return {std::istreambuf_iterator<char>(stream), {}};
}
bool compare(const std::vector<float> &actual,
             const std::filesystem::path &path, float tolerance,
             bool probabilities = false) {
  const auto bytes = read(path);
  require(bytes.size() == actual.size() * sizeof(float),
          "Reference extent: " + path.string());
  std::vector<float> expected(actual.size());
  std::memcpy(expected.data(), bytes.data(), bytes.size());
  float largest = 0;
  double squares = 0;
  for (size_t i = 0; i < actual.size(); ++i) {
    require(std::isfinite(actual[i]) && std::isfinite(expected[i]),
            "Nonfinite model output");
    const auto sigmoid = [](float value) {
      const float z = std::exp(-std::fabs(value));
      return value >= 0 ? 1.f / (1.f + z) : z / (1.f + z);
    };
    const float error =
        probabilities ? std::fabs(sigmoid(actual[i]) - sigmoid(expected[i]))
                      : std::fabs(actual[i] - expected[i]);
    largest = std::max(largest, error);
    squares += double(error) * error;
  }
  std::printf("%s %s max_abs=%.8g rms=%.8g limit=%.8g\n",
              path.filename().c_str(), probabilities ? "probabilities" : "raw",
              largest, std::sqrt(squares / std::max(size_t(1), actual.size())),
              tolerance);
  std::fflush(stdout);
  return largest <= tolerance;
}
float iou(const ailo_vision_detection &a, const ailo_vision_detection &b) {
  const float intersection =
      std::max(0.f, std::min(a.x2, b.x2) - std::max(a.x1, b.x1)) *
      std::max(0.f, std::min(a.y2, b.y2) - std::max(a.y1, b.y1));
  const float total = (a.x2 - a.x1) * (a.y2 - a.y1) +
                      (b.x2 - b.x1) * (b.y2 - b.y1) - intersection;
  return total > 0 ? intersection / total : 0;
}
void exercise(const char *model_path, const char *root_path, bool vulkan,
              bool half) {
  const std::filesystem::path root(root_path);
  std::ifstream reference(root / "reference.txt");
  size_t width = 0, height = 0, queries = 0, classes = 0, mw = 0, mh = 0,
         count = 0;
  require(bool(reference >> width >> height >> queries >> classes >> mw >> mh >>
               count),
          "Reference header");
  const auto rgb = read(root / "source.rgb");
  require(width && height && rgb.size() == width * height * 3,
          "RGB reference size");
  // Freeze tolerances before inspecting the model's numerical results.
  const float score_tolerance = half ? .005f : .001f;
  const float box_iou = half ? .98f : .99f;
  const float mask_iou = half ? .97f : .98f;
  const auto begin = std::chrono::steady_clock::now();
  ailo_vision_rfdetr_config config{};
  config.source.local_path = model_path;
  config.backend = vulkan ? AILO_BACKEND_VULKAN : AILO_BACKEND_CPU;
  config.threads = 2;
  ailo_error error{};
  ailo_vision_rfdetr *raw_context = nullptr;
  ok(ailo_vision_rfdetr_create(&config, &raw_context, &error), error);
  std::unique_ptr<ailo_vision_rfdetr, decltype(&ailo_vision_rfdetr_destroy)>
      context(raw_context, ailo_vision_rfdetr_destroy);
  const auto loaded_at = std::chrono::steady_clock::now();
  ailo_vision_image image{rgb.data(), rgb.size(), AILO_VISION_IMAGE_RGB8,
                          width,      height,     width * 3};
  ailo_vision_rfdetr_options options{};
  ailo_vision_rfdetr_options_init(&options);
  options.masks = mw != 0;
  ailo_vision_rfdetr_result *raw_result = nullptr;
  ok(ailo_vision_rfdetr_detect(context.get(), &image, &options, &raw_result,
                               &error),
     error);
  const auto first_at = std::chrono::steady_clock::now();
  std::unique_ptr<ailo_vision_rfdetr_result,
                  decltype(&ailo_vision_rfdetr_result_free)>
      result(raw_result, ailo_vision_rfdetr_result_free);
  require(result->width == width && result->height == height,
          "Original image dimensions");
  std::printf("public detections=%zu reference=%zu\n", result->count, count);
  std::fflush(stdout);
  require(count && result->count == count, "Public detection count");
  const auto expected_masks =
      mw ? read(root / "selected.masks") : std::vector<unsigned char>{};
  require(!mw || expected_masks.size() == count * width * height,
          "Reference mask extent");
  std::vector<bool> used(result->count, false);
  bool matched = true;
  for (size_t i = 0; i < count; ++i) {
    ailo_vision_detection expected{};
    std::string name;
    require(bool(reference >> expected.class_id >> expected.confidence >>
                 expected.x1 >> expected.y1 >> expected.x2 >> expected.y2 >>
                 std::quoted(name)),
            "Detection reference row");
    size_t best = result->count;
    float overlap = 0;
    for (size_t j = 0; j < result->count; ++j) {
      const auto &d = result->detections[j];
      if (used[j] || d.class_id != expected.class_id)
        continue;
      const float area = iou(d, expected);
      if (area > overlap) {
        overlap = area;
        best = j;
      }
    }
    require(best < result->count && overlap >= box_iou,
            "Detection class/box IoU");
    used[best] = true;
    const auto &d = result->detections[best];
    std::printf("class=%u name=%s reference_name=%s score=%.9g "
                "reference_score=%.9g box_iou=%.9g\n",
                d.class_id, d.class_name, name.c_str(), d.confidence,
                expected.confidence, overlap);
    matched &= name == d.class_name &&
               std::fabs(d.confidence - expected.confidence) <= score_tolerance;
    if (mw) {
      require(d.mask && d.mask_width == width && d.mask_height == height &&
                  d.mask_stride == width,
              "Mask dimensions");
      size_t intersection = 0, total = 0;
      for (size_t p = 0; p < width * height; ++p) {
        require(d.mask[p] == 0 || d.mask[p] == 255, "Mask values");
        const bool a = d.mask[p] != 0,
                   b = expected_masks[i * width * height + p] != 0;
        intersection += a && b;
        total += a || b;
      }
      const float overlap_mask = total ? float(intersection) / total : 1.f;
      std::printf("class=%u score=%.6g box_iou=%.6g mask_iou=%.6g\n",
                  d.class_id, d.confidence, overlap, overlap_mask);
      require(overlap_mask >= mask_iou, "Mask IoU");
    }
  }
  // A second call must not invalidate a previous result. Exercise the shared
  // encoded decoder with exactly the same RGB pixels as the first call.
  const auto png = read(root / "source.png");
  image = {png.data(), png.size(), AILO_VISION_IMAGE_ENCODED, 0, 0, 0};
  ailo_vision_rfdetr_result *second = nullptr;
  const auto warm_start = std::chrono::steady_clock::now();
  ok(ailo_vision_rfdetr_detect(context.get(), &image, &options, &second,
                               &error),
     error);
  const auto warm_at = std::chrono::steady_clock::now();
  std::unique_ptr<ailo_vision_rfdetr_result,
                  decltype(&ailo_vision_rfdetr_result_free)>
      second_owner(second, ailo_vision_rfdetr_result_free);
  require(second->count == result->count, "Repeated encoded result count");
  for (size_t i = 0; i < result->count; ++i) {
    const auto &a = result->detections[i], &b = second->detections[i];
    require(a.class_id == b.class_id &&
                std::fabs(a.confidence - b.confidence) < 1e-6f && a.x1 == b.x1,
            "Repeatability");
    if (a.mask)
      require(!std::memcmp(a.mask, b.mask, width * height), "Repeated masks");
  }
  char *caps = nullptr;
  ok(ailo_vision_rfdetr_capabilities(context.get(), &caps, &error), error);
  std::unique_ptr<char, decltype(&ailo_string_free)> caps_owner(
      caps, ailo_string_free);
  std::printf("%s\n", caps);
  require(std::strstr(caps, vulkan ? "\"actual_backend\":\"vulkan\""
                                   : "\"actual_backend\":\"cpu\""),
          "Reported placement");
  if (vulkan) {
    const auto *operations = std::strstr(caps, "\"gpu_operations\":");
    require(operations &&
                std::strtoul(operations + std::strlen("\"gpu_operations\":"),
                             nullptr, 10) > 0,
            "Observed GPU operations");
  }
  std::vector<unsigned char> owned_mask;
  if (result->detections[0].mask)
    owned_mask.assign(result->detections[0].mask,
                      result->detections[0].mask + width * height);
  ok(ailo_vision_rfdetr_unload(context.get(), &error), error);
  char *unloaded = nullptr;
  ok(ailo_vision_rfdetr_capabilities(context.get(), &unloaded, &error), error);
  const bool released = std::strstr(unloaded, "\"loaded\":false");
  ailo_string_free(unloaded);
  require(released, "Model buffers unloaded");
  ok(ailo_vision_rfdetr_unload(context.get(), &error), error);
  ok(ailo_vision_rfdetr_load(context.get(), &error), error);
  ailo_vision_rfdetr_result *reloaded = nullptr;
  ok(ailo_vision_rfdetr_detect(context.get(), &image, &options, &reloaded,
                               &error),
     error);
  const bool reused = reloaded && reloaded->count == result->count;
  ailo_vision_rfdetr_result_free(reloaded);
  require(reused, "Copied model source survives unload/reload");
  context.reset();
  require(result->detections[0].class_name &&
              std::isfinite(result->detections[0].confidence),
          "Owned result after destroy");
  require(owned_mask.empty() ||
              !std::memcmp(owned_mask.data(), result->detections[0].mask,
                           owned_mask.size()),
          "Owned mask survives unload/reload/destroy");
  second->free(second_owner.release());
  result.reset();
  // Diagnose raw selected-backend parity separately from public matching. Keep
  // the public context's device buffers released before this second model
  // owner.
  rfdetr_status status = RFDETR_OK;
  auto *registry = vulkan ? ggml_backend_reg_by_name("Vulkan") : nullptr;
  require(!vulkan || (registry && ggml_backend_reg_dev_count(registry)),
          "Native Vulkan device");
  auto backend = rfdetr::init_backend_ctx(
      2, &status, vulkan ? ggml_backend_reg_dev_get(registry, 0) : nullptr);
  struct cleanup {
    rfdetr::BackendCtx &ctx;
    ~cleanup() { rfdetr::free_backend_ctx(ctx); }
  } release{backend};
  require(status == RFDETR_OK && bool(backend.gpu) == vulkan,
          "Selected raw backend");
  std::unique_ptr<rfdetr::Model, decltype(&rfdetr::model_free)> native(
      rfdetr::model_load(model_path, &status), rfdetr::model_free);
  require(native && status == RFDETR_OK &&
              rfdetr::model_validate_tensors(*native) == RFDETR_OK,
          "Native model load");
  require(rfdetr::model_realize_weights(
              *native, backend.gpu ? backend.gpu : backend.cpu) == RFDETR_OK,
          "Native weight upload");
  rfdetr_image native_image{int(width), int(height), rgb.data(), rgb.size(),
                            width * 3,  nullptr,     nullptr};
  float *input = nullptr;
  int w = 0, h = 0;
  const auto &c = native->config;
  require(rfdetr_preprocess(&native_image, c.image_size, c.image_size,
                            c.preprocess_mean, c.preprocess_std,
                            c.preprocess_bilinear_no_antialias, &input, &w,
                            &h) == RFDETR_OK,
          "Native preprocess");
  std::unique_ptr<float, decltype(&std::free)> input_owner(input, std::free);
  const bool preprocessing =
      compare({input, input + size_t(w) * h * 3}, root / "input.f32", 3e-5f);
  rfdetr::ForwardDiagnostics diagnostics;
  const auto output = rfdetr::rfdetr_model_forward(*native, input, w, backend,
                                                   mw != 0, &diagnostics);
  require(output.num_queries == int(queries) &&
              output.num_classes == int(classes),
          "Raw output dimensions");
  const bool logits =
      compare(output.class_logits, root / "logits.f32", half ? .03f : .005f);
  const bool boxes =
      compare(output.bbox_cxcywh, root / "boxes.f32", half ? .005f : .002f);
  const bool masks =
      !mw || compare(output.masks, root / "masks.f32", half ? .05f : .02f);
  const bool proposals =
      compare(diagnostics.proposal_logits,
              root / (half ? "proposals-f16.f32" : "proposals.f32"),
              score_tolerance, true);
  const auto proposal_bytes = read(root / "proposal-indices.i32");
  require(proposal_bytes.size() == queries * sizeof(int32_t),
          "Proposal reference extent");
  std::vector<int32_t> expected_indices(queries);
  std::memcpy(expected_indices.data(), proposal_bytes.data(),
              proposal_bytes.size());
  require(diagnostics.proposal_indices.size() == queries,
          "Native proposal extent");
  size_t reordered = 0;
  for (size_t i = 0; i < queries; ++i)
    reordered += expected_indices[i] != diagnostics.proposal_indices[i];
  std::printf("proposal_order_differences=%zu/%zu\n", reordered, queries);
  // Raw decoder rows correspond to top-K ranks, not stable object identities.
  // Either libc rounding or F16 can reorder nearly equal proposal scores.
  // Self-attention couples every decoder row, so even unchanged ranks no
  // longer have identical inputs. In that case gate all encoder probabilities
  // with the original score tolerance and all independently matched public
  // boxes/scores/masks. Do not subtract raw values of different queries.
  const bool decoder = reordered || (logits && boxes && masks);
  // Weight buffers must die while their backend is still live.
  native.reset();
  struct rusage usage{};
  require(!getrusage(RUSAGE_SELF, &usage), "Memory observation");
  const auto elapsed =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - begin)
          .count();
  std::printf("elapsed_s=%.3f peak_rss_kib=%ld\n", elapsed, usage.ru_maxrss);
  const auto millis = [](auto duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
  };
  std::printf("load_ms=%.3f first_rgb_ms=%.3f warm_png_ms=%.3f\n",
              millis(loaded_at - begin), millis(first_at - loaded_at),
              millis(warm_at - warm_start));
  std::ifstream proc("/proc/self/status");
  std::string line;
  bool swap_observed = false;
  while (std::getline(proc, line)) {
    if (line.compare(0, 7, "VmSwap:") == 0) {
      const auto swap_kib = std::strtoul(line.c_str() + 7, nullptr, 10);
      std::printf("swap_kib=%lu\n", swap_kib);
      require(!swap_kib, "Qualification process used swap");
      swap_observed = true;
    }
  }
  require(swap_observed, "Swap observation is required");
  require(usage.ru_maxrss < 16L * 1024 * 1024, "16 GiB qualification budget");
  require(preprocessing && proposals && decoder && matched,
          "Reference numerical tolerance");
}
} // namespace
int main(int argc, char **argv) {
  try {
    require(argc == 5, "Usage: vision_rfdetr_inference MODEL REFERENCE-DIR "
                       "cpu|vulkan f32|f16");
    const bool gpu = std::string(argv[3]) == "vulkan",
               half = std::string(argv[4]) == "f16";
    require(gpu || std::string(argv[3]) == "cpu", "Invalid backend");
    require(half || std::string(argv[4]) == "f32", "Invalid precision");
    ailo_test::on_small_worker([&] { exercise(argv[1], argv[2], gpu, half); });
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
