/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/model_loader.cpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: make partial model/file ownership exception-safe.
 * Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#include "model_loader.hpp"
#include "common.hpp"
#include "rfdetr.h"
#include "two_stage.hpp"

#include "ggml.h"
#include "ggml-alloc.h"
#include "ggml-backend.h"
#include "gguf.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <limits>
#include <new>
#include <string>
#include <vector>

namespace rfdetr {

namespace {

const char* kFormatVersion = "2";

bool file_exists(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return f.is_open();
}

template <typename T>
bool get_u32(gguf_context* g, const char* key, T& out) {
    const int64_t kid = gguf_find_key(g, key);
    if (kid < 0 || gguf_get_kv_type(g, kid) != GGUF_TYPE_UINT32) return false;
    out = (T)gguf_get_val_u32(g, kid);
    return true;
}

bool get_str(gguf_context* g, const char* key, std::string& out) {
    const int64_t kid = gguf_find_key(g, key);
    if (kid < 0 || gguf_get_kv_type(g, kid) != GGUF_TYPE_STRING) return false;
    out = gguf_get_val_str(g, kid);
    return true;
}

bool get_f32_array(gguf_context* g, const char* key, float* out, size_t n) {
    const int64_t kid = gguf_find_key(g, key);
    if (kid < 0 || gguf_get_kv_type(g, kid) != GGUF_TYPE_ARRAY ||
        gguf_get_arr_type(g, kid) != GGUF_TYPE_FLOAT32) return false;
    if ((size_t)gguf_get_arr_n(g, kid) != n) return false;
    const float* data = (const float*)gguf_get_arr_data(g, kid);
    std::memcpy(out, data, n * sizeof(float));
    return true;
}

bool get_i32_array(gguf_context* g, const char* key, std::vector<uint32_t>& out) {
    const int64_t kid = gguf_find_key(g, key);
    if (kid < 0 || gguf_get_kv_type(g, kid) != GGUF_TYPE_ARRAY ||
        gguf_get_arr_type(g, kid) != GGUF_TYPE_INT32) return false;
    size_t n = gguf_get_arr_n(g, kid);
    const int32_t* data = (const int32_t*)gguf_get_arr_data(g, kid);
    out.resize(n);
    for (size_t i = 0; i < n; ++i) out[i] = (uint32_t)data[i];
    return true;
}

bool get_str_array(gguf_context* g, const char* key, std::vector<std::string>& out) {
    const int64_t kid = gguf_find_key(g, key);
    if (kid < 0 || gguf_get_kv_type(g, kid) != GGUF_TYPE_ARRAY ||
        gguf_get_arr_type(g, kid) != GGUF_TYPE_STRING) return false;
    size_t n = gguf_get_arr_n(g, kid);
    out.clear();
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        out.emplace_back(gguf_get_arr_str(g, kid, i));
    }
    return true;
}

bool get_bool(gguf_context* g, const char* key, bool& out) {
    const int64_t kid = gguf_find_key(g, key);
    if (kid < 0 || gguf_get_kv_type(g, kid) != GGUF_TYPE_BOOL) return false;
    out = gguf_get_val_bool(g, kid);
    return true;
}

/* Bicubic-resample a (dim, src*src) patch position embedding (row-major
 * patch grid, dim-fastest) onto a (dim, dst*dst) grid. Matches PyTorch's
 * F.interpolate(mode='bicubic', align_corners=False, antialias=True) up
 * to float rounding.
 *
 * IMPORTANT: HF DinoV2's interpolate_pos_encoding uses antialias=True
 * (see modeling_dinov2_with_registers.py). PyTorch's antialias path differs
 * from its non-AA path in several ways even when upsampling (src < dst):
 *
 *  1. The bicubic kernel uses a = -0.5 (Keys, PIL-compatible) instead of the
 *     a = -0.75 used by the non-AA path. See:
 *     https://github.com/pytorch/pytorch/blob/v2.5.1/aten/src/ATen/native/cpu/UpSampleKernel.cpp#L1338
 *     (HelperInterpCubic::aa_filter): "We are using -0.5 for bicubic,
 *     antialiasing=true (compatibility with PIL) and using -0.75 for bicubic,
 *     antialiasing=false (compatibility with Opencv)".
 *
 *  2. Center convention is `scale * (i + 0.5)` (not `scale * (i + 0.5) - 0.5`).
 *     See _compute_indices_min_size_weights_aa at L752 in the same file.
 *
 *  3. Weights are normalized to sum to 1 across the support window.
 *
 *  4. Support window is `2.0 * max(scale, 1.0)`; for upsampling (scale<1)
 *     this is 2.0 and the kernel argument is `(j + xmin - center + 0.5)`
 *     (no inv_scale division).
 *
 *  5. Indices are computed via `xmin = (int)(center - support + 0.5)`,
 *     `xmax = (int)(center + support + 0.5)`, BOTH clamped to [0, src_size].
 *     Out-of-range source pixels do NOT contribute (no per-tap edge clamp).
 *
 * Kernel:
 *   K(x) = ((A+2)|x| - (A+3))|x|^2 + 1                for |x| < 1
 *   K(x) = ((A|x| - 5A)|x| + 8A)|x| - 4A              for 1 <= |x| < 2
 *   K(x) = 0                                          otherwise
 * with A = -0.5 for antialias=True. */
void bicubic_resample_patch_grid(const float* src, int src_side, int dim,
                                 float* dst, int dst_side) {
    constexpr float A = -0.5f;  // antialias=True path uses Keys, not Catmull-Rom
    auto kernel = [](float x) -> float {
        const float ax = std::fabs(x);
        if (ax < 1.0f) {
            return ((A + 2.0f) * ax - (A + 3.0f)) * ax * ax + 1.0f;
        }
        if (ax < 2.0f) {
            return ((A * ax - 5.0f * A) * ax + 8.0f * A) * ax - 4.0f * A;
        }
        return 0.0f;
    };

    /* Precompute per-output-coordinate variable-tap weights for x and y axes.
     * The max possible support count is ceil(2*max(scale,1))*2 + 1, but for
     * upsample (scale<1) the support is 2.0 → at most 4 taps. We size for
     * upsample only here because rfdetr-base always upsamples (37 → 40). */
    auto fill_taps = [&](int dst_n, int src_n,
                         std::vector<float>& w_out, std::vector<int>& idx_out,
                         std::vector<int>& size_out) {
        const float scale_d = (float)src_n / (float)dst_n;
        /* PyTorch's AA path uses `double` internally for indices/weights,
         * but the final cast happens via `static_cast<int64_t>(x + 0.5)`
         * which is equivalent to floor(x + 0.5) for non-negative x — i.e.
         * rounding to nearest. We mimic that. */
        const float invscale = scale_d >= 1.0f ? 1.0f / scale_d : 1.0f;
        const float support  = scale_d >= 1.0f ? 2.0f * scale_d : 2.0f;
        const int   max_taps = (int)std::ceil(support) * 2 + 1;
        w_out.assign((size_t)dst_n * (size_t)max_taps, 0.0f);
        idx_out.assign((size_t)dst_n * (size_t)max_taps, 0);
        size_out.assign(dst_n, 0);
        for (int o = 0; o < dst_n; ++o) {
            const float center = scale_d * ((float)o + 0.5f);
            const int xmin_raw = (int)(center - support + 0.5f);
            const int xmax_raw = (int)(center + support + 0.5f);
            const int xmin = std::max(xmin_raw, 0);
            const int xmax = std::min(xmax_raw, src_n);
            const int xsize_unclipped = xmax - xmin;
            const int xsize = std::min(std::max(xsize_unclipped, 0), max_taps);
            float total = 0.0f;
            for (int j = 0; j < xsize; ++j) {
                const float w = kernel(((float)j + (float)xmin - center + 0.5f) * invscale);
                w_out[(size_t)o * (size_t)max_taps + (size_t)j] = w;
                idx_out[(size_t)o * (size_t)max_taps + (size_t)j] = xmin + j;
                total += w;
            }
            if (total != 0.0f) {
                for (int j = 0; j < xsize; ++j) {
                    w_out[(size_t)o * (size_t)max_taps + (size_t)j] /= total;
                }
            }
            size_out[o] = xsize;
        }
        return max_taps;
    };

    std::vector<float> wx, wy;
    std::vector<int>   ix, iy;
    std::vector<int>   sx, sy;
    const float scale_d = (float)src_side / (float)dst_side;
    const float support_d = scale_d >= 1.0f ? 2.0f * scale_d : 2.0f;
    const int   max_taps = (int)std::ceil(support_d) * 2 + 1;
    fill_taps(dst_side, src_side, wx, ix, sx);
    fill_taps(dst_side, src_side, wy, iy, sy);

    /* For each (oy, ox) output pixel: sum_{ky, kx} wy[ky] * wx[kx] * src[iy[ky], ix[kx], d]
     * for every d. Loop ordering keeps the dim accumulator hot. */
    for (int oy = 0; oy < dst_side; ++oy) {
        for (int ox = 0; ox < dst_side; ++ox) {
            float* dst_row = dst + ((size_t)oy * dst_side + (size_t)ox) * dim;
            for (int d = 0; d < dim; ++d) dst_row[d] = 0.0f;
            const int ny = sy[oy];
            const int nx = sx[ox];
            for (int ky = 0; ky < ny; ++ky) {
                const int sy_i = iy[(size_t)oy * (size_t)max_taps + (size_t)ky];
                const float w_y = wy[(size_t)oy * (size_t)max_taps + (size_t)ky];
                if (w_y == 0.0f) continue;
                for (int kx = 0; kx < nx; ++kx) {
                    const int sx_i = ix[(size_t)ox * (size_t)max_taps + (size_t)kx];
                    const float w_x = wx[(size_t)ox * (size_t)max_taps + (size_t)kx];
                    if (w_x == 0.0f) continue;
                    const float w = w_x * w_y;
                    const float* sp = src + ((size_t)sy_i * src_side + (size_t)sx_i) * dim;
                    for (int d = 0; d < dim; ++d) {
                        dst_row[d] += w * sp[d];
                    }
                }
            }
        }
    }
}

}  // namespace

