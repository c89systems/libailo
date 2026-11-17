/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/image_io.cpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: isolate model preprocessing from image I/O.
 * Derived from localai-org/rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#include "image_io.hpp"
#include "common.hpp"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <new>
#include <vector>
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_STATIC
#define STBIR__HEADER_FILENAME "stb_image_resize.h"
#include "stb_image_resize.h"
extern "C" rfdetr_status rfdetr_preprocess(const rfdetr_image* img,
                                           int target_w, int target_h,
                                           const float mean[3], const float std_[3],
                                           bool bilinear_no_antialias,
                                           float** out_data, int* out_w, int* out_h) {
    if (out_data) *out_data = nullptr;
    if (out_w) *out_w = 0;
    if (out_h) *out_h = 0;
    if (!img || !out_data || !out_w || !out_h || !mean || !std_) {
        return RFDETR_ERR_INVALID_ARG;
    }
    if (target_w <= 0 || target_h <= 0) return RFDETR_ERR_INVALID_ARG;
    if (img->width <= 0 || img->height <= 0 || !img->data) {
        return RFDETR_ERR_INVALID_ARG;
    }
    if (img->stride > INT_MAX || (size_t)img->width > img->stride / 3 ||
        (size_t)(img->height - 1) > SIZE_MAX / img->stride ||
        (size_t)img->width * 3 > img->bytes ||
        (size_t)(img->height - 1) * img->stride > img->bytes - (size_t)img->width * 3 ||
        (size_t)target_w > SIZE_MAX / (size_t)target_h / (3 * sizeof(float)))
        return RFDETR_ERR_INVALID_ARG;
    for (int i = 0; i < 3; ++i)
        if (!std::isfinite(mean[i]) || !std::isfinite(std_[i]) || std_[i] <= 0)
            return RFDETR_ERR_INVALID_ARG;

    /* Allocate the normalized F32 NCHW output first, then fill it via the
     * resize path selected by GGUF metadata.
     *
     * ggml ne = (W, H, 3, 1): ne[0]=W fastest-varying. Memory order:
     *   offset(c, h, w) = c*H*W + h*W + w
     * That's NCHW row-major where w is fastest. */
    const size_t n_elems = (size_t)target_w * (size_t)target_h * 3;
    float* buf = (float*)std::malloc(n_elems * sizeof(float));
    if (!buf) return RFDETR_ERR_OUT_OF_MEMORY;

    if (bilinear_no_antialias) {
        /* RF-DETR 1.9 uses torchvision F.resize(..., antialias=False) at
         * inference to match its cv2.INTER_LINEAR training pipeline: plain
         * bilinear with align_corners=false (half-pixel source centers), no
         * prefilter, and no round-trip through uint8. stb's easy resize API
         * instead selects Mitchell/cubic and rounds back to uint8, which
         * materially shifts borderline detection scores.
         *
         * Source coordinates and interpolation weights are computed in double.
         * In float they drift: ((float)w + 0.5f) * scale_x - 0.5f loses enough
         * of the fraction on wide sources (~1.5e-4 of a weight at width 2471)
         * to move a normalized output value by ~5e-5, and the error grows with
         * the source width. The sampled pixels and the output stay float. */
        const double scale_x = (double)img->width  / (double)target_w;
        const double scale_y = (double)img->height / (double)target_h;
        for (int h = 0; h < target_h; ++h) {
            if (img->cancelled && img->cancelled(img->cancel_user)) {
                std::free(buf); return RFDETR_ERR_CANCELLED;
            }
            const double src_y  = ((double)h + 0.5) * scale_y - 0.5;
            const int    y0_raw = (int)std::floor(src_y);
            const int    y0     = std::clamp(y0_raw,     0, img->height - 1);
            const int    y1     = std::clamp(y0_raw + 1, 0, img->height - 1);
            const float  wy     = (float)(src_y - (double)y0_raw);

            for (int w = 0; w < target_w; ++w) {
                const double src_x  = ((double)w + 0.5) * scale_x - 0.5;
                const int    x0_raw = (int)std::floor(src_x);
                const int    x0     = std::clamp(x0_raw,     0, img->width - 1);
                const int    x1     = std::clamp(x0_raw + 1, 0, img->width - 1);
                const float  wx     = (float)(src_x - (double)x0_raw);

                for (int c = 0; c < 3; ++c) {
                    const float p00 = (float)img->data[(size_t)y0 * img->stride + (size_t)x0 * 3 + c];
                    const float p01 = (float)img->data[(size_t)y0 * img->stride + (size_t)x1 * 3 + c];
                    const float p10 = (float)img->data[(size_t)y1 * img->stride + (size_t)x0 * 3 + c];
                    const float p11 = (float)img->data[(size_t)y1 * img->stride + (size_t)x1 * 3 + c];
                    const float top    = p00 + (p01 - p00) * wx;
                    const float bottom = p10 + (p11 - p10) * wx;
                    float v = (top + (bottom - top) * wy) / 255.0f;
                    v = (v - mean[c]) / std_[c];
                    buf[(size_t)c * target_h * target_w + (size_t)h * target_w + w] = v;
                }
            }
        }
    } else {
        /* Legacy path, preserved so GGUFs converted before
         * rfdetr.preprocess.resize_mode existed keep their exact outputs. */
        std::vector<uint8_t> resized;
        try {
            resized.assign((size_t)target_w * (size_t)target_h * 3, 0);
        } catch (const std::bad_alloc&) {
            std::free(buf);
            return RFDETR_ERR_OUT_OF_MEMORY;
        }
        if (!stbir_resize_uint8_linear(img->data, img->width, img->height, (int)img->stride,
                                       resized.data(), target_w, target_h, 0,
                                       STBIR_RGB)) {
            std::free(buf);
            rfdetr_logf(RFDETR_LOG_ERROR, "rfdetr_preprocess: legacy stb resize failed");
            return RFDETR_ERR_IO;
        }
        for (int c = 0; c < 3; ++c) {
            for (int h = 0; h < target_h; ++h) {
                if (img->cancelled && img->cancelled(img->cancel_user)) {
                    std::free(buf); return RFDETR_ERR_CANCELLED;
                }
                for (int w = 0; w < target_w; ++w) {
                    const uint8_t px = resized[((size_t)h * target_w + w) * 3 + c];
                    float v = ((float)px / 255.0f - mean[c]) / std_[c];
                    buf[(size_t)c * target_h * target_w + (size_t)h * target_w + w] = v;
                }
            }
        }
    }

    *out_data = buf;
    *out_w = target_w;
    *out_h = target_h;
    return RFDETR_OK;
}
