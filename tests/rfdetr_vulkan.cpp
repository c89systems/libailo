#include "ailo/vision_rfdetr.h"
#include "backend.hpp"
#include "worker_stack.hpp"
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>
namespace {
void require(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}
void plus_one(ggml_tensor *dst, const ggml_tensor *src, int ith, int nth,
              void *) {
  auto *out = static_cast<float *>(dst->data);
  const auto *in = static_cast<const float *>(src->data);
  for (int64_t i = ith; i < ggml_nelements(src); i += nth)
    out[i] = in[i] + 1;
}
void exercise() {
  ailo_vision_rfdetr_config config{};
  config.lazy = 1;
  config.source.local_path = "/not-acquired-rfdetr.gguf";
  ailo_error error{};
  ailo_vision_rfdetr *handle = nullptr;
  require(ailo_vision_rfdetr_create(&config, &handle, &error) == AILO_OK,
          error.message);
  std::unique_ptr<ailo_vision_rfdetr, decltype(&ailo_vision_rfdetr_destroy)>
      context(handle, ailo_vision_rfdetr_destroy);
  char *json = nullptr;
  require(ailo_vision_rfdetr_devices(handle, &json, &error) == AILO_OK,
          error.message);
  std::unique_ptr<char, decltype(&ailo_string_free)> devices(json,
                                                             ailo_string_free);
  std::printf("%s\n", json);
  auto *registry = ggml_backend_reg_by_name("Vulkan");
  require(registry && ggml_backend_reg_dev_count(registry),
          "An actual Vulkan device is required");
  rfdetr_status status = RFDETR_OK;
  auto backend = rfdetr::init_backend_ctx(
      2, &status, ggml_backend_reg_dev_get(registry, 0));
  struct cleanup {
    rfdetr::BackendCtx &value;
    ~cleanup() { rfdetr::free_backend_ctx(value); }
  } owner{backend};
  require(status == RFDETR_OK && backend.gpu, "Selected Vulkan backend");
  std::unique_ptr<ggml_context, decltype(&ggml_free)> weights(
      ggml_init({4096, nullptr, true}), ggml_free);
  require(bool(weights), "Weight metadata");
  auto *matrix = ggml_new_tensor_2d(weights.get(), GGML_TYPE_F32, 32, 32);
  std::unique_ptr<ggml_backend_buffer, decltype(&ggml_backend_buffer_free)>
      storage(ggml_backend_alloc_ctx_tensors(weights.get(), backend.gpu),
              ggml_backend_buffer_free);
  require(bool(storage), "GPU weight allocation");
  std::vector<float> diagonal(32 * 32, 0);
  for (size_t i = 0; i < 32; ++i)
    diagonal[i * 32 + i] = 2;
  ggml_backend_tensor_set(matrix, diagonal.data(), 0,
                          diagonal.size() * sizeof(float));
  for (int iteration = 0; iteration < 2; ++iteration) {
    std::unique_ptr<ggml_context, decltype(&ggml_free)> arena(
        ggml_init({128 * 1024, nullptr, true}), ggml_free);
    require(bool(arena), "Graph metadata");
    auto *input = ggml_new_tensor_2d(arena.get(), GGML_TYPE_F32, 32, 1);
    ggml_set_input(input);
    auto *first = ggml_mul_mat(arena.get(), matrix, input);
    auto *middle = ggml_map_custom1(arena.get(), first, plus_one, 2, nullptr);
    auto *output = ggml_mul_mat(arena.get(), matrix, middle);
    ggml_set_output(output);
    auto *graph = ggml_new_graph_custom(arena.get(), 64, false);
    ggml_build_forward_expand(graph, output);
    backend.memory_limit = 1;
    require(!rfdetr::backend_ctx_graph_alloc(backend, graph, iteration) &&
                backend.failure == RFDETR_ERR_RESOURCE_LIMIT,
            "GPU admission rejection");
    require(middle->src[0] == first && output->src[1] == middle,
            "Admission must preserve original graph inputs");
    backend.memory_limit = 16 * 1024 * 1024;
    backend.failure = RFDETR_OK;
    require(rfdetr::backend_ctx_graph_alloc(backend, graph, iteration),
            "Mixed graph allocation");
    require(ggml_backend_sched_get_tensor_backend(backend.sched, first) ==
                    backend.gpu &&
                ggml_backend_sched_get_tensor_backend(backend.sched, middle) ==
                    backend.cpu &&
                ggml_backend_sched_get_tensor_backend(backend.sched, output) ==
                    backend.gpu,
            "GPU / CPU fallback / GPU placement");
    require(backend.gpu_nodes > 0 && backend.cpu_nodes > 0 &&
                backend.host_to_device_bytes >= 32 * sizeof(float) &&
                backend.device_to_host_bytes >= 32 * sizeof(float),
            "Scheduled fallback observations");
    std::vector<float> in(32), out(32);
    for (size_t i = 0; i < in.size(); ++i)
      in[i] = float(i + iteration);
    ggml_backend_tensor_set(input, in.data(), 0, in.size() * sizeof(float));
    require(rfdetr::backend_ctx_graph_compute(backend, graph, iteration) ==
                GGML_STATUS_SUCCESS,
            "Mixed graph compute");
    ggml_backend_tensor_get(output, out.data(), 0, out.size() * sizeof(float));
    for (size_t i = 0; i < out.size(); ++i) {
      if (std::fabs(out[i] - (4 * in[i] + 2)) > 1e-5f) {
        std::fprintf(stderr, "index=%zu actual=%g expected=%g\n", i, out[i],
                     4 * in[i] + 2);
        throw std::runtime_error("Mixed graph arithmetic");
      }
    }
  }
}
} // namespace
int main() {
  try {
    ailo_test::on_small_worker(exercise);
    return 0;
  } catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
