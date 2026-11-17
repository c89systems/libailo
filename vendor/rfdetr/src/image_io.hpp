/* Derived from LocalAI rf-detr.cpp.
 * https://github.com/localai-org/rf-detr.cpp/blob/98d0f381b832ef08a608b65c7dd78db066ed8b9a/src/image_io.hpp
 * Copyright 2026 Ettore Di Giacinto <mudler@localai.io>.
 * SPDX-License-Identifier: Apache-2.0
 * Local modifications and attribution additions: Copyright 2026 C89 Systems AB.
 */
/* Modified by C89 Systems AB: borrow a validated RGB view during preprocessing.
 * Derived from LocalAI rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#ifndef RFDETR_IMAGE_IO_HPP
#define RFDETR_IMAGE_IO_HPP
#include "rfdetr.h"
struct rfdetr_image {
    int width = 0, height = 0;
    const uint8_t* data = nullptr;
    size_t bytes = 0, stride = 0;
    bool (*cancelled)(void*) = nullptr;
    void* cancel_user = nullptr;
};
extern "C" rfdetr_status rfdetr_preprocess(const rfdetr_image*, int, int,
    const float[3], const float[3], bool, float**, int*, int*);
#endif
