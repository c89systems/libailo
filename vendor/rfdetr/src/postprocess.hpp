/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/postprocess.hpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: propagate failures and bound complete mask output.
 * Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#ifndef RFDETR_POSTPROCESS_HPP
#define RFDETR_POSTPROCESS_HPP
#include "rfdetr.h"
extern "C" {
void rfdetr_bbox_cxcywh_to_xyxy(const float[4], int, int, float[4]);
/* Empty detections are a success; allocation/limit failures are distinct.
 * max_bytes bounds the complete native result allocation, not each mask. */
rfdetr_status rfdetr_select_detections(const float*, const float*, size_t,
    size_t, float, uint32_t, const uint32_t*, size_t, int, int,
    size_t max_bytes, rfdetr_detection**, size_t*,
    bool (*cancelled)(void*) = nullptr, void* cancel_user = nullptr);
rfdetr_status rfdetr_select_detections_with_masks(const float*, const float*,
    const float*, int, int, float, size_t, size_t, float, uint32_t,
    const uint32_t*, size_t, int, int, size_t max_bytes,
    rfdetr_detection**, size_t*, bool (*cancelled)(void*) = nullptr,
    void* cancel_user = nullptr);
void rfdetr_detections_free(rfdetr_detection*, size_t);
}
/* Roboflow ranks flattened query/class pairs before class filtering and caps
 * the surviving detections before decoding masks. This policy is private. */
namespace rfdetr {
rfdetr_status select_roboflow(const float*, const float*, const float*, int, int,
    float, size_t, size_t, float, uint32_t, size_t, int, int, size_t,
    rfdetr_detection**, size_t*, bool (*)(void*) = nullptr, void* = nullptr,
    const uint32_t* = nullptr, size_t = 0);
}
#endif
