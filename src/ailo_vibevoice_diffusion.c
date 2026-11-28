/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * Diffusion head and DPM-Solver++ derived from LocalAI vibevoice.cpp,
 * copyright (c) 2026 Ettore Di Giacinto. See NOTICES for provenance. */
#define _POSIX_C_SOURCE 200809L
#include "ailo_vibevoice_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ailo_vv_head_load(ailo_vv_head *head, const ailo_vv_weights *w) {
  ailo_vv_head_layer *layer;
  char name[64];
  int i;
  const int h = AILO_VV_HIDDEN;
  const int ffn = 3 * h;

  head->noisy = ailo_vv_matrix(w, "dh.noisy_proj", AILO_VV_LATENT, h);
  head->condition = ailo_vv_matrix(w, "dh.cond_proj", h, h);
  head->time_in = ailo_vv_matrix(w, "dh.t_embed_lin1", AILO_VV_TIME_WIDTH, h);
  head->time_out = ailo_vv_matrix(w, "dh.t_embed_lin2", h, h);
  head->final_modulation = ailo_vv_matrix(w, "dh.final.adaln", h, 2 * h);
  head->final_projection =
      ailo_vv_matrix(w, "dh.final.proj", h, AILO_VV_LATENT);
  if (!head->noisy || !head->condition || !head->time_in || !head->time_out ||
      !head->final_modulation || !head->final_projection)
    return 0;
  for (i = 0; i < AILO_VV_DIFFERENTIAL_LAYERS; ++i) {
    layer = &head->layers[i];
    snprintf(name, sizeof(name), "dh.layer_%d.norm", i);
    layer->norm = ailo_vv_vector(w, name, h);
    snprintf(name, sizeof(name), "dh.layer_%d.ffn_gate", i);
    layer->gate = ailo_vv_matrix(w, name, h, ffn);
    snprintf(name, sizeof(name), "dh.layer_%d.ffn_up", i);
    layer->up = ailo_vv_matrix(w, name, h, ffn);
    snprintf(name, sizeof(name), "dh.layer_%d.ffn_down", i);
    layer->down = ailo_vv_matrix(w, name, ffn, h);
    snprintf(name, sizeof(name), "dh.layer_%d.adaln", i);
    layer->modulation = ailo_vv_matrix(w, name, h, 3 * h);
    if (!layer->norm || !layer->gate || !layer->up || !layer->down ||
        !layer->modulation)
      return 0;
  }
  return 1;
}

static struct ggml_tensor *slice(struct ggml_context *ctx,
                                 struct ggml_tensor *m, int n) {
  return ggml_cont(ctx, ggml_view_2d(ctx, m, AILO_VV_HIDDEN, m->ne[1], m->nb[1],
                                     n * AILO_VV_HIDDEN * m->nb[0]));
}

/* AdaLN applies x + x*scale + shift. Preserve the float operation order. */
static struct ggml_tensor *modulate(struct ggml_context *ctx,
                                    struct ggml_tensor *x,
                                    struct ggml_tensor *m) {
  struct ggml_tensor *scaled = ggml_mul(ctx, x, slice(ctx, m, 1));
  return ggml_add(ctx, ggml_add(ctx, x, scaled), slice(ctx, m, 0));
}

static int diffusion_graph(ailo_vv_sampler *sampler, const ailo_vv_head *head) {
  ailo_vv_work *work = &sampler->work;
  struct ggml_context *ctx = work->context;
  struct ggml_tensor *x, *t, *cond, *m, *y, *g, *u;
  const ailo_vv_head_layer *layer;
  const int batch = sampler->guidance > 1.0f ? 2 : 1;
  int i;

  ailo_vv_work_graph(work);
  sampler->noisy =
      ggml_new_tensor_2d(ctx, GGML_TYPE_F32, AILO_VV_LATENT, batch);
  sampler->condition =
      ggml_new_tensor_2d(ctx, GGML_TYPE_F32, AILO_VV_HIDDEN, batch);
  sampler->time = ggml_new_tensor_1d(ctx, GGML_TYPE_F32, AILO_VV_TIME_WIDTH);
  ggml_set_input(sampler->noisy);
  ggml_set_input(sampler->condition);
  ggml_set_input(sampler->time);

  x = ggml_mul_mat(ctx, head->noisy, sampler->noisy);
  t = ggml_mul_mat(ctx, head->time_in, sampler->time);
  t = ggml_mul_mat(ctx, head->time_out, ggml_silu(ctx, t));
  cond = ggml_mul_mat(ctx, head->condition, sampler->condition);
  cond = ggml_silu(ctx, ggml_add(ctx, cond, t));
  for (i = 0; i < AILO_VV_DIFFERENTIAL_LAYERS; ++i) {
    layer = &head->layers[i];
    m = ggml_mul_mat(ctx, layer->modulation, cond);
    y = ailo_vv_norm(ctx, x, layer->norm, 1.0e-6f);
    y = modulate(ctx, y, m);
    g = ggml_mul_mat(ctx, layer->gate, y);
    u = ggml_mul_mat(ctx, layer->up, y);
    y = ggml_mul_mat(ctx, layer->down, ggml_swiglu_split(ctx, g, u));
    x = ggml_add(ctx, x, ggml_mul(ctx, y, slice(ctx, m, 2)));
  }
  m = ggml_mul_mat(ctx, head->final_modulation, cond);
  x = modulate(ctx, ggml_rms_norm(ctx, x, 1.0e-6f), m);
  sampler->prediction = ggml_mul_mat(ctx, head->final_projection, x);
  ggml_set_output(sampler->prediction);
  ggml_build_forward_expand(work->graph, sampler->prediction);
  return ailo_vv_work_allocate(work);
}

