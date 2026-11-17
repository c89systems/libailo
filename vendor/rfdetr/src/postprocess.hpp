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
    size_t max_bytes, rfdetr_detection**, size_t*);
rfdetr_status rfdetr_select_detections_with_masks(const float*, const float*,
    const float*, int, int, float, size_t, size_t, float, uint32_t,
    const uint32_t*, size_t, int, int, size_t max_bytes,
    rfdetr_detection**, size_t*);
void rfdetr_detections_free(rfdetr_detection*, size_t);
}
#endif
