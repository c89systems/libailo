/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_VISION_YOLO26_H
#define AILO_VISION_YOLO26_H
#include "ailo/artifact.h"
#include "ailo/vision.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct ailo_vision_yolo26 ailo_vision_yolo26;

/** Load a trusted, single-file Ultralytics detection export with static
 * batch 1, FP32 tensors and nms=false. Source configuration is copied. */
typedef struct ailo_vision_yolo26_config {
  ailo_artifact_source source;
  ailo_backend_policy backend; /** AUTO selects CPU. Vulkan allows CPU ops. */
  int threads;                 /** 0 selects 2. */
  ailo_bool lazy;              /** 0 loads at construction. */
  size_t max_model_bytes;      /** 0 selects 256 MiB. */
  size_t max_encoded_bytes;    /** 0 selects 16 MiB. */
  size_t max_image_pixels;     /** 0 selects 16,000,000. */
  size_t max_decoded_bytes;    /** 0 selects 128 MiB including codec scratch. */
} ailo_vision_yolo26_config;

typedef struct ailo_vision_yolo26_options {
  float score_threshold;     /** Initializer/NULL options select 0.25. */
  size_t max_results;        /** 0 keeps all qualifying rows. Default 300. */
  const ailo_u32 *class_ids; /** Borrowed allowlist. NULL/0 selects all. */
  size_t class_count;
} ailo_vision_yolo26_options;
typedef struct ailo_vision_yolo26_info {
  ailo_bool loaded;
  ailo_backend_policy actual_backend; /** Valid while loaded. */
  size_t input_width, input_height, class_count;
  float runtime_memory_mib; /** MNN's runtime estimate, excluding host RSS. */
} ailo_vision_yolo26_info;
/** Owns the detections and class names, independently of the model. Release
 * exactly once through free(self) or ailo_vision_yolo26_result_free. */
typedef struct ailo_vision_yolo26_result {
  size_t width, height, count;
  const ailo_vision_detection *detections;
  void (*free)(struct ailo_vision_yolo26_result *);
} ailo_vision_yolo26_result;

void ailo_vision_yolo26_config_init(ailo_vision_yolo26_config *);
void ailo_vision_yolo26_options_init(ailo_vision_yolo26_options *);
ailo_status ailo_vision_yolo26_create(const ailo_vision_yolo26_config *,
                                      ailo_vision_yolo26 **, ailo_error *);
ailo_status ailo_vision_yolo26_load(ailo_vision_yolo26 *, ailo_error *);
ailo_status ailo_vision_yolo26_unload(ailo_vision_yolo26 *, ailo_error *);
ailo_status ailo_vision_yolo26_get_info(ailo_vision_yolo26 *,
                                        ailo_vision_yolo26_info *,
                                        ailo_error *);
ailo_status ailo_vision_yolo26_detect(ailo_vision_yolo26 *,
                                      const ailo_vision_image *,
                                      const ailo_vision_yolo26_options *,
                                      ailo_vision_yolo26_result **,
                                      ailo_error *);
/** Cancel is safe across threads. Native kernels may finish before returning.
 * Other overlapping operations return BUSY. Destroy requires idle callers. */
void ailo_vision_yolo26_cancel(ailo_vision_yolo26 *);
void ailo_vision_yolo26_destroy(ailo_vision_yolo26 *);
void ailo_vision_yolo26_result_free(ailo_vision_yolo26_result *);

/** Owned handle. Methods share the contracts above. Treat the shell and its
 * state as read-only and do not copy it. */
struct ailo_vision_yolo26 {
  void *state;
  ailo_status (*load)(ailo_vision_yolo26 *, ailo_error *);
  ailo_status (*unload)(ailo_vision_yolo26 *, ailo_error *);
  ailo_status (*info)(ailo_vision_yolo26 *, ailo_vision_yolo26_info *,
                      ailo_error *);
  ailo_status (*detect)(ailo_vision_yolo26 *, const ailo_vision_image *,
                        const ailo_vision_yolo26_options *,
                        ailo_vision_yolo26_result **, ailo_error *);
  void (*cancel)(ailo_vision_yolo26 *);
  void (*destroy)(ailo_vision_yolo26 *);
};
#ifdef __cplusplus
}
#endif
#endif
