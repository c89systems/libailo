/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_VISION_RFDETR_INTERNAL_HPP
#define AILO_VISION_RFDETR_INTERNAL_HPP
#include "ailo/vision_rfdetr.h"
#include <functional>
#include <string>
#include <vector>
namespace ailo {
namespace vision {
struct image_limits {
  size_t encoded, pixels, decoded;
};
ailo_status limits(ailo_vision_rfdetr *, image_limits &, ailo_error *);
ailo_status roboflow_load(ailo_vision_rfdetr *, ailo_error *,
                          const std::function<bool()> &);
/* Same ownership, admission and cancellation as detect(); only the Roboflow
 * query/class selection and explicit background-label mapping differ. */
ailo_status roboflow_detect(ailo_vision_rfdetr *, const ailo_vision_image *,
                            const ailo_vision_rfdetr_options *,
                            ailo_vision_rfdetr_result **, ailo_error *,
                            const std::vector<std::string> *classes = nullptr,
                            const std::function<bool()> *cancelled = nullptr);
} // namespace vision
} // namespace ailo
#endif