Model* model_load(const std::string& path, rfdetr_status* out_status) {
    auto set = [&](rfdetr_status s) { if (out_status) *out_status = s; };

    if (!file_exists(path)) {
        rfdetr_logf(RFDETR_LOG_ERROR, "model_load: file not found '%s'", path.c_str());
        set(RFDETR_ERR_FILE_NOT_FOUND);
        return nullptr;
    }

    ggml_context* gctx = nullptr;
    gguf_init_params init_params{ /* no_alloc */ true, /* ctx */ &gctx };
    gguf_context* gguf = gguf_init_from_file(path.c_str(), init_params);
    if (!gguf) {
        rfdetr_logf(RFDETR_LOG_ERROR, "model_load: gguf_init_from_file failed for '%s'", path.c_str());
        set(RFDETR_ERR_MODEL_FORMAT);
        return nullptr;
    }

    // Every failure, including a throwing metadata allocation, has one owner.
    std::unique_ptr<Model, decltype(&model_free)> owned(new (std::nothrow) Model(), model_free);
    if (!owned) {
        gguf_free(gguf);
        if (gctx) ggml_free(gctx);
        set(RFDETR_ERR_OUT_OF_MEMORY);
        return nullptr;
    }
    Model* m = owned.get();
    m->gguf = gguf;
    m->meta = gctx;
    auto fail = [&](rfdetr_status s, const char* msg) -> Model* {
        rfdetr_logf(RFDETR_LOG_ERROR, "model_load: %s", msg);
        set(s);
        return nullptr;
    };

    // Format version
    std::string fmt;
    if (!get_str(gguf, "rfdetr.format.version", fmt) || fmt != kFormatVersion) {
        return fail(RFDETR_ERR_MODEL_FORMAT, "unsupported rfdetr.format.version");
    }

    m->path = path;

    auto& c = m->config;
    if (!get_str(gguf, "rfdetr.variant",     c.variant))     return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.variant missing");
    if (!get_u32(gguf, "rfdetr.image_size",  c.image_size))  return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.image_size missing");
    if (!get_u32(gguf, "rfdetr.patch_size",  c.patch_size))  return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.patch_size missing");
    if (!get_u32(gguf, "rfdetr.num_queries", c.num_queries)) return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.num_queries missing");
    if (!get_u32(gguf, "rfdetr.group_detr",  c.group_detr))  return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.group_detr missing");
    if (!get_u32(gguf, "rfdetr.num_classes", c.num_classes)) return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.num_classes missing");
    if (!get_str_array(gguf, "rfdetr.class_names", c.class_names))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.class_names missing");
    if (c.class_names.size() != c.num_classes)
        return fail(RFDETR_ERR_MODEL_FORMAT, "class_names length != num_classes");

    // These dimensions become graph extents and divisors, not allocation hints.
    if (!c.image_size || c.image_size > 4096 || !c.patch_size || c.patch_size > 64 ||
        c.image_size % c.patch_size || !c.num_queries || c.num_queries > 4096 ||
        !c.num_classes || c.num_classes > 65536)
        return fail(RFDETR_ERR_MODEL_FORMAT, "invalid RF-DETR image/query/class dimensions");

    if (!get_f32_array(gguf, "rfdetr.preprocess.mean", c.preprocess_mean, 3))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.preprocess.mean missing or wrong shape");
    if (!get_f32_array(gguf, "rfdetr.preprocess.std", c.preprocess_std, 3))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.preprocess.std missing or wrong shape");
    for (size_t i = 0; i < 3; ++i)
        if (!std::isfinite(c.preprocess_mean[i]) || !std::isfinite(c.preprocess_std[i]) || c.preprocess_std[i] <= 0)
            return fail(RFDETR_ERR_MODEL_FORMAT, "invalid preprocessing mean/std");

    /* Absent key means legacy: every GGUF converted before this key existed
     * must keep producing exactly the outputs it produced before. */
    std::string resize_mode;
    if (gguf_find_key(gguf, "rfdetr.preprocess.resize_mode") >= 0 &&
        !get_str(gguf, "rfdetr.preprocess.resize_mode", resize_mode))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.preprocess.resize_mode must be a string");
    if (get_str(gguf, "rfdetr.preprocess.resize_mode", resize_mode)) {
        if (resize_mode == "bilinear_no_antialias") {
            c.preprocess_bilinear_no_antialias = true;
        } else if (resize_mode == "legacy_stb") {
            c.preprocess_bilinear_no_antialias = false;
        } else {
            return fail(RFDETR_ERR_MODEL_FORMAT,
                        "unsupported rfdetr.preprocess.resize_mode");
        }
    }

    if (!get_u32(gguf, "rfdetr.backbone.dim",                   c.backbone.dim)         ||
        !get_u32(gguf, "rfdetr.backbone.depth",                 c.backbone.depth)       ||
        !get_u32(gguf, "rfdetr.backbone.heads",                 c.backbone.heads)       ||
        !get_u32(gguf, "rfdetr.backbone.ffn_dim",               c.backbone.ffn_dim)     ||
        !get_u32(gguf, "rfdetr.backbone.num_windows",           c.backbone.num_windows) ||
        !get_u32(gguf, "rfdetr.backbone.pos_embed_train_size",  c.backbone.pos_embed_train_size))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.backbone.* incomplete");
    if (!get_i32_array(gguf, "rfdetr.backbone.global_attn_indices", c.backbone.global_attn_indices))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.backbone.global_attn_indices missing");
    if (!get_i32_array(gguf, "rfdetr.backbone.out_feature_indices", c.backbone.out_feature_indices))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.backbone.out_feature_indices missing");

    if (!get_u32(gguf, "rfdetr.projector.in_dim",         c.projector.in_dim)         ||
        !get_u32(gguf, "rfdetr.projector.out_dim",        c.projector.out_dim)        ||
        !get_u32(gguf, "rfdetr.projector.bottleneck_dim", c.projector.bottleneck_dim) ||
        !get_u32(gguf, "rfdetr.projector.n_bottlenecks",  c.projector.n_bottlenecks))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.projector.* incomplete");

    if (!get_u32(gguf, "rfdetr.decoder.layers",              c.decoder.layers)              ||
        !get_u32(gguf, "rfdetr.decoder.model_dim",           c.decoder.model_dim)           ||
        !get_u32(gguf, "rfdetr.decoder.ffn_dim",             c.decoder.ffn_dim)             ||
        !get_u32(gguf, "rfdetr.decoder.self_attn_heads",     c.decoder.self_attn_heads)     ||
        !get_u32(gguf, "rfdetr.decoder.cross_attn_heads",    c.decoder.cross_attn_heads)    ||
        !get_u32(gguf, "rfdetr.decoder.cross_attn_n_levels", c.decoder.cross_attn_n_levels) ||
        !get_u32(gguf, "rfdetr.decoder.cross_attn_n_points", c.decoder.cross_attn_n_points))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.decoder.* incomplete");

    if (!get_u32(gguf, "rfdetr.two_stage.n_groups", c.two_stage.n_groups))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.two_stage.n_groups missing");

    const uint32_t side = c.image_size / c.patch_size;
    if (!c.backbone.dim || c.backbone.dim > 4096 || !c.backbone.depth || c.backbone.depth > 64 ||
        !c.backbone.heads || c.backbone.dim % c.backbone.heads ||
        !c.backbone.num_windows || side % c.backbone.num_windows ||
        !c.backbone.ffn_dim || c.backbone.ffn_dim > 16384 ||
        !c.backbone.pos_embed_train_size || c.backbone.pos_embed_train_size > 4096 ||
        !c.decoder.layers || c.decoder.layers > 8 ||
        !c.decoder.model_dim || c.decoder.model_dim > 4096 ||
        !c.decoder.self_attn_heads || c.decoder.model_dim % c.decoder.self_attn_heads ||
        !c.decoder.cross_attn_heads || c.decoder.model_dim % c.decoder.cross_attn_heads ||
        c.decoder.cross_attn_n_levels != 1 ||
        !c.decoder.cross_attn_n_points || c.decoder.cross_attn_n_points > 64 ||
        !c.decoder.ffn_dim || c.decoder.ffn_dim > 16384 ||
        c.decoder.model_dim % 4 || c.num_queries > side * side ||
        c.projector.in_dim != c.backbone.out_feature_indices.size() * c.backbone.dim ||
        c.projector.out_dim != c.decoder.model_dim || !c.projector.bottleneck_dim ||
        c.projector.bottleneck_dim != c.projector.out_dim / 2 || c.projector.n_bottlenecks > 64 ||
        !c.two_stage.n_groups || c.two_stage.n_groups > 64 ||
        c.backbone.global_attn_indices.size() > c.backbone.depth ||
        c.backbone.out_feature_indices.empty() ||
        c.backbone.out_feature_indices.size() > 4 ||
        c.backbone.out_feature_indices.size() > c.backbone.depth)
        return fail(RFDETR_ERR_MODEL_FORMAT, "invalid RF-DETR graph dimensions");
    for (auto i : c.backbone.global_attn_indices)
        if (i >= c.backbone.depth) return fail(RFDETR_ERR_MODEL_FORMAT, "invalid global attention layer");
    // Attention blocks are zero-based; HF feature stages are one-based and
    // include depth itself (Nano/Seg-Nano use stage 12). Distinct stages are
    // required because the backbone fills only one output slot per stage.
    auto stages = c.backbone.out_feature_indices;
    std::sort(stages.begin(), stages.end());
    for (size_t i = 0; i < stages.size(); ++i)
        if (!stages[i] || stages[i] > c.backbone.depth || (i && stages[i] == stages[i - 1]))
            return fail(RFDETR_ERR_MODEL_FORMAT, "invalid or duplicate backbone feature stage");

    /* Segmentation head (optional). Pretrained detection variants converted
     * before the seg field was added simply lack the key — that's not an
     * error, just leaves has_segmentation_head=false. */
    if (gguf_find_key(gguf, "rfdetr.has_segmentation_head") >= 0 &&
        !get_bool(gguf, "rfdetr.has_segmentation_head", c.has_segmentation_head))
        return fail(RFDETR_ERR_MODEL_FORMAT, "rfdetr.has_segmentation_head must be boolean");
    if (c.has_segmentation_head) {
        if (!get_u32(gguf, "rfdetr.mask_downsample_ratio", c.mask_downsample_ratio)) {
            return fail(RFDETR_ERR_MODEL_FORMAT,
                        "rfdetr.mask_downsample_ratio missing for seg model");
        }
        if (c.mask_downsample_ratio == 0 || c.mask_downsample_ratio > c.image_size ||
            c.image_size % c.mask_downsample_ratio) {
            return fail(RFDETR_ERR_MODEL_FORMAT,
                        "rfdetr.mask_downsample_ratio must divide image_size");
        }
    }

    // Tensor inventory (descriptors only — data not loaded)
    const int64_t n_tensors = gguf_get_n_tensors(gguf);
    m->tensors.reserve(n_tensors);
    for (int64_t i = 0; i < n_tensors; ++i) {
        const char* name = gguf_get_tensor_name(gguf, i);
        ggml_tensor* t = ggml_get_tensor(gctx, name);
        if (!t) return fail(RFDETR_ERR_MODEL_LOAD, "ggml_get_tensor failed");
        m->tensors.emplace(name, t);
    }

    /* Pre-allocate a slot for the bicubic-interpolated pos_embed in a
     * separate ggml_context (gguf's meta ctx has a tight memory pool sized
     * for the loaded tensor descriptors only). */
    const int64_t inf_patches_per_side =
        (int64_t)(c.image_size / c.patch_size);
    const int64_t inf_tokens = inf_patches_per_side * inf_patches_per_side + 1;
    {
        ggml_init_params ep{};
        ep.mem_size   = ggml_tensor_overhead() * 8;
        ep.mem_buffer = nullptr;
        ep.no_alloc   = true;
        m->extras_ctx = ggml_init(ep);
        if (!m->extras_ctx) return fail(RFDETR_ERR_MODEL_LOAD, "alloc extras_ctx");
    }
    ggml_tensor* pe_interp = ggml_new_tensor_2d(
        m->extras_ctx, GGML_TYPE_F32,
        (int64_t)c.backbone.dim, inf_tokens);
    if (!pe_interp) return fail(RFDETR_ERR_MODEL_LOAD, "alloc pe_interp");
    ggml_set_name(pe_interp, "backbone.pos_embed.interp");
    m->backbone_pos_embed_interp = pe_interp;

    /* Two-stage proposal grid: (4, inf_side * inf_side). Constant — depends
     * only on the spatial grid (40x40 for rfdetr-base at 560 px). */
    const int64_t inf_n = inf_patches_per_side * inf_patches_per_side;
    ggml_tensor* prop = ggml_new_tensor_2d(m->extras_ctx, GGML_TYPE_F32,
                                            /*ne0*/ 4, /*ne1*/ inf_n);
    if (!prop) return fail(RFDETR_ERR_MODEL_LOAD, "alloc proposals_grid");
    ggml_set_name(prop, "two_stage.proposals.grid");
    m->proposals_grid = prop;

    set(RFDETR_OK);
    return owned.release();
}

