/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/postprocess.cpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: one deterministic selection, atomic owned results,
 * cumulative output bounds and explicit allocation/error propagation.
 * Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#include "postprocess.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <new>
#include <vector>

extern "C" void rfdetr_bbox_cxcywh_to_xyxy(const float in[4], int w, int h, float out[4]) {
    out[0] = std::clamp((in[0] - .5f * in[2]) * w, 0.f, (float)w);
    out[1] = std::clamp((in[1] - .5f * in[3]) * h, 0.f, (float)h);
    out[2] = std::clamp((in[0] + .5f * in[2]) * w, 0.f, (float)w);
    out[3] = std::clamp((in[1] + .5f * in[3]) * h, 0.f, (float)h);
}
extern "C" void rfdetr_detections_free(rfdetr_detection* values, size_t n) {
    if (!values) return;
    for (size_t i = 0; i < n; ++i) std::free(const_cast<uint8_t*>(values[i].mask));
    std::free(values);
}
namespace {
float sigmoid(float x) {
    const float z = std::exp(-std::fabs(x));
    return x >= 0 ? 1.f / (1.f + z) : z / (1.f + z);
}
struct candidate { size_t query; uint32_t category; float score; };
bool better(const candidate& a, const candidate& b) {
    if (a.score != b.score) return a.score > b.score;
    return a.query == b.query ? a.category < b.category : a.query < b.query;
}
/* Preserve upstream's half-pixel, align_corners=false bilinear mask sampling.
 * Apply sigmoid after interpolation; interpolating probabilities changes edges. */
rfdetr_status mask(const float* source, int sw, int sh, uint8_t* output,
          int w, int h, float threshold, bool (*cancelled)(void*), void* user) {
    const float sx = (float)sw / w, sy = (float)sh / h;
    for (int y = 0; y < h; ++y) {
        if (cancelled && cancelled(user)) return RFDETR_ERR_CANCELLED;
        const float fy = (y + .5f) * sy - .5f;
        const int iy = (int)std::floor(fy);
        const int y0 = std::clamp(iy, 0, sh - 1), y1 = std::clamp(iy + 1, 0, sh - 1);
        const float wy = std::clamp(fy - y0, 0.f, 1.f);
        for (int x = 0; x < w; ++x) {
            const float fx = (x + .5f) * sx - .5f;
            const int ix = (int)std::floor(fx);
            const int x0 = std::clamp(ix, 0, sw - 1), x1 = std::clamp(ix + 1, 0, sw - 1);
            const float wx = std::clamp(fx - x0, 0.f, 1.f);
            const float a = source[(size_t)y0 * sw + x0];
            const float b = source[(size_t)y0 * sw + x1];
            const float c = source[(size_t)y1 * sw + x0];
            const float d = source[(size_t)y1 * sw + x1];
            const float value = a * (1 - wx) * (1 - wy) + b * wx * (1 - wy) +
                                c * (1 - wx) * wy + d * wx * wy;
            if (!std::isfinite(value)) return RFDETR_ERR_INFERENCE;
            output[(size_t)y * w + x] = sigmoid(value) > threshold ? 255 : 0;
        }
    }
    return RFDETR_OK;
}
rfdetr_status select(const float* logits, const float* boxes, const float* masks,
    int mw, int mh, float mask_threshold, size_t queries, size_t classes,
    float threshold, uint32_t top, const uint32_t* filter, size_t nfilter,
    int w, int h, size_t limit, rfdetr_detection** output, size_t* count,
    bool (*cancelled)(void*), void* user, bool flattened = false,
    size_t result_limit = SIZE_MAX) {
    if (output) *output = nullptr;
    if (count) *count = 0;
    if (!output || !count || !logits || !boxes || !queries || !classes ||
        classes > UINT32_MAX || (nfilter && !filter) || w <= 0 || h <= 0 ||
        !std::isfinite(threshold) || threshold < 0 || threshold > 1 ||
        !std::isfinite(mask_threshold) || mask_threshold < 0 || mask_threshold > 1 ||
        (masks && (mw <= 0 || mh <= 0)) ||
        queries > SIZE_MAX / classes || queries > SIZE_MAX / 4)
        return RFDETR_ERR_INVALID_ARG;
    try {
        std::vector<candidate> candidates;
        // A bounded top-k heap avoids a queries*classes candidate allocation.
        // Background and class-name filters are applied by the protocol layer
        // after top-k, matching Roboflow's order of operations.
        const size_t capacity = flattened
            ? (result_limit ? std::min(size_t(top), queries * classes) : 0)
            : queries;
        if (flattened && capacity > limit / sizeof(candidate))
            return RFDETR_ERR_RESOURCE_LIMIT;
        candidates.reserve(capacity);
        for (size_t q = 0; q < queries; ++q) {
            if (cancelled && cancelled(user)) return RFDETR_ERR_CANCELLED;
            uint32_t category = 0;
            float best = -1;
            for (size_t c = 0; c < classes; ++c) {
                const float raw = logits[q * classes + c];
                if (!std::isfinite(raw)) return RFDETR_ERR_INFERENCE;
                const float score = sigmoid(raw);
                if (score > best) { best = score; category = (uint32_t)c; }
                if (flattened && capacity && score > threshold) {
                    candidate item{q, (uint32_t)c, score};
                    if (candidates.size() < capacity) {
                        candidates.push_back(item);
                        std::push_heap(candidates.begin(), candidates.end(), better);
                    } else if (better(item, candidates.front())) {
                        std::pop_heap(candidates.begin(), candidates.end(), better);
                        candidates.back() = item;
                        std::push_heap(candidates.begin(), candidates.end(), better);
                    }
                }
            }
            for (size_t j = 0; j < 4; ++j)
                if (!std::isfinite(boxes[q * 4 + j])) return RFDETR_ERR_INFERENCE;
            if (flattened) continue;
            if (best <= threshold) continue;
            if (nfilter && std::find(filter, filter + nfilter, category) == filter + nfilter) continue;
            candidates.push_back({q, category, best});
        }
        std::sort(candidates.begin(), candidates.end(), better);
        if (top && candidates.size() > top) candidates.resize(top);
        if (flattened && nfilter)
            candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
                [&](const candidate& item) {
                    return std::find(filter, filter + nfilter, item.category) == filter + nfilter;
                }), candidates.end());
        if (candidates.size() > result_limit) candidates.resize(result_limit);
        const size_t n = candidates.size();
        if (!n) return RFDETR_OK;
        if (n > limit / sizeof(rfdetr_detection)) return RFDETR_ERR_RESOURCE_LIMIT;
        size_t pixels = 0;
        if (masks) {
            if ((size_t)w > SIZE_MAX / (size_t)h || (size_t)mw > SIZE_MAX / (size_t)mh)
                return RFDETR_ERR_RESOURCE_LIMIT;
            pixels = (size_t)w * h;
            if (pixels > (limit - n * sizeof(rfdetr_detection)) / n ||
                (size_t)mw * mh > SIZE_MAX / queries)
                return RFDETR_ERR_RESOURCE_LIMIT;
        }
        auto* result = static_cast<rfdetr_detection*>(std::calloc(n, sizeof(rfdetr_detection)));
        if (!result) return RFDETR_ERR_OUT_OF_MEMORY;
        for (size_t i = 0; i < n; ++i) {
            const auto& c = candidates[i];
            auto& d = result[i];
            d.class_id = c.category;
            d.score = c.score;
            float box[4];
            rfdetr_bbox_cxcywh_to_xyxy(boxes + c.query * 4, w, h, box);
            d.x1 = box[0]; d.y1 = box[1]; d.x2 = box[2]; d.y2 = box[3];
            if (masks) {
                auto* data = static_cast<uint8_t*>(std::malloc(pixels));
                d.mask = data;
                if (!data) { rfdetr_detections_free(result, n); return RFDETR_ERR_OUT_OF_MEMORY; }
                const auto status = mask(masks + c.query * (size_t)mw * mh, mw, mh, data, w, h, mask_threshold, cancelled, user);
                if (status != RFDETR_OK) {
                    rfdetr_detections_free(result, n); return status;
                }
                d.mask_width = w; d.mask_height = h;
            }
        }
        *output = result;
        *count = n;
        return RFDETR_OK;
    } catch (const std::bad_alloc&) {
        return RFDETR_ERR_OUT_OF_MEMORY;
    }
}
}
namespace rfdetr {
rfdetr_status select_roboflow(const float* logits, const float* boxes,
    const float* masks, int mw, int mh, float mt, size_t q, size_t c,
    float threshold, uint32_t top, size_t result_limit, int w, int h, size_t limit,
    rfdetr_detection** out, size_t* n, bool (*cancelled)(void*), void* user,
    const uint32_t* filter, size_t nfilter) {
    return select(logits, boxes, masks, mw, mh, mt, q, c, threshold, top,
                  filter, nfilter, w, h, limit, out, n, cancelled, user, true,
                  result_limit);
}
}
extern "C" rfdetr_status rfdetr_select_detections(const float* logits, const float* boxes,
    size_t q, size_t c, float threshold, uint32_t top, const uint32_t* filter,
    size_t nf, int w, int h, size_t limit, rfdetr_detection** out, size_t* n,
    bool (*cancelled)(void*), void* user) {
    return select(logits, boxes, nullptr, 0, 0, .5f, q, c, threshold, top, filter, nf, w, h, limit, out, n, cancelled, user);
}
extern "C" rfdetr_status rfdetr_select_detections_with_masks(const float* logits, const float* boxes,
    const float* masks, int mw, int mh, float mt, size_t q, size_t c, float threshold,
    uint32_t top, const uint32_t* filter, size_t nf, int w, int h, size_t limit,
    rfdetr_detection** out, size_t* n, bool (*cancelled)(void*), void* user) {
    if (!masks) { if (out) *out = nullptr; if (n) *n = 0; return RFDETR_ERR_INVALID_ARG; }
    return select(logits, boxes, masks, mw, mh, mt, q, c, threshold, top, filter, nf, w, h, limit, out, n, cancelled, user);
}
