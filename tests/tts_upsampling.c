/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_vibevoice_internal.h"

#include <math.h>

int main(void) {
  enum { HOP = 3, TAPS = 6, INPUT = 4, OUTPUT = 2, FRAMES = 4 };
  float kernel[TAPS * OUTPUT * INPUT], packed[TAPS * OUTPUT * INPUT];
  float signal[INPUT * (FRAMES + 1)];
  ggml_backend_t backend = ggml_backend_cpu_init();
  ailo_vv_work work = {0};
  struct ggml_tensor *k, *p, *x, *reference, *result;
  const float *actual, *expected;
  int i, j, ok = 0;

  if (!backend || !ailo_vv_work_open(&work, backend))
    goto done;
  for (i = 0; i < TAPS * OUTPUT * INPUT; ++i)
    kernel[i] = (float)(i % 13 - 6) / 16.0f;
  for (i = 0; i < TAPS * OUTPUT; ++i)
    for (j = 0; j < INPUT; ++j)
      packed[i * INPUT + j] = kernel[j * TAPS * OUTPUT + i];
  for (i = 0; i < INPUT * (FRAMES + 1); ++i)
    signal[i] = (float)(i % 7 - 3) / 8.0f;
  ailo_vv_work_graph(&work);
  k = ggml_new_tensor_3d(work.context, GGML_TYPE_F32, TAPS, OUTPUT, INPUT);
  p = ggml_new_tensor_2d(work.context, GGML_TYPE_F32, INPUT, TAPS * OUTPUT);
  x = ggml_new_tensor_2d(work.context, GGML_TYPE_F32, FRAMES + 1, INPUT);
  ggml_set_input(k);
  ggml_set_input(p);
  ggml_set_input(x);
  reference = ggml_conv_transpose_1d(work.context, k, x, HOP, 0, 1);
  result = ailo_vv_overlap_add(work.context, p, x, HOP, FRAMES);
  ggml_set_output(reference);
  ggml_set_output(result);
  ggml_build_forward_expand(work.graph, reference);
  ggml_build_forward_expand(work.graph, result);
  if (!ailo_vv_work_allocate(&work))
    goto done;
  ggml_backend_tensor_set(k, kernel, 0, sizeof(kernel));
  ggml_backend_tensor_set(p, packed, 0, sizeof(packed));
  ggml_backend_tensor_set(x, signal, 0, sizeof(signal));
  if (!ailo_vv_work_compute(&work))
    goto done;
  actual = result->data;
  expected = reference->data;
  for (i = 0; i < OUTPUT; ++i)
    for (j = 0; j < HOP * FRAMES; ++j)
      if (fabs(actual[i * result->ne[0] + j] -
               expected[i * reference->ne[0] + j + HOP]) > 1.0e-6)
        goto done;
  ok = 1;
done:
  ailo_vv_work_close(&work);
  if (backend)
    ggml_backend_free(backend);
  return !ok;
}