void model_free(Model* m) {
    if (!m) return;
    if (m->extras_buf) ggml_backend_buffer_free(m->extras_buf);
    if (m->extras_ctx) ggml_free(m->extras_ctx);
    if (m->weights) ggml_backend_buffer_free(m->weights);
    if (m->gguf) gguf_free(m->gguf);
    if (m->meta) ggml_free(m->meta);
    delete m;
}

rfdetr_status tensor_read_f32(const ggml_tensor* t, float* out, size_t count) {
    if (!t || !out || ggml_nelements(t) <= 0 ||
        uint64_t(ggml_nelements(t)) != count || !ggml_is_contiguous(t))
        return RFDETR_ERR_MODEL_FORMAT;
    if (t->type == GGML_TYPE_F32) {
        ggml_backend_tensor_get(t, out, 0, ggml_nbytes(t));
    } else if (t->type == GGML_TYPE_F16) {
        std::vector<ggml_fp16_t> chunk(std::min(count, size_t(32768)));
        for (size_t position = 0; position < count;) {
            const size_t n = std::min(chunk.size(), count - position);
            ggml_backend_tensor_get(t, chunk.data(), position * sizeof(ggml_fp16_t),
                                    n * sizeof(ggml_fp16_t));
            ggml_fp16_to_fp32_row(chunk.data(), out + position, n);
            position += n;
        }
    } else return RFDETR_ERR_MODEL_FORMAT;
    return RFDETR_OK;
}

