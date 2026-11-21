/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_MNN_EXTENSION_H
#define AILO_MNN_EXTENSION_H
#include "ailo/mnn.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Extension callbacks run synchronously in the native caller. Views passed
 * to a callback are borrowed for its duration. Callback tables are copied.
 * Keep user data alive until the final native owner releases the extension.
 * Callback code must return normally across the C boundary. */
typedef struct ailo_mnn_module_callbacks {
  void *user;
  /* Transfer one owned, nonempty output vector on success. */
  ailo_status (*forward)(void *user, const ailo_mnn_vector_express_varp *,
                         ailo_mnn_vector_express_varp **, ailo_error *);
  /* Optional. Transfer one owned clone, or return a null output. */
  ailo_status (*clone)(void *user, ailo_mnn_express_module_clone_context *,
                       ailo_mnn_express_module **, ailo_error *);
  ailo_status (*optimize)(void *user, ailo_mnn_interpreter_session_mode,
                          int *native_status, ailo_error *);
  ailo_status (*clear_cache)(void *user, ailo_error *);
} ailo_mnn_module_callbacks;

ailo_status ailo_mnn_express_module_new(const ailo_mnn_module_callbacks *,
                                        ailo_mnn_express_module **,
                                        ailo_error *);

typedef struct ailo_mnn_optimizer_callbacks {
  void *user;
  /* Optional. Transfer an owned shared-handle wrapper when provided. */
  ailo_status (*parameters)(void *user, const ailo_mnn_vector_express_varp *,
                            ailo_mnn_shared_ptr_express_optimizer_parameters **,
                            ailo_error *);
  ailo_status (*measure)(
      void *user, const ailo_mnn_vector_express_varp *,
      const ailo_mnn_shared_ptr_express_optimizer_parameters *,
      ailo_mnn_express_optimizer_cost *, ailo_error *);
  ailo_status (*execute)(
      void *user, const ailo_mnn_vector_express_varp *,
      const ailo_mnn_shared_ptr_express_optimizer_parameters *,
      ailo_bool *changed, ailo_error *);
} ailo_mnn_optimizer_callbacks;

ailo_status ailo_mnn_express_optimizer_new(const ailo_mnn_optimizer_callbacks *,
                                           ailo_mnn_express_optimizer **,
                                           ailo_error *);

#ifdef __cplusplus
}
#endif
#endif
