/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_VISION_YOLO26_INTERNAL_HPP
#define AILO_VISION_YOLO26_INTERNAL_HPP
#include "ailo/vision_yolo26.h"
#include "ailo_vision_internal.hpp"
#include <functional>
namespace ailo {
namespace vision {
ailo_status limits(ailo_vision_yolo26 *, image_limits &, ailo_error *);
ailo_status yolo26_load(ailo_vision_yolo26 *, ailo_error *,
                        const std::function<bool()> *cancelled);
ailo_status yolo26_detect(ailo_vision_yolo26 *, const ailo_vision_image *,
                          const ailo_vision_yolo26_options *,
                          ailo_vision_yolo26_result **, ailo_error *,
                          const std::function<bool()> *cancelled);
} // namespace vision
} // namespace ailo
#endif