rfdetr_status model_realize_weights(Model& m, ggml_backend_t backend,
                                   bool (*cancelled)(void*), void* cancel_user) {
    if (m.weights) return RFDETR_OK;

    if (!backend) {
        rfdetr_logf(RFDETR_LOG_ERROR, "model_realize_weights: null backend");
        return RFDETR_ERR_INVALID_ARG;
    }
    if (m.path.empty()) {
        rfdetr_logf(RFDETR_LOG_ERROR, "model_realize_weights: model has no stashed path");
        return RFDETR_ERR_MODEL_LOAD;
    }

    /* Allocate a buffer big enough for every tensor in m.meta, on the
     * supplied backend. */
    m.weights = ggml_backend_alloc_ctx_tensors(m.meta, backend);
    if (!m.weights) {
        rfdetr_logf(RFDETR_LOG_ERROR, "model_realize_weights: backend alloc failed");
        return RFDETR_ERR_MODEL_LOAD;
    }

    FILE* fp = std::fopen(m.path.c_str(), "rb");
    if (!fp) {
        rfdetr_logf(RFDETR_LOG_ERROR, "model_realize_weights: open failed: %s", m.path.c_str());
        ggml_backend_buffer_free(m.weights);
        m.weights = nullptr;
        return RFDETR_ERR_MODEL_LOAD;
    }
    std::unique_ptr<FILE, decltype(&std::fclose)> input(fp, std::fclose);

    const int64_t n_tensors = gguf_get_n_tensors(m.gguf);
    const size_t data_offset = gguf_get_data_offset(m.gguf);
    // Tensor upload is bounded independently of the largest tensor's size.
    std::vector<uint8_t> buf(64 * 1024);

    for (int64_t i = 0; i < n_tensors; ++i) {
        const char* name = gguf_get_tensor_name(m.gguf, i);
        const size_t relative = gguf_get_tensor_offset(m.gguf, i);
        if (relative > SIZE_MAX - data_offset ||
            data_offset + relative > (size_t)std::numeric_limits<off_t>::max())
            return RFDETR_ERR_MODEL_FORMAT;
        const size_t offset = data_offset + relative;
        ggml_tensor* t = ggml_get_tensor(m.meta, name);
        if (!t) {
            rfdetr_logf(RFDETR_LOG_ERROR, "model_realize_weights: tensor '%s' missing in ctx", name);
            ggml_backend_buffer_free(m.weights);
            m.weights = nullptr;
            return RFDETR_ERR_MODEL_LOAD;
        }
        const size_t nbytes = ggml_nbytes(t);
        if (fseeko(fp, (off_t)offset, SEEK_SET) != 0) {
            rfdetr_logf(RFDETR_LOG_ERROR, "model_realize_weights: read failed for '%s'", name);
            ggml_backend_buffer_free(m.weights);
            m.weights = nullptr;
            return RFDETR_ERR_MODEL_LOAD;
        }

        for (size_t position = 0; position < nbytes;) {
            if (cancelled && cancelled(cancel_user)) return RFDETR_ERR_CANCELLED;
            const size_t chunk = std::min(buf.size(), nbytes - position);
            if (std::fread(buf.data(), 1, chunk, fp) != chunk)
                return RFDETR_ERR_IO;
            ggml_backend_tensor_set(t, buf.data(), position, chunk);
            position += chunk;
        }
    }

    /* Alloc the extras_ctx backend buffer if not already done. */
    if (!m.extras_buf) {
        m.extras_buf = ggml_backend_alloc_ctx_tensors(m.extras_ctx, backend);
        if (!m.extras_buf) {
            rfdetr_logf(RFDETR_LOG_ERROR,
                        "model_realize_weights: extras buffer alloc failed");
            return RFDETR_ERR_MODEL_LOAD;
        }
    }

    /* Compute the bicubic-interpolated pos_embed for the inference image
     * size. Layout: stored pos_embed ne = (dim, n_train_tokens) with
     * n_train_tokens = 1 (CLS) + train_side^2. Output ne = (dim, n_inf_tokens)
     * with n_inf_tokens = 1 + inf_side^2.
     *
     * Memory: the pos_embed tensor is dim-fastest (column-major). For each
     * token index t, embedding[d, t] lives at offset t*dim + d. So treating
     * the patch grid as `(dim, side*side)` is equivalent to (side, side, dim)
     * in row-major / dim-fastest. */
    {
        auto it_pe = m.tensors.find("backbone.pos_embed");
        if (it_pe == m.tensors.end() || !m.backbone_pos_embed_interp) {
            rfdetr_logf(RFDETR_LOG_ERROR,
                        "model_realize_weights: missing backbone.pos_embed slot");
            return RFDETR_ERR_MODEL_LOAD;
        }
        ggml_tensor* pe = it_pe->second;
        const int dim       = (int)m.config.backbone.dim;
        const int train_side = (int)m.config.backbone.pos_embed_train_size;
        const int inf_side   = (int)(m.config.image_size / m.config.patch_size);
        const int n_train_tokens = train_side * train_side + 1;
        const int n_inf_tokens   = inf_side   * inf_side   + 1;

        if ((int64_t)pe->ne[0] != dim || (int64_t)pe->ne[1] != n_train_tokens) {
            rfdetr_logf(RFDETR_LOG_ERROR,
                        "model_realize_weights: pos_embed shape mismatch "
                        "ne=(%lld, %lld), expected (%d, %d)",
                        (long long)pe->ne[0], (long long)pe->ne[1],
                        dim, n_train_tokens);
            return RFDETR_ERR_MODEL_LOAD;
        }

        /* pos_embed may be stored as F32 or F16 in the GGUF. Read the raw
         * bytes (size = ggml_nbytes(pe), which accounts for the dtype) and
         * convert F16 -> F32 in-place when needed. Without this conversion,
         * reading dim*n_train_tokens*sizeof(float) bytes from an F16 tensor
         * overruns its backing buffer and trips ggml's bounds check. */
        std::vector<float> pe_raw((size_t)dim * (size_t)n_train_tokens);
        if (tensor_read_f32(pe, pe_raw.data(), pe_raw.size()) != RFDETR_OK) {
            rfdetr_logf(RFDETR_LOG_ERROR,
                        "model_realize_weights: pos_embed has unsupported dtype %d "
                        "(expected F32 or F16)",
                        (int)pe->type);
            return RFDETR_ERR_MODEL_LOAD;
        }

        std::vector<float> pe_out((size_t)dim * (size_t)n_inf_tokens);
        /* Copy CLS pos embedding (token 0) unchanged. */
        std::memcpy(pe_out.data(), pe_raw.data(),
                    (size_t)dim * sizeof(float));

        if (train_side == inf_side) {
            std::memcpy(pe_out.data() + (size_t)dim, pe_raw.data() + (size_t)dim,
                        (size_t)dim * train_side * train_side * sizeof(float));
        } else {
            bicubic_resample_patch_grid(
                pe_raw.data() + (size_t)dim,   /* skip CLS row */
                train_side, dim,
                pe_out.data() + (size_t)dim,
                inf_side);
        }

        ggml_backend_tensor_set(m.backbone_pos_embed_interp, pe_out.data(),
                                0, pe_out.size() * sizeof(float));
    }

    /* Populate the two-stage proposal grid. wh = 0.05 * 2^lvl, lvl=0 for the
     * single P4 level rfdetr-base uses. */
    if (m.proposals_grid) {
        const int inf_side =
            (int)(m.config.image_size / m.config.patch_size);
        const size_t n = (size_t)inf_side * (size_t)inf_side;
        std::vector<float> grid(n * 4);
        compute_proposal_grid(inf_side, inf_side, /*wh_value*/ 0.05f,
                              grid.data());
        ggml_backend_tensor_set(m.proposals_grid, grid.data(),
                                0, grid.size() * sizeof(float));
    }

    return RFDETR_OK;
}

