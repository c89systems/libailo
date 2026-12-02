/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/vision_yolo26.h"
#include "worker_stack.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {
void require(bool ok, const char *what) {
  if (!ok)
    throw std::runtime_error(what);
}
void checked(ailo_status status, const ailo_error &error) {
  if (status != AILO_OK)
    throw std::runtime_error(std::string(ailo_status_name(status)) + ": " +
                             error.message);
}
using context =
    std::unique_ptr<ailo_vision_yolo26, decltype(&ailo_vision_yolo26_destroy)>;
using result = std::unique_ptr<ailo_vision_yolo26_result,
                               decltype(&ailo_vision_yolo26_result_free)>;
context create(const ailo_vision_yolo26_config &cfg) {
  ailo_vision_yolo26 *raw = nullptr;
  ailo_error error{};
  checked(ailo_vision_yolo26_create(&cfg, &raw, &error), error);
  return context(raw, ailo_vision_yolo26_destroy);
}
void lifecycle(const char *invalid_model) {
  std::ofstream(invalid_model, std::ios::binary) << "invalid .mnn fixture";
  struct callback_check {
    ailo_vision_yolo26 *shell = nullptr;
    unsigned calls = 0;
    bool busy = true;
  } check;
  ailo_vision_yolo26_config cfg{};
  cfg.source.local_path = invalid_model;
  cfg.source.user_data = &check;
  cfg.source.progress = [](void *user, unsigned, unsigned, ailo_u64, ailo_u64) {
    auto &attempt = *static_cast<callback_check *>(user);
    ailo_vision_yolo26_info info{};
    ailo_error error{};
    ++attempt.calls;
    attempt.busy &=
        attempt.shell->info(attempt.shell, &info, &error) == AILO_BUSY;
    return 1;
  };
  cfg.lazy = 1;
  cfg.max_model_bytes = 4;
  auto handle = create(cfg);
  ailo_error error{};
  ailo_vision_yolo26_info info{};
  check.shell = handle.get();
  checked(ailo_vision_yolo26_get_info(handle.get(), &info, &error), error);
  require(!info.loaded && !info.input_width, "Lazy info must omit model facts");
  handle->cancel(handle.get());
  require(handle->load(handle.get(), &error) == AILO_OUT_OF_RANGE,
          "Bound the model before loading. Idle cancel does not poison load.");
  cfg.max_model_bytes = 0;
  handle = create(cfg);
  check.shell = handle.get();
  require(ailo_vision_yolo26_load(handle.get(), &error) == AILO_MODEL_FAILED,
          "Invalid MNN graph must fail cleanly");
  ailo_vision_yolo26_result *output = nullptr;
  const ailo_vision_image too_short{"xx", 2, AILO_VISION_IMAGE_RGB8, 1, 1, 3};
  require(handle->detect(handle.get(), &too_short, nullptr, &output, &error) ==
                  AILO_INVALID_ARGUMENT &&
              !output,
          "Invalid RGB extent must fail before model loading");
  checked(handle->unload(handle.get(), &error), error);
  checked(handle->info(handle.get(), &info, &error), error);
  require(!info.loaded, "Failed model load cannot publish a session");
  require(check.calls && check.busy,
          "YOLO26 must reject progress callback reentry");
  require(std::remove(invalid_model) == 0, "Remove owned test fixture");
}
double iou(const ailo_vision_detection &a, const ailo_vision_detection &b) {
  const double w = std::max(0.f, std::min(a.x2, b.x2) - std::max(a.x1, b.x1));
  const double h = std::max(0.f, std::min(a.y2, b.y2) - std::max(a.y1, b.y1));
  const double intersection = w * h;
  return intersection / ((a.x2 - a.x1) * (a.y2 - a.y1) +
                         (b.x2 - b.x1) * (b.y2 - b.y1) - intersection);
}
std::vector<ailo_vision_detection> reference(const char *path) {
  std::ifstream file(path, std::ios::binary);
  std::vector<ailo_vision_detection> expected;
  // The qualification JPEG is 720x1280. Ultralytics letterboxes it to
  // 640x640 with 140 horizontal padding pixels and a 0.5 resize scale.
  for (size_t i = 0; i < 300; ++i) {
    float row[6];
    require(bool(file.read(reinterpret_cast<char *>(row), sizeof(row))),
            "ONNX reference rows");
    if (row[4] <= .35f)
      continue;
    expected.push_back({static_cast<ailo_u32>(row[5]), nullptr, row[4],
                        std::clamp((row[0] - 140) * 2, 0.f, 720.f),
                        std::clamp(row[1] * 2, 0.f, 1280.f),
                        std::clamp((row[2] - 140) * 2, 0.f, 720.f),
                        std::clamp(row[3] * 2, 0.f, 1280.f), nullptr, 0, 0, 0});
  }
  require(!expected.empty() && file.peek() == EOF, "ONNX reference extent");
  return expected;
}
void compare(const ailo_vision_yolo26_result &out,
             const std::vector<ailo_vision_detection> &expected) {
  std::printf("image=%zux%zu detections=%zu reference=%zu\n", out.width,
              out.height, out.count, expected.size());
  for (size_t i = 0; i < out.count; ++i) {
    const auto &d = out.detections[i];
    std::printf("actual class=%u score=%.6f corners=%.2f,%.2f,%.2f,%.2f\n",
                d.class_id, d.confidence, d.x1, d.y1, d.x2, d.y2);
  }
  require(out.width == 720 && out.height == 1280 &&
              out.count == expected.size(),
          "Image size and detection count must match the reference");
  float score = 1;
  for (size_t i = 0; i < out.count; ++i) {
    const auto &d = out.detections[i];
    require(d.confidence <= score && d.class_name && *d.class_name && !d.mask,
            "Detection score order or output ownership");
    score = d.confidence;
  }
  for (const auto &ref : expected) {
    double best = 0;
    float delta = 1;
    const char *name = "";
    for (size_t i = 0; i < out.count; ++i) {
      const auto &d = out.detections[i];
      if (d.class_id != ref.class_id)
        continue;
      const auto overlap = iou(d, ref);
      if (overlap > best) {
        best = overlap;
        delta = std::fabs(d.confidence - ref.confidence);
        name = d.class_name;
      }
    }
    std::printf("class=%u %s box_iou=%.6f confidence_error=%.6f\n",
                ref.class_id, name, best, delta);
    require(best >= .98 && delta <= .01f,
            "YOLO26 detection differs from ONNX reference");
  }
}
void inference(const char *model, const char *image_path,
               const char *expected_path, ailo_backend_policy backend,
               int repetitions) {
  std::ifstream encoded(image_path, std::ios::binary);
  const std::vector<unsigned char> bytes{
      std::istreambuf_iterator<char>(encoded), {}};
  const ailo_vision_image image{
      bytes.data(), bytes.size(), AILO_VISION_IMAGE_ENCODED, 0, 0, 0};
  const auto expected = reference(expected_path);
  const auto start = std::chrono::steady_clock::now();
  ailo_vision_yolo26_config cfg{};
  cfg.source.local_path = model;
  cfg.backend = backend;
  cfg.threads = 2;
  auto handle = create(cfg);
  const auto loaded = std::chrono::steady_clock::now();
  ailo_error error{};
  ailo_vision_yolo26_info info{};
  checked(ailo_vision_yolo26_get_info(handle.get(), &info, &error), error);
  require(info.loaded && info.actual_backend == backend &&
              info.input_width == 640 && info.input_height == 640 &&
              info.class_count == 80,
          "Model geometry and requested placement");
  ailo_vision_yolo26_options options{};
  ailo_vision_yolo26_options_init(&options);
  options.score_threshold = .35f;
  const auto detect = [&](const ailo_vision_yolo26_options &opt) {
    ailo_vision_yolo26_result *raw = nullptr;
    checked(ailo_vision_yolo26_detect(handle.get(), &image, &opt, &raw, &error),
            error);
    return result(raw, ailo_vision_yolo26_result_free);
  };
  std::vector<double> ms;
  result last(nullptr, ailo_vision_yolo26_result_free);
  for (int i = 0; i < repetitions; ++i) {
    const auto begin = std::chrono::steady_clock::now();
    last = detect(options);
    ms.push_back(std::chrono::duration<double, std::milli>(
                     std::chrono::steady_clock::now() - begin)
                     .count());
    compare(*last, expected);
  }
  const auto first = ms.front();
  std::sort(ms.begin() + 1, ms.end());
  struct rusage usage{};
  require(!getrusage(RUSAGE_SELF, &usage), "Peak RSS");
  std::printf("backend=%s load_ms=%.2f first_ms=%.2f warm_median_ms=%.2f "
              "peak_rss_kib=%ld runtime_mib=%.2f\n",
              backend == AILO_BACKEND_CPU ? "cpu" : "vulkan",
              std::chrono::duration<double, std::milli>(loaded - start).count(),
              first, ms[1 + (ms.size() - 1) / 2], usage.ru_maxrss,
              info.runtime_memory_mib);
  const ailo_u32 dog = 16;
  options.class_ids = &dog;
  options.class_count = 1;
  options.max_results = 1;
  auto filtered = detect(options);
  require(filtered->count == 1 && filtered->detections[0].class_id == dog &&
              std::string(filtered->detections[0].class_name) == "dog",
          "Class-name metadata, allowlist, and limit");
  checked(ailo_vision_yolo26_unload(handle.get(), &error), error);
  checked(ailo_vision_yolo26_get_info(handle.get(), &info, &error), error);
  require(!info.loaded && !info.class_count, "Unloaded session snapshot");
  auto *owner = handle.release();
  owner->destroy(owner);
  require(std::string(filtered->detections[0].class_name) == "dog",
          "Result must survive model unload and destruction");
  auto *owned = filtered.release();
  owned->free(owned);
}
} // namespace
int main(int argc, char **argv) {
  try {
    ailo_test::on_small_worker([&] {
      if (argc == 2)
        lifecycle(argv[1]);
      else if (argc == 5 || argc == 6) {
        const auto backend = std::string(argv[4]) == "vulkan"
                                 ? AILO_BACKEND_VULKAN
                                 : AILO_BACKEND_CPU;
        const int repetitions = argc == 6 ? std::stoi(argv[5]) : 2;
        require(repetitions >= 2, "At least two inference runs are required");
        inference(argv[1], argv[2], argv[3], backend, repetitions);
      } else
        throw std::runtime_error("Expected invalid fixture path or "
                                 "model/image/reference/backend inputs");
    });
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
