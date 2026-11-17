/* Modified by C89 Systems AB: retain only the model's preprocessing boundary.
 * Derived from localai-org/rf-detr.cpp, Apache-2.0; see ../IMPORT.md. */
#ifndef RFDETR_IMAGE_IO_HPP
#define RFDETR_IMAGE_IO_HPP
#include "rfdetr.h"
#include <cstdint>
#include <vector>
struct rfdetr_image {
    int width = 0;
    int height = 0;
    int channels = 3;
    std::vector<uint8_t> rgb;
};
/* The returned NCHW F32 buffer is caller-owned; release with std::free.
 * The resize mode comes from GGUF metadata, never a heuristic filename test. */
extern "C" rfdetr_status rfdetr_preprocess(const rfdetr_image*, int, int,
    const float[3], const float[3], bool, float**, int*, int*);
#endif