static float cosine_alpha(float t) {
  float x = (float)cos((t + 0.008f) / 1.008f * 1.5707963267948966f);
  return x * x;
}

static void init_schedule(ailo_vv_step *schedule, int steps) {
  enum { TRAINING = 1000 };
  int times[AILO_VV_DIFFUSION_MAX_STEPS], i, j, sample;
  float l[AILO_VV_DIFFUSION_MAX_STEPS], h, step_ratio;
  float start, end, beta, frequency;
  double cumulative = 1.0;
  ailo_vv_step *s;

  for (i = 0; i < steps; ++i)
    times[i] = (int)((1.0f - (float)i / steps) * (TRAINING - 1) + 0.5f);
  sample = steps - 1;
  start = cosine_alpha(0.0f);
  for (i = 0; i < TRAINING; ++i) {
    end = cosine_alpha((float)(i + 1) / TRAINING);
    beta = 1.0f - end / start;
    cumulative *= 1.0 - (beta < 0.999f ? beta : 0.999f);
    start = end;
    if (i != times[sample])
      continue;
    s = &schedule[sample];
    s->a = (float)sqrt(cumulative);
    s->sigma = (float)sqrt(1.0 - cumulative);
    l[sample] = (float)(log(s->a) - log(s->sigma));
    if (sample-- == 0)
      break;
  }
  for (i = 0; i < steps; ++i) {
    s = &schedule[i];
    for (j = 0; j < AILO_VV_TIME_WIDTH / 2; ++j) {
      frequency = (float)exp(-9.210340372f * j / (AILO_VV_TIME_WIDTH / 2));
      s->time_embedding[j] = (float)cos(times[i] * frequency);
      s->time_embedding[j + AILO_VV_TIME_WIDTH / 2] =
          (float)sin(times[i] * frequency);
    }
    s->correct = 0.0f;
    if (i + 1 < steps) {
      h = l[i + 1] - l[i];
      s->carry = schedule[i + 1].sigma / s->sigma;
      s->predict = -schedule[i + 1].a * ((float)exp(-h) - 1.0f);
      if (i > 0) {
        step_ratio = (l[i] - l[i - 1]) / h;
        s->correct = (0.5f * s->predict) / step_ratio;
      }
    }
  }
}

int ailo_vv_sampler_open(ailo_vv_sampler *sampler, ggml_backend_t backend,
                         const ailo_vv_head *head, int steps, float guidance) {
  if (steps < 1 || steps > AILO_VV_DIFFUSION_MAX_STEPS)
    return 0;
  sampler->steps = steps;
  sampler->guidance = guidance;
  sampler->schedule = calloc((size_t)steps, sizeof(*sampler->schedule));
  if (!sampler->schedule || !ailo_vv_work_open(&sampler->work, backend))
    return 0;
  init_schedule(sampler->schedule, steps);
  return diffusion_graph(sampler, head);
}

void ailo_vv_sampler_close(ailo_vv_sampler *sampler) {
  ailo_vv_work_close(&sampler->work);
  free(sampler->schedule);
}

int ailo_vv_sample(ailo_vv_sampler *sampler, float *latent,
                   const float *condition, const float *negative) {
  const size_t latent_bytes = AILO_VV_LATENT * sizeof(float);
  const size_t hidden_bytes = AILO_VV_HIDDEN * sizeof(float);
  float prev[AILO_VV_LATENT], values[2 * AILO_VV_LATENT], v, x0;
  const ailo_vv_step *s;
  int i, j, last;
  const int guided = sampler->guidance > 1.0f;

  memset(prev, 0, sizeof(prev));
  for (i = 0; i < sampler->steps; ++i) {
    s = &sampler->schedule[i];
    last = i + 1 == sampler->steps;
    /* The graph allocator can reuse input storage after its last reader.
     * Restore conditioning as well as the changing inputs on every pass. */
    ggml_backend_tensor_set(sampler->condition, condition, 0, hidden_bytes);
    if (guided)
      ggml_backend_tensor_set(sampler->condition, negative, hidden_bytes,
                              hidden_bytes);
    ggml_backend_tensor_set(sampler->noisy, latent, 0, latent_bytes);
    if (guided)
      ggml_backend_tensor_set(sampler->noisy, latent, latent_bytes,
                              latent_bytes);
    ggml_backend_tensor_set(sampler->time, s->time_embedding, 0,
                            sizeof(s->time_embedding));
    if (!ailo_vv_work_compute(&sampler->work))
      return 0;
    ggml_backend_tensor_get(sampler->prediction, values, 0,
                            ggml_nbytes(sampler->prediction));
    for (j = 0; j < AILO_VV_LATENT; ++j) {
      v = values[j];
      if (guided)
        v = values[j + AILO_VV_LATENT] +
            sampler->guidance * (v - values[j + AILO_VV_LATENT]);
      x0 = s->a * latent[j] - s->sigma * v;
      latent[j] = last ? x0
                       : s->carry * latent[j] + s->predict * x0 +
                             s->correct * (x0 - prev[j]);
      prev[j] = x0;
    }
  }
  return 1;
}
