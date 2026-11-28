#ifndef AILO_VISION_RFDETR_H
#define AILO_VISION_RFDETR_H
#include "ailo/model.h"
#include "ailo/vision.h"
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
struct pslog_logger;
typedef struct ailo_vision_rfdetr ailo_vision_rfdetr;
/** Configuration is copied; callback user state remains borrowed until destroy.
 * A zero record selects the documented defaults; the model source is explicit.
 */
typedef struct ailo_vision_rfdetr_config {
  ailo_model_source source; /**< An empty source selects RF-DETR Nano F16. */
  /** AUTO selects CPU; Vulkan is explicit. CPU-resident F16 weights retain
   * F16 storage and use F32 linear operands for reference accuracy. */
  ailo_backend_policy backend;
  /** NULL selects the first eligible device for explicit Vulkan. UUID identity
   * from devices(), never an enumeration index. CPU disallows a device ID. */
  const char *device;
  int threads;    /** 0 selects 4; positive values are bounded at 256. */
  ailo_bool lazy; /** 0 loads at construction. */
  size_t max_encoded_bytes;   /** 0 selects 16 MiB. */
  size_t max_image_pixels;    /** 0 selects 16,000,000. */
  size_t max_decoded_bytes;   /** 0 selects 128 MiB, including codec scratch. */
  ailo_u64 max_working_bytes; /** 0 selects 8 GiB of managed native working
                                 memory. */
  size_t max_result_bytes; /** 0 selects 128 MiB per complete owned result. */
} ailo_vision_rfdetr_config;

typedef struct ailo_vision_rfdetr_options {
  float score_threshold;
  float mask_threshold;
  size_t max_results;        /** 0 keeps all surviving queries. */
  const ailo_u32 *class_ids; /** NULL/0 selects all classes. */
  size_t class_count;
  ailo_bool masks; /** Request binary instance masks explicitly. */
} ailo_vision_rfdetr_options;

/** Immutable owned result. Detections/names/masks remain valid until free,
 * independently of subsequent inference and context destruction. Release
 * exactly once through free(self) or ailo_vision_rfdetr_result_free. */
typedef struct ailo_vision_rfdetr_result {
  size_t width, height, count;
  const ailo_vision_detection *detections;
  void (*free)(struct ailo_vision_rfdetr_result *);
} ailo_vision_rfdetr_result;

/** Pointer-based initializers accept NULL. NULL detect options use these
 * defaults: score/mask thresholds 0.5, maximum 300 results, no masks/class
 * filter. */
void ailo_vision_rfdetr_config_init(ailo_vision_rfdetr_config *);
void ailo_vision_rfdetr_options_init(ailo_vision_rfdetr_options *);
ailo_status ailo_vision_rfdetr_create(const ailo_vision_rfdetr_config *,
                                      ailo_vision_rfdetr **, ailo_error *);
ailo_status
ailo_vision_rfdetr_create_with_logger(const ailo_vision_rfdetr_config *,
                                      struct pslog_logger *,
                                      ailo_vision_rfdetr **, ailo_error *);
ailo_status ailo_vision_rfdetr_load(ailo_vision_rfdetr *, ailo_error *);
/** Release loaded model/backend buffers; keep configuration for a later load.
 * Owned inference results remain valid. Idempotent; overlapping calls are BUSY.
 */
ailo_status ailo_vision_rfdetr_unload(ailo_vision_rfdetr *, ailo_error *);
ailo_status ailo_vision_rfdetr_detect(ailo_vision_rfdetr *,
                                      const ailo_vision_image *,
                                      const ailo_vision_rfdetr_options *,
                                      ailo_vision_rfdetr_result **,
                                      ailo_error *);
/** Owned, explicitly materialized JSON snapshots; ailo_string_free releases
 * them. Queries never acquire weights. Unloaded model facts are null, not
 * guesses. Placement includes CPU fallback operations and requested/actual
 * backends. */
ailo_status ailo_vision_rfdetr_capabilities(ailo_vision_rfdetr *, char **,
                                            ailo_error *);
ailo_status ailo_vision_rfdetr_devices(ailo_vision_rfdetr *, char **,
                                       ailo_error *);
/** Cancel is safe during an operation and from another thread. Other
 * overlapping operations/reentry return BUSY. Destroy requires no active
 * calls/callbacks. Hardware kernels may finish before cancellation takes
 * effect. */
void ailo_vision_rfdetr_cancel(ailo_vision_rfdetr *);
void ailo_vision_rfdetr_destroy(ailo_vision_rfdetr *);
void ailo_vision_rfdetr_result_free(ailo_vision_rfdetr_result *);

/** Owned handle. Methods share the contracts above. Treat the shell and its
 * state as read-only and do not copy it. */
struct ailo_vision_rfdetr {
  void *state;
  ailo_status (*load)(ailo_vision_rfdetr *, ailo_error *);
  ailo_status (*unload)(ailo_vision_rfdetr *, ailo_error *);
  ailo_status (*detect)(ailo_vision_rfdetr *, const ailo_vision_image *,
                        const ailo_vision_rfdetr_options *,
                        ailo_vision_rfdetr_result **, ailo_error *);
  ailo_status (*capabilities)(ailo_vision_rfdetr *, char **, ailo_error *);
  ailo_status (*devices)(ailo_vision_rfdetr *, char **, ailo_error *);
  void (*cancel)(ailo_vision_rfdetr *);
  void (*destroy)(ailo_vision_rfdetr *);
};
#ifdef __cplusplus
}
#endif
#endif
