#include "ailo/vision_rfdetr.h"
#include "gguf.h"
#include "worker_stack.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <mutex>
#include <pslog.h>
#include <stdexcept>
#include <string>
#include <thread>
namespace {
void require(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}
void ok(ailo_status status, const ailo_error &error) {
  require(status == AILO_OK, error.message);
}
struct context_delete {
  void operator()(ailo_vision_rfdetr *p) const {
    ailo_vision_rfdetr_destroy(p);
  }
};
struct result_delete {
  void operator()(ailo_vision_rfdetr_result *p) const {
    ailo_vision_rfdetr_result_free(p);
  }
};
struct logger_delete {
  void operator()(pslog_logger *p) const {
    if (p)
      p->destroy(p);
  }
};
using context_owner = std::unique_ptr<ailo_vision_rfdetr, context_delete>;
using result_owner = std::unique_ptr<ailo_vision_rfdetr_result, result_delete>;
std::string read(const std::filesystem::path &path) {
  std::ifstream f(path, std::ios::binary);
  require(bool(f), "Test input");
  return {std::istreambuf_iterator<char>(f), {}};
}
struct barrier {
  std::mutex mutex;
  std::condition_variable changed;
  unsigned arrived = 0;
  static int progress(void *p, unsigned, unsigned, ailo_u64, ailo_u64 total) {
    if (!total.hi && !total.lo)
      return 1;
    auto &s = *static_cast<barrier *>(p);
    std::unique_lock<std::mutex> lock(s.mutex);
    ++s.arrived;
    s.changed.notify_all();
    return s.changed.wait_for(lock, std::chrono::seconds(5),
                              [&] { return s.arrived == 2; });
  }
};
context_owner make(ailo_vision_rfdetr_config config,
                   pslog_logger *logger = nullptr) {
  ailo_error error{};
  ailo_vision_rfdetr *p = nullptr;
  ok(ailo_vision_rfdetr_create_with_logger(&config, logger, &p, &error), error);
  return context_owner(p);
}
struct file_delete {
  void operator()(FILE *file) const { std::fclose(file); }
};
struct capture {
  std::filesystem::path path;
  std::unique_ptr<FILE, file_delete> file;
  std::unique_ptr<pslog_logger, logger_delete> logger;
  explicit capture(std::filesystem::path name)
      : path(std::move(name)), file(std::fopen(path.c_str(), "w+")) {
    require(bool(file), "Logger file");
    pslog_config config;
    pslog_default_config(&config);
    config.mode = PSLOG_MODE_JSON;
    config.color = PSLOG_COLOR_NEVER;
    config.min_level = PSLOG_LEVEL_TRACE;
    config.output = pslog_output_from_fp(file.get(), 0);
    logger.reset(pslog_new(&config));
    require(bool(logger), "Logger allocation");
  }
  std::string text() {
    require(!std::fflush(file.get()), "Logger flush");
    return read(path);
  }
};
void logging(const std::filesystem::path &root) {
  std::filesystem::create_directories(root);
  const auto first = root / "missing-mean.gguf",
             second = root / "missing-std.gguf";
  for (const auto &path : {first, second}) {
    std::unique_ptr<gguf_context, decltype(&gguf_free)> file(gguf_init_empty(),
                                                             gguf_free);
    require(bool(file), "GGUF metadata");
    auto *g = file.get();
    gguf_set_val_str(g, "rfdetr.format.version", "2");
    gguf_set_val_str(g, "rfdetr.variant", "fixture");
    gguf_set_val_u32(g, "rfdetr.image_size", 16);
    gguf_set_val_u32(g, "rfdetr.patch_size", 4);
    gguf_set_val_u32(g, "rfdetr.num_queries", 2);
    gguf_set_val_u32(g, "rfdetr.group_detr", 1);
    gguf_set_val_u32(g, "rfdetr.num_classes", 2);
    const char *names[] = {"a", "b"};
    gguf_set_arr_str(g, "rfdetr.class_names", names, 2);
    if (path == second) {
      const float mean[] = {0, 0, 0};
      gguf_set_arr_data(g, "rfdetr.preprocess.mean", GGUF_TYPE_FLOAT32, mean,
                        3);
    }
    require(gguf_write_to_file(g, path.c_str(), false), "GGUF fixture write");
  }
  {
    struct callback_check {
      ailo_vision_rfdetr *shell = nullptr;
      unsigned calls = 0;
      bool busy = true;
    } check;
    ailo_vision_rfdetr_config config{};
    config.lazy = 1;
    config.source.local_path = first.c_str();
    config.source.user_data = &check;
    config.source.progress = [](void *user, unsigned, unsigned, ailo_u64,
                                ailo_u64) {
      auto &attempt = *static_cast<callback_check *>(user);
      char *json = nullptr;
      ailo_error error{};
      const auto status =
          attempt.shell->capabilities(attempt.shell, &json, &error);
      ++attempt.calls;
      attempt.busy &= status == AILO_BUSY && !json;
      ailo_string_free(json);
      return 1;
    };
    auto shell = make(config);
    check.shell = shell.get();
    ailo_error error{};
    require(shell->load(shell.get(), &error) == AILO_MODEL_FAILED &&
                check.calls && check.busy,
            "RF-DETR must reject progress callback reentry");
    char *json = nullptr;
    ok(shell->capabilities(shell.get(), &json, &error), error);
    ailo_string_free(json);
  }
  capture a(root / "first.log"), b(root / "second.log");
  barrier start;
  ailo_vision_rfdetr_config config{};
  config.lazy = 1;
  config.backend = AILO_BACKEND_CPU;
  config.source.progress = barrier::progress;
  config.source.user_data = &start;
  config.source.local_path = first.c_str();
  auto ca = make(config, a.logger.get());
  config.source.local_path = second.c_str();
  auto cb = make(config, b.logger.get());
  // The contexts own qualified logger references independently of the parent.
  a.logger.reset();
  b.logger.reset();
  auto fa = std::async(std::launch::async, [&] {
    ailo_error e{};
    return ailo_vision_rfdetr_load(ca.get(), &e);
  });
  auto fb = std::async(std::launch::async, [&] {
    ailo_error e{};
    return ailo_vision_rfdetr_load(cb.get(), &e);
  });
  require(fa.get() == AILO_MODEL_FAILED && fb.get() == AILO_MODEL_FAILED,
          "Concurrent load errors");
  ca.reset();
  cb.reset();
  const auto ta = a.text(), tb = b.text();
  require(ta.find("rfdetr.preprocess.mean") != std::string::npos &&
              ta.find("rfdetr.preprocess.std") == std::string::npos,
          "First logger isolation");
  require(tb.find("rfdetr.preprocess.std") != std::string::npos &&
              tb.find("rfdetr.preprocess.mean") == std::string::npos,
          "Second logger isolation");
  require(ta.find("\"phase\":\"load\"") != std::string::npos &&
              tb.find("\"model_id\":\"rfdetr\"") != std::string::npos,
          "Scoped RF-DETR log fields");
  std::filesystem::remove(first);
  std::filesystem::remove(second);
}
struct call_result {
  ailo_status status = AILO_OK;
  ailo_error error{};
  result_owner result;
};
call_result detect(ailo_vision_rfdetr *context, const ailo_vision_image &image,
                   const ailo_vision_rfdetr_options *options = nullptr) {
  call_result value;
  ailo_vision_rfdetr_result *p = nullptr;
  value.status =
      ailo_vision_rfdetr_detect(context, &image, options, &p, &value.error);
  value.result.reset(p);
  return value;
}
void inference(const std::filesystem::path &root, bool vulkan) {
  const auto model = root / "nano-f16.gguf";
  const auto png = read(root / "nano-reference/source.png");
  ailo_vision_image image{png.data(), png.size(), AILO_VISION_IMAGE_ENCODED,
                          0,          0,          0};
  barrier start;
  ailo_vision_rfdetr_config config{};
  config.source.local_path = model.c_str();
  config.backend = vulkan ? AILO_BACKEND_VULKAN : AILO_BACKEND_CPU;
  config.lazy = 1;
  config.threads = 2;
  config.source.progress = barrier::progress;
  config.source.user_data = &start;
  auto first = make(config), second = make(config);
  auto fa = std::async(std::launch::async,
                       [&] { return detect(first.get(), image); });
  auto fb = std::async(std::launch::async,
                       [&] { return detect(second.get(), image); });
  auto a = fa.get(), b = fb.get();
  ok(a.status, a.error);
  ok(b.status, b.error);
  require(a.result->count == 3 && b.result->count == 3,
          "Independent concurrent inference");
  std::atomic<bool> done{false};
  auto pending = std::async(std::launch::async, [&] {
    // Snapshot polling is itself serialized. A BUSY start must be retried so
    // the poll cannot prevent the inference operation we intend to cancel.
    auto result = detect(first.get(), image);
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (result.status == AILO_BUSY &&
           std::chrono::steady_clock::now() < end) {
      std::this_thread::yield();
      result = detect(first.get(), image);
    }
    done.store(true);
    return result;
  });
  bool busy = false;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(5);
  while (!done.load() && std::chrono::steady_clock::now() < deadline) {
    char *json = nullptr;
    ailo_error e{};
    const auto status = ailo_vision_rfdetr_capabilities(first.get(), &json, &e);
    ailo_string_free(json);
    if (status == AILO_BUSY) {
      busy = true;
      ailo_vision_rfdetr_cancel(first.get());
      break;
    }
    require(status == AILO_OK, "Concurrent snapshot status");
    std::this_thread::sleep_for(std::chrono::microseconds(100));
  }
  auto cancelled = pending.get();
  if (!busy || cancelled.status != AILO_CANCELLED || cancelled.result)
    std::fprintf(stderr, "busy=%d status=%s result=%p\n", busy,
                 ailo_status_name(cancelled.status),
                 static_cast<void *>(cancelled.result.get()));
  require(busy && cancelled.status == AILO_CANCELLED && !cancelled.result,
          "In-flight cancellation leaves no result");
  auto retry = detect(first.get(), image);
  ok(retry.status, retry.error);
  require(retry.result->count == 3, "Reuse after cancellation");
  first.reset();
  second.reset();
  require(std::string(a.result->detections[0].class_name) == "dog" &&
              std::string(b.result->detections[0].class_name) == "dog",
          "Independent owned results after destroy");
  config.source.progress = nullptr;
  config.source.user_data = nullptr;
  config.lazy = 0;
  config.max_working_bytes = ailo_u64_from_ulong(32 * 1024 * 1024);
  ailo_vision_rfdetr *raw = nullptr;
  ailo_error e{};
  require(ailo_vision_rfdetr_create(&config, &raw, &e) == AILO_OUT_OF_RANGE &&
              !raw,
          "Working-memory admission");
  config.max_working_bytes = {};
  if (vulkan) {
    config.max_working_bytes = ailo_u64_from_ulong(256 * 1024 * 1024);
    require(ailo_vision_rfdetr_create(&config, &raw, &e) == AILO_OUT_OF_RANGE &&
                !raw && std::strstr(e.message, "backend bookkeeping"),
            "Scheduler bookkeeping admitted before allocation");
    config.max_working_bytes = {};
  }
  config.lazy = 1;
  config.max_encoded_bytes = 1;
  auto limited = make(config);
  auto rejected = detect(limited.get(), image);
  require(rejected.status == AILO_OUT_OF_RANGE && !rejected.result,
          "Encoded input admission");
  limited.reset();
  config.max_encoded_bytes = 0;
  config.max_image_pixels = 1;
  limited = make(config);
  rejected = detect(limited.get(), image);
  require(rejected.status == AILO_OUT_OF_RANGE && !rejected.result,
          "Decoded-pixel admission");
  limited.reset();
  config.max_image_pixels = 0;
  config.max_result_bytes = 128;
  limited = make(config);
  rejected = detect(limited.get(), image);
  require(rejected.status == AILO_OUT_OF_RANGE && !rejected.result,
          "Whole owned result admission");
  ailo_vision_rfdetr_options options{};
  ailo_vision_rfdetr_options_init(&options);
  options.score_threshold = 1;
  auto empty = detect(limited.get(), image, &options);
  ok(empty.status, empty.error);
  require(empty.result && !empty.result->count,
          "Reuse after result limit failure");
}
} // namespace
int main(int argc, char **argv) {
  try {
    require(argc == 2 || argc == 4,
            "Usage: vision_rfdetr_lifecycle WORK [REFERENCE-ROOT cpu|vulkan]");
    ailo_test::on_small_worker([&] {
      logging(argv[1]);
      if (argc == 4) {
        require(std::string(argv[3]) == "cpu" ||
                    std::string(argv[3]) == "vulkan",
                "Backend argument");
        inference(argv[2], std::string(argv[3]) == "vulkan");
      }
    });
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
