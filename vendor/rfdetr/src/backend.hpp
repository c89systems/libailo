/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/backend.hpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: explicit placement, cancellation and allocation
 * admission. Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#ifndef RFDETR_BACKEND_HPP
#define RFDETR_BACKEND_HPP
#include "rfdetr.h"
#include "ggml-backend.h"
#include "ggml-alloc.h"
#include "ggml-cpu.h"
#include <cstddef>
#include <string>
#include <vector>
namespace rfdetr {
constexpr size_t graph_capacity = 16384;
// Conservative admission reserve for host allocator/scheduler bookkeeping.
size_t backend_ctx_metadata_bytes(bool gpu);
struct BackendCtx {
    ggml_backend_t cpu = nullptr, gpu = nullptr;
    ggml_threadpool_t threadpool = nullptr;
    ggml_gallocr_t galloc_a = nullptr, galloc_b = nullptr;
    ggml_backend_sched_t sched = nullptr;
    int n_threads = 1;
    size_t graph_bytes[2] = {0, 0};
    // The bridge reserves weights, image/preprocess scratch and host outputs.
    // A graph is measured without allocating before it may consume this budget.
    size_t memory_limit = SIZE_MAX, fixed_bytes = 0, temporary_bytes = 0;
    size_t peak_bytes = 0;
    // Observed scheduled operations/copy payloads for the last inference, not
    // physical PCIe traffic (UMA buffers can share the same system memory).
    size_t gpu_nodes = 0, cpu_nodes = 0;
    size_t host_to_device_bytes = 0, device_to_host_bytes = 0;
    bool (*cancelled)(void*) = nullptr;
    void* cancel_user = nullptr;
    rfdetr_status failure = RFDETR_OK;
    std::vector<std::string> cpu_fallback_ops;
};
ggml_backend_t init_backend(int, rfdetr_status*);
void free_backend(ggml_backend_t);
bool is_cpu(ggml_backend_t);
BackendCtx init_backend_ctx(int, rfdetr_status*, ggml_backend_dev_t device = nullptr);
void free_backend_ctx(BackendCtx&);
ggml_backend_buffer_type_t backend_ctx_weight_buft(const BackendCtx&);
bool backend_ctx_graph_alloc(BackendCtx&, ggml_cgraph*, int);
int backend_ctx_graph_compute(BackendCtx&, ggml_cgraph*, int);
}
#endif
