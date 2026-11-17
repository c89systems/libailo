/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/transformer_ops.hpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
#ifndef RFDETR_TRANSFORMER_OPS_HPP
#define RFDETR_TRANSFORMER_OPS_HPP

struct ggml_context;
struct ggml_tensor;

namespace rfdetr::ops {

ggml_tensor* mul_mat(ggml_context*, ggml_tensor* weights, ggml_tensor* input);

/* Preserve F32 image activations in convolution; GGML's convenience wrapper
 * lowers them to F16 even with F32 weights. */
ggml_tensor* conv2d(ggml_context*, ggml_tensor* kernel, ggml_tensor* image,
                    int stride_x, int stride_y, int pad_x, int pad_y);

/* LayerNorm with affine: y = (x - mean) / sqrt(var + eps) * weight + bias.
 * Operates on the last axis (ggml_norm normalizes along ne[0]). eps = 1e-5
 * (PyTorch torch.nn.LayerNorm default). */
ggml_tensor* layer_norm(ggml_context* ctx, ggml_tensor* x,
                        ggml_tensor* weight, ggml_tensor* bias);

}  // namespace rfdetr::ops

#endif
