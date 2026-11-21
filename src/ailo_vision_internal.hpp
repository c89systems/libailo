/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_VISION_INTERNAL_HPP
#define AILO_VISION_INTERNAL_HPP
#include <cstddef>
namespace ailo {
namespace vision {
struct image_limits {
  size_t encoded, pixels, decoded;
};
} // namespace vision
} // namespace ailo
#endif
