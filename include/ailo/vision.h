/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_VISION_H
#define AILO_VISION_H
#include "ailo/base.h"
#include <stddef.h>

typedef enum ailo_vision_image_format {
  AILO_VISION_IMAGE_ENCODED = 0,
  AILO_VISION_IMAGE_RGB8
} ailo_vision_image_format;
/** Borrowed until detection returns. Encoded JPEG/PNG has zero dimensions and
 * stride. RGB8 uses byte strides and includes the last row's complete pixels.
 */
typedef struct ailo_vision_image {
  const void *data;
  size_t bytes;
  ailo_vision_image_format format;
  size_t width, height, stride;
} ailo_vision_image;

typedef struct ailo_vision_detection {
  ailo_u32 class_id;
  const char *class_name;
  float confidence;
  float x1, y1, x2, y2;      /** Original-image pixel coordinates. */
  const unsigned char *mask; /** NULL unless requested; values are 0 or 255. */
  size_t mask_width, mask_height, mask_stride;
} ailo_vision_detection;
#endif
