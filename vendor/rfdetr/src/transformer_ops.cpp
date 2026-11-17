/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/transformer_ops.cpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
#include "transformer_ops.hpp"

#include "ggml.h"
#include "ggml-backend.h"

namespace rfdetr::ops {

ggml_tensor* mul_mat(ggml_context* ctx, ggml_tensor* weights, ggml_tensor* input) {
    auto* buffer = weights->buffer;
    if (!buffer && weights->view_src) buffer = weights->view_src->buffer;
    // CPU F16 dot kernels also round activations to F16. A graph-owned cast
    // preserves F16 resident storage while giving the CPU F32 operands; its
    // temporary bytes remain visible to the graph allocator's admission check.
    // Match the exact CPU buffer type: UMA Vulkan buffers may also be host-visible.
    if (weights->type == GGML_TYPE_F16 && buffer &&
        ggml_backend_buffer_get_type(buffer) == ggml_backend_cpu_buffer_type())
        weights = ggml_cast(ctx, weights, GGML_TYPE_F32);
    return ggml_mul_mat(ctx, weights, input);
}

/* Derived from ggml_conv_2d in ggml-org/llama.cpp v0.8.0:
 * https://github.com/ggml-org/llama.cpp/blob/v0.8.0/ggml/src/ggml.c
 * Copyright (c) 2023-2026 The ggml authors. SPDX-License-Identifier: MIT.
 * Modified by C89 Systems AB to preserve F32 activations and accumulation.
 * GGML's complete MIT notice is included with libailo's dependency licenses.
 */
ggml_tensor* conv2d(ggml_context* ctx, ggml_tensor* kernel, ggml_tensor* image,
                    int sx, int sy, int px, int py) {
    auto* columns = ggml_im2col(ctx, kernel, image, sx, sy, px, py, 1, 1,
                                true, GGML_TYPE_F32);
    auto* weights = kernel->type == GGML_TYPE_F32 ? kernel : ggml_cast(ctx, kernel, GGML_TYPE_F32);
    auto* result = ggml_mul_mat(ctx,
        ggml_reshape_2d(ctx, columns, columns->ne[0], columns->ne[1] * columns->ne[2] * columns->ne[3]),
        ggml_reshape_2d(ctx, weights, kernel->ne[0] * kernel->ne[1] * kernel->ne[2], kernel->ne[3]));
    ggml_mul_mat_set_prec(result, GGML_PREC_F32);
    result = ggml_reshape_4d(ctx, result, columns->ne[1], columns->ne[2], columns->ne[3], kernel->ne[3]);
    return ggml_cont(ctx, ggml_permute(ctx, result, 0, 1, 3, 2));
}

/* LayerNorm: x_normalized = (x - mean) / sqrt(var + eps) * weight + bias.
 *
 * ggml_norm normalizes along ne[0] (the contiguous / "row" axis), which is
 * exactly the channel/feature dim for our (dim, N, 1, 1) layout. The weight
 * and bias are 1-D tensors of size `dim` (ne = (dim, 1, 1, 1)) and broadcast
 * over the token axis via ggml_can_repeat.
 *
 * eps = 1e-5 matches PyTorch's default torch.nn.LayerNorm. */
ggml_tensor* layer_norm(ggml_context* ctx, ggml_tensor* x,
                        ggml_tensor* weight, ggml_tensor* bias) {
    constexpr float eps = 1e-5f;
    ggml_tensor* y = ggml_norm(ctx, x, eps);
    y = ggml_mul(ctx, y, weight);
    y = ggml_add(ctx, y, bias);
    return y;
}

}  // namespace rfdetr::ops
