/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "server.hpp"

namespace ailo::server {
ailo_status runtime::open_vision(ailo_error *error) {
  if (options.rfdetr_model) {
    ailo_vision_rfdetr_config config{};
    config.source.local_path = options.rfdetr_model;
    config.source.offline = options.offline;
    config.lazy = 1;
    ailo_vision_rfdetr *raw = nullptr;
    const auto status = ailo_vision_rfdetr_create(&config, &raw, error);
    if (status != AILO_OK)
      return status;
    rfdetr.reset(raw);
  }
  if (options.yolo26_model) {
    ailo_vision_yolo26_config config{};
    config.source.local_path = options.yolo26_model;
    config.source.offline = options.offline;
    config.lazy = 1;
    ailo_vision_yolo26 *raw = nullptr;
    const auto status = ailo_vision_yolo26_create(&config, &raw, error);
    if (status != AILO_OK)
      return status;
    yolo26.reset(raw);
  }
  const ailo_roboflow_model detector{"rfdetr/1", rfdetr.get()};
  const ailo_roboflow_yolo26_model mnn{"yolo26/1", yolo26.get()};
  ailo_roboflow_config config{};
  if (rfdetr) {
    config.models = &detector;
    config.model_count = 1;
  }
  ailo_roboflow_handler *raw = nullptr;
  const auto status = ailo_roboflow_handler_create_with_yolo26(
      &config, yolo26 ? &mnn : nullptr, yolo26 ? 1 : 0, &raw, error);
  if (status == AILO_OK)
    vision.reset(raw);
  return status;
}
} // namespace ailo::server