std::vector<TensorSpec> expected_tensor_specs(const Config& cfg) {
    std::vector<TensorSpec> specs;
    auto tensor = [&](const std::string& name, int64_t a, int64_t b = 1,
                      int64_t c = 1, int64_t d = 1, bool quantizable = false,
                      bool f16_allowed = false) {
        specs.push_back({name, {a, b, c, d}, quantizable, quantizable || f16_allowed});
    };
    auto norm = [&](const std::string& name, int64_t dim) {
        tensor(name + ".weight", dim);
        tensor(name + ".bias", dim);
    };
    auto linear = [&](const std::string& name, int64_t in, int64_t out) {
        tensor(name + ".weight", in, out, 1, 1, true);
        tensor(name + ".bias", out);
    };
    auto bbox = [&](const std::string& name, int64_t dim) {
        linear(name + ".layers.0", dim, dim);
        linear(name + ".layers.1", dim, dim);
        linear(name + ".layers.2", dim, 4);
    };
    const int64_t bd = cfg.backbone.dim, dm = cfg.decoder.model_dim;
    tensor("backbone.patch_embed.weight", cfg.patch_size, cfg.patch_size, 3, bd, false, true);
    tensor("backbone.patch_embed.bias", bd);
    tensor("backbone.cls_token", bd);
    tensor("backbone.pos_embed", bd,
           int64_t(cfg.backbone.pos_embed_train_size) * cfg.backbone.pos_embed_train_size + 1,
           1, 1, false, true);
    for (uint32_t i = 0; i < cfg.backbone.depth; ++i) {
        const std::string p = "backbone.blocks." + std::to_string(i) + ".";
        norm(p + "norm1", bd);
        for (const char* op : {"q", "k", "v", "proj"}) linear(p + "attn." + op, bd, bd);
        tensor(p + "layer_scale1", bd);
        norm(p + "norm2", bd);
        linear(p + "mlp.fc1", bd, cfg.backbone.ffn_dim);
        linear(p + "mlp.fc2", cfg.backbone.ffn_dim, bd);
        tensor(p + "layer_scale2", bd);
    }
    norm("backbone.norm", bd);
    auto convx = [&](const std::string& name, int64_t k, int64_t in, int64_t out) {
        tensor(name + ".conv.weight", k, k, in, out, false, true);
        norm(name + ".norm", out);
    };
    const int64_t pd = cfg.projector.out_dim, bn = cfg.projector.bottleneck_dim;
    convx("projector.cv1", 1, cfg.projector.in_dim, pd);
    convx("projector.cv2", 1, pd + cfg.projector.n_bottlenecks * bn, pd);
    for (uint32_t i = 0; i < cfg.projector.n_bottlenecks; ++i) {
        const std::string p = "projector.bottleneck." + std::to_string(i);
        convx(p + ".cv1", 3, bn, bn);
        convx(p + ".cv2", 3, bn, bn);
    }
    norm("projector.final_norm", pd);
    for (uint32_t i = 0; i < cfg.two_stage.n_groups; ++i) {
        const std::string g = std::to_string(i);
        linear("two_stage.enc_output." + g, dm, dm);
        norm("two_stage.enc_output_norm." + g, dm);
        linear("two_stage.enc_out_class_embed." + g, dm, cfg.num_classes);
        bbox("two_stage.enc_out_bbox_embed." + g, dm);
    }
    tensor("decoder.queries.feat", dm, cfg.num_queries, 1, 1, false, true);
    tensor("decoder.queries.refpoints", 4, cfg.num_queries, 1, 1, false, true);
    linear("decoder.ref_point_head.layers.0", 2 * dm, dm);
    linear("decoder.ref_point_head.layers.1", dm, dm);
    const int64_t samples = int64_t(cfg.decoder.cross_attn_heads) *
        cfg.decoder.cross_attn_n_levels * cfg.decoder.cross_attn_n_points;
    for (uint32_t i = 0; i < cfg.decoder.layers; ++i) {
        const std::string p = "decoder.layers." + std::to_string(i) + ".";
        linear(p + "self_attn.in_proj", dm, 3 * dm);
        linear(p + "self_attn.out_proj", dm, dm);
        norm(p + "norm1", dm);
        linear(p + "cross_attn.sampling_offsets", dm, 2 * samples);
        linear(p + "cross_attn.attention_weights", dm, samples);
        linear(p + "cross_attn.value_proj", dm, dm);
        linear(p + "cross_attn.output_proj", dm, dm);
        norm(p + "norm2", dm);
        linear(p + "linear1", dm, cfg.decoder.ffn_dim);
        linear(p + "linear2", cfg.decoder.ffn_dim, dm);
        norm(p + "norm3", dm);
    }
    norm("decoder.norm", dm);
    linear("heads.class_embed", dm, cfg.num_classes);
    bbox("heads.bbox_embed", dm);
    if (cfg.has_segmentation_head) {
        for (uint32_t i = 0; i < cfg.decoder.layers; ++i) {
            const std::string p = "segmentation_head.blocks." + std::to_string(i) + ".";
            tensor(p + "dwconv.weight", 3, 3, 1, dm, false, true);
            tensor(p + "dwconv.bias", dm);
            norm(p + "norm", dm);
            linear(p + "pwconv1", dm, dm);
        }
        tensor("segmentation_head.spatial_features_proj.weight", 1, 1, dm, dm, false, true);
        tensor("segmentation_head.spatial_features_proj.bias", dm);
        norm("segmentation_head.query_features_block.norm_in", dm);
        linear("segmentation_head.query_features_block.layers.0", dm, 4 * dm);
        linear("segmentation_head.query_features_block.layers.2", 4 * dm, dm);
        linear("segmentation_head.query_features_proj", dm, dm);
        tensor("segmentation_head.bias", 1);
    }
    return specs;
}

