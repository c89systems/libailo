/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/include/rfdetr.h
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: retain private inference types; remove the CLI C API.
 * Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#ifndef RFDETR_H
#define RFDETR_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
    RFDETR_OK = 0,
    RFDETR_ERR_INVALID_ARG = -1,
    RFDETR_ERR_FILE_NOT_FOUND = -2,
    RFDETR_ERR_IO = -3,
    RFDETR_ERR_OUT_OF_MEMORY = -4,
    RFDETR_ERR_DECODE = -5,
    RFDETR_ERR_MODEL_FORMAT = -6,
    RFDETR_ERR_MODEL_LOAD = -7,
    RFDETR_ERR_INFERENCE = -8,
    RFDETR_ERR_RESOURCE_LIMIT = -9,
    RFDETR_ERR_CANCELLED = -10,
    RFDETR_ERR_NOT_IMPLEMENTED = -99
} rfdetr_status;
const char* rfdetr_status_str(rfdetr_status);
typedef enum {
    RFDETR_LOG_DEBUG = 0, RFDETR_LOG_INFO = 1,
    RFDETR_LOG_WARN = 2, RFDETR_LOG_ERROR = 3
} rfdetr_log_level;
typedef void (*rfdetr_log_cb)(rfdetr_log_level, const char*, void*);
/* Names are attached by the public bridge, whose result owns their lifetime. */
typedef struct {
    uint32_t class_id;
    const char* class_name;
    float score;
    float x1, y1, x2, y2;
    const uint8_t* mask;
    int mask_width, mask_height;
} rfdetr_detection;
#ifdef __cplusplus
}
#endif
#endif
