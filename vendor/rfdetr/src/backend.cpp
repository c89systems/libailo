/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/backend.cpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: explicit selected backend, bounded graph buffers
 * and cancellation. Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#include "backend.hpp"
#include <algorithm>
#include <array>
#include <unordered_set>
namespace rfdetr {
namespace {
struct graph_inputs {
    struct entry { ggml_tensor* node; std::array<ggml_tensor*, GGML_MAX_SRC> src; };
    std::vector<entry> entries;
    bool allocated = false;
    explicit graph_inputs(ggml_cgraph* graph) {
        entries.reserve(ggml_graph_n_nodes(graph));
        for (int i = 0; i < ggml_graph_n_nodes(graph); ++i) {
            auto* node = ggml_graph_node(graph, i);
            entry saved{node, {}};
            std::copy_n(node->src, GGML_MAX_SRC, saved.src.begin());
            entries.push_back(saved);
        }
    }
    void restore() noexcept {
        for (const auto& saved : entries) std::copy(saved.src.begin(), saved.src.end(), saved.node->src);
    }
    ~graph_inputs() { if (!allocated) restore(); }
};
bool computes(const ggml_tensor* node) {
    return node->op != GGML_OP_NONE && node->op != GGML_OP_RESHAPE &&
        node->op != GGML_OP_VIEW && node->op != GGML_OP_PERMUTE && node->op != GGML_OP_TRANSPOSE;
}
bool aborted(void* p) {
    auto& ctx = *static_cast<BackendCtx*>(p);
    return ctx.cancelled && ctx.cancelled(ctx.cancel_user);
}
bool admit(BackendCtx& ctx, size_t a, size_t b) {
    size_t total = ctx.fixed_bytes;
    for (size_t bytes : {ctx.temporary_bytes, a, b}) {
        if (total > ctx.memory_limit || bytes > ctx.memory_limit - total) {
            ctx.failure = RFDETR_ERR_RESOURCE_LIMIT;
            return false;
        }
        total += bytes;
    }
    ctx.peak_bytes = std::max(ctx.peak_bytes, total);
    return true;
}
}
size_t backend_ctx_metadata_bytes(bool gpu) {
    // The pinned GGML scheduler reserves up to 30 split inputs and two tensor
    // descriptors per input for every graph node, even with parallel=false.
    // Reserve 64 descriptors plus 8 KiB/node for its maps, split arrays, graph
    // copies and our source-edge snapshots. The two CPU allocators need only
    // their planning tables. Recheck these bounds when updating the GGML pin;
    // backend/driver-private allocations are outside this managed-memory cap.
    return gpu ? graph_capacity * (64 * ggml_tensor_overhead() + 8192) +
                     ggml_graph_overhead_custom(graph_capacity, false)
               : graph_capacity * 1024;
}
ggml_backend_t init_backend(int threads, rfdetr_status* status) {
    auto* cpu = ggml_backend_cpu_init();
    if (cpu && threads > 0) ggml_backend_cpu_set_n_threads(cpu, threads);
    if (status) *status = cpu ? RFDETR_OK : RFDETR_ERR_OUT_OF_MEMORY;
    return cpu;
}
void free_backend(ggml_backend_t backend) { if (backend) ggml_backend_free(backend); }
bool is_cpu(ggml_backend_t backend) { return backend && ggml_backend_is_cpu(backend); }
BackendCtx init_backend_ctx(int threads, rfdetr_status* status, ggml_backend_dev_t device) {
    BackendCtx ctx;
    ctx.n_threads = threads > 0 ? threads : 1;
    ctx.cpu = init_backend(ctx.n_threads, status);
    if (!ctx.cpu) return ctx;
    auto params = ggml_threadpool_params_default(ctx.n_threads);
    ctx.threadpool = ggml_threadpool_new(&params);
    if (!ctx.threadpool) { free_backend_ctx(ctx); if (status) *status = RFDETR_ERR_OUT_OF_MEMORY; return ctx; }
    ggml_backend_cpu_set_threadpool(ctx.cpu, ctx.threadpool);
    if (device) {
        ctx.gpu = ggml_backend_dev_init(device, nullptr);
        if (ctx.gpu) {
            ggml_backend_t backends[] = {ctx.gpu, ctx.cpu};
            ggml_backend_buffer_type_t bufts[] = {ggml_backend_get_default_buffer_type(ctx.gpu),
                                                  ggml_backend_get_default_buffer_type(ctx.cpu)};
            ctx.sched = ggml_backend_sched_new(backends, bufts, 2, graph_capacity, false, true);
        }
        // A selected device is a placement commitment, never a CPU retry.
        if (!ctx.gpu || !ctx.sched) {
            free_backend_ctx(ctx);
            if (status) *status = RFDETR_ERR_INFERENCE;
            return ctx;
        }
    }
    if (status) *status = RFDETR_OK;
    return ctx;
}
void free_backend_ctx(BackendCtx& ctx) {
    if (ctx.galloc_a) ggml_gallocr_free(ctx.galloc_a);
    if (ctx.galloc_b) ggml_gallocr_free(ctx.galloc_b);
    if (ctx.sched) ggml_backend_sched_free(ctx.sched);
    free_backend(ctx.gpu);
    free_backend(ctx.cpu);
    if (ctx.threadpool) ggml_threadpool_free(ctx.threadpool);
    ctx = BackendCtx{};
}
ggml_backend_buffer_type_t backend_ctx_weight_buft(const BackendCtx& ctx) {
    return ggml_backend_get_default_buffer_type(ctx.gpu ? ctx.gpu : ctx.cpu);
}
bool backend_ctx_graph_alloc(BackendCtx& ctx, ggml_cgraph* graph, int which) {
    if (aborted(&ctx)) { ctx.failure = RFDETR_ERR_CANCELLED; return false; }
    if (ctx.sched) {
        ggml_backend_sched_reset(ctx.sched);
        graph_inputs inputs(graph);
        size_t measured[2] = {0, 0};
        ggml_backend_sched_reserve_size(ctx.sched, graph, measured);
        // Splitting a measure graph rewires cross-backend inputs into the
        // scheduler's temporary metadata arena. That arena is replaced by
        // the next split. Never feed those temporary copies into reserve or
        // alloc: restore original edges between every sizing/allocation pass.
        inputs.restore();
        ggml_backend_sched_reset(ctx.sched);
        if (!admit(ctx, std::max(measured[0], ctx.graph_bytes[0]),
                       std::max(measured[1], ctx.graph_bytes[1]))) return false;
        // Measuring installs an allocation plan without creating its buffers.
        // Reserve explicitly: alloc_graph may otherwise reuse that empty plan.
        const bool reserved = ggml_backend_sched_reserve(ctx.sched, graph);
        inputs.restore();
        if (!reserved || !ggml_backend_sched_alloc_graph(ctx.sched, graph)) {
            ctx.failure = RFDETR_ERR_OUT_OF_MEMORY; return false;
        }
        inputs.allocated = true; // Compute needs the final split's copies.
        ctx.graph_bytes[0] = ggml_backend_sched_get_buffer_size(ctx.sched, ctx.gpu);
        ctx.graph_bytes[1] = ggml_backend_sched_get_buffer_size(ctx.sched, ctx.cpu);
        std::unordered_set<ggml_tensor*> to_host, to_device;
        for (const auto& saved : inputs.entries) {
            auto* node = saved.node;
            if (!computes(node)) continue;
            const auto destination = ggml_backend_sched_get_tensor_backend(ctx.sched, node);
            if (destination == ctx.gpu) ++ctx.gpu_nodes;
            else if (destination == ctx.cpu) {
                ++ctx.cpu_nodes;
                const std::string name = std::string("ggml:") + ggml_op_name(node->op);
                if (std::find(ctx.cpu_fallback_ops.begin(), ctx.cpu_fallback_ops.end(), name) == ctx.cpu_fallback_ops.end())
                    ctx.cpu_fallback_ops.push_back(name);
            }
            for (size_t j = 0; j < saved.src.size(); ++j) {
                auto* source = saved.src[j];
                if (!source || source == node->src[j]) continue;
                const auto origin = ggml_backend_sched_get_tensor_backend(ctx.sched, source);
                if (origin == ctx.gpu && destination == ctx.cpu && to_host.insert(source).second)
                    ctx.device_to_host_bytes += ggml_nbytes(source);
                if (origin == ctx.cpu && destination == ctx.gpu && to_device.insert(source).second)
                    ctx.host_to_device_bytes += ggml_nbytes(source);
            }
        }
        return true;
    }
    auto& allocator = which == 0 ? ctx.galloc_a : ctx.galloc_b;
    if (!allocator) allocator = ggml_gallocr_new(ggml_backend_get_default_buffer_type(ctx.cpu));
    if (!allocator) { ctx.failure = RFDETR_ERR_OUT_OF_MEMORY; return false; }
    size_t measured = 0;
    ggml_gallocr_reserve_n_size(allocator, graph, nullptr, nullptr, &measured);
    if (!admit(ctx, which == 0 ? std::max(measured, ctx.graph_bytes[0]) : ctx.graph_bytes[0],
                   which == 1 ? std::max(measured, ctx.graph_bytes[1]) : ctx.graph_bytes[1])) return false;
    if (!ggml_gallocr_reserve(allocator, graph) || !ggml_gallocr_alloc_graph(allocator, graph)) {
        ctx.failure = RFDETR_ERR_OUT_OF_MEMORY; return false;
    }
    ctx.graph_bytes[which] = ggml_gallocr_get_buffer_size(allocator, 0);
    for (int i = 0; i < ggml_graph_n_nodes(graph); ++i)
        if (computes(ggml_graph_node(graph, i))) ++ctx.cpu_nodes;
    return true;
}
int backend_ctx_graph_compute(BackendCtx& ctx, ggml_cgraph* graph, int) {
    if (aborted(&ctx)) { ctx.failure = RFDETR_ERR_CANCELLED; return GGML_STATUS_ABORTED; }
    // Backends are movable during construction; install this pointer only once
    // the owning context has its final address, immediately before execution.
    ggml_backend_cpu_set_abort_callback(ctx.cpu, aborted, &ctx);
    const auto status = ctx.sched ? ggml_backend_sched_graph_compute(ctx.sched, graph)
                                 : ggml_backend_graph_compute(ctx.cpu, graph);
    if (ctx.sched) ggml_backend_sched_synchronize(ctx.sched);
    else ggml_backend_synchronize(ctx.cpu);
    if (status != GGML_STATUS_SUCCESS) ctx.failure = aborted(&ctx) ? RFDETR_ERR_CANCELLED : RFDETR_ERR_INFERENCE;
    if (aborted(&ctx)) { ctx.failure = RFDETR_ERR_CANCELLED; return GGML_STATUS_ABORTED; }
    return status;
}
}