std::vector<std::string> expected_tensor_names(const Config& cfg) {
    std::vector<std::string> names;
    for (const auto& spec : expected_tensor_specs(cfg)) names.push_back(spec.name);
    return names;
}

uint32_t count_segmentation_blocks(const Model& m) {
    if (!m.config.has_segmentation_head) return 0;
    uint32_t n = 0;
    for (;;) {
        const std::string k = "segmentation_head.blocks." +
                              std::to_string(n) + ".dwconv.weight";
        if (m.tensors.find(k) == m.tensors.end()) break;
        ++n;
    }
    return n;
}

rfdetr_status model_validate_tensors(const Model& m) {
    /* Reject GGUFs converted before the seg-head block-count fix. Without
     * this the failure surfaces as a bare "missing tensor" naming an
     * implementation detail, which tells the user nothing about the cause or
     * the remedy. */
    if (m.config.has_segmentation_head) {
        const uint32_t have = count_segmentation_blocks(m);
        if (have == 0 && m.config.decoder.layers > 0) {
            /* No seg tensors at all. The stale-file diagnosis below would be a
             * confident guess at the wrong cause, so say only what is known. */
            rfdetr_logf(RFDETR_LOG_ERROR,
                        "model_validate_tensors: the metadata declares a "
                        "segmentation head, which needs %u head block(s) for %u "
                        "decoder layers, but this file has 0 of them: no "
                        "segmentation_head.blocks.* tensors are present at all. "
                        "The conversion did not complete, or the metadata does "
                        "not match the weights.",
                        m.config.decoder.layers, m.config.decoder.layers);
            return RFDETR_ERR_MODEL_LOAD;
        }
        if (have < m.config.decoder.layers) {
            rfdetr_logf(RFDETR_LOG_ERROR,
                        "model_validate_tensors: this segmentation GGUF has %u "
                        "head block(s) but the model has %u decoder layers and "
                        "needs one block per layer. It was converted before the "
                        "segmentation-head block-count fix and its masks are "
                        "incorrect. Re-download the model, or re-convert it with "
                        "scripts/convert_rfdetr_to_gguf.py.",
                        have, m.config.decoder.layers);
            return RFDETR_ERR_MODEL_LOAD;
        }
    }

    for (const auto& spec : expected_tensor_specs(m.config)) {
        const auto found = m.tensors.find(spec.name);
        if (found == m.tensors.end() || !found->second) {
            rfdetr_logf(RFDETR_LOG_ERROR, "model_validate_tensors: missing '%s'", spec.name.c_str());
            return RFDETR_ERR_MODEL_LOAD;
        }
        const auto* t = found->second;
        for (size_t axis = 0; axis < 4; ++axis) {
            if (t->ne[axis] != spec.ne[axis]) {
                rfdetr_logf(RFDETR_LOG_ERROR,
                    "model_validate_tensors: '%s' axis %zu is %lld, expected %lld",
                    spec.name.c_str(), axis, (long long)t->ne[axis], (long long)spec.ne[axis]);
                return RFDETR_ERR_MODEL_FORMAT;
            }
        }
        // Broadcast and concat operands in this F32 graph must stay F32.
        // Accepting arbitrary all-F16 files would reach CPU kernel assertions.
        if (t->type != GGML_TYPE_F32 && !(spec.f16_allowed && t->type == GGML_TYPE_F16) &&
            !(spec.quantizable && ggml_is_quantized(t->type))) {
            rfdetr_logf(RFDETR_LOG_ERROR, "model_validate_tensors: unsupported storage for '%s'",
                        spec.name.c_str());
            return RFDETR_ERR_MODEL_FORMAT;
        }
    }
    return RFDETR_OK;
}

}  // namespace rfdetr
