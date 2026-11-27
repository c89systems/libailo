/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * Qwen2 graph derived from LocalAI vibevoice.cpp, copyright (c) 2026
 * Ettore Di Giacinto. See NOTICES for the upstream revision and license. */
#define _POSIX_C_SOURCE 200809L
#include "ailo_vibevoice_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int ailo_vv_work_open(ailo_vv_work *work, ggml_backend_t backend) {
  struct ggml_init_params params;

  work->backend = backend;
  params.mem_size = 2 * AILO_VV_GRAPH_NODES * ggml_tensor_overhead() +
                    ggml_graph_overhead_custom(AILO_VV_GRAPH_NODES, false);
  params.mem_buffer = NULL;
  params.no_alloc = true;
  work->context = ggml_init(params);
  if (!work->context)
    return 0;
  work->allocator =
      ggml_gallocr_new(ggml_backend_get_default_buffer_type(backend));
  return work->allocator != NULL;
}

void ailo_vv_work_close(ailo_vv_work *work) {
  if (work->allocator)
    ggml_gallocr_free(work->allocator);
  if (work->context)
    ggml_free(work->context);
}

void ailo_vv_work_graph(ailo_vv_work *work) {
  ggml_reset(work->context);
  work->graph =
      ggml_new_graph_custom(work->context, AILO_VV_GRAPH_NODES, false);
}

int ailo_vv_work_allocate(ailo_vv_work *work) {
  return ggml_gallocr_alloc_graph(work->allocator, work->graph);
}

int ailo_vv_work_compute(ailo_vv_work *work) {
  return ggml_backend_graph_compute(work->backend, work->graph) ==
         GGML_STATUS_SUCCESS;
}

struct ggml_tensor *ailo_vv_linear(struct ggml_context *ctx,
                                   struct ggml_tensor *w, struct ggml_tensor *x,
                                   struct ggml_tensor *bias) {
  struct ggml_tensor *y = ggml_mul_mat(ctx, w, x);
  return bias ? ggml_add(ctx, y, bias) : y;
}

struct ggml_tensor *ailo_vv_norm(struct ggml_context *ctx,
                                 struct ggml_tensor *x,
                                 struct ggml_tensor *scale, float eps) {
  return ggml_mul(ctx, ggml_rms_norm(ctx, x, eps), scale);
}

static int load_stack(ailo_vv_layer *stack, const ailo_vv_weights *w,
                      const char *prefix, int count) {
  int i;
  char name[80];
  ailo_vv_layer *layer;

  for (i = 0; i < count; ++i) {
    layer = &stack[i];
#define LOAD_MATRIX(field, suffix, columns, rows)                              \
  snprintf(name, sizeof(name), "%s.blk.%d.%s", prefix, i, suffix);             \
  layer->field = ailo_vv_matrix(w, name, columns, rows);                       \
  if (!layer->field)                                                           \
  return 0
#define LOAD_VECTOR(field, suffix, columns)                                    \
  snprintf(name, sizeof(name), "%s.blk.%d.%s", prefix, i, suffix);             \
  layer->field = ailo_vv_vector(w, name, columns);                             \
  if (!layer->field)                                                           \
  return 0
    LOAD_VECTOR(attention_norm, "attn_norm.weight", AILO_VV_HIDDEN);
    LOAD_MATRIX(query, "attn_q.weight", AILO_VV_HIDDEN, AILO_VV_HIDDEN);
    LOAD_VECTOR(query_bias, "attn_q.bias", AILO_VV_HIDDEN);
    LOAD_MATRIX(key, "attn_k.weight", AILO_VV_HIDDEN, AILO_VV_KV_WIDTH);
    LOAD_VECTOR(key_bias, "attn_k.bias", AILO_VV_KV_WIDTH);
    LOAD_MATRIX(value, "attn_v.weight", AILO_VV_HIDDEN, AILO_VV_KV_WIDTH);
    LOAD_VECTOR(value_bias, "attn_v.bias", AILO_VV_KV_WIDTH);
    LOAD_MATRIX(projection, "attn_o.weight", AILO_VV_HIDDEN, AILO_VV_HIDDEN);
    LOAD_VECTOR(ffn_norm, "ffn_norm.weight", AILO_VV_HIDDEN);
    LOAD_MATRIX(gate, "ffn_gate.weight", AILO_VV_HIDDEN, AILO_VV_FFN);
    LOAD_MATRIX(up, "ffn_up.weight", AILO_VV_HIDDEN, AILO_VV_FFN);
    LOAD_MATRIX(down, "ffn_down.weight", AILO_VV_FFN, AILO_VV_HIDDEN);
#undef LOAD_MATRIX
#undef LOAD_VECTOR
  }
  return 1;
}

int ailo_vv_lm_load(ailo_vv_lm *lm, const ailo_vv_weights *w) {
  struct ggml_tensor *types;

  lm->embedding = ailo_vv_matrix(w, "lm.tok_embd.weight", AILO_VV_HIDDEN,
                                 AILO_VV_VOCAB_ROWS);
  lm->output_norm = ailo_vv_vector(w, "tlm.output_norm.weight", AILO_VV_HIDDEN);
  types = ailo_vv_matrix(w, "tts.input_types.weight", AILO_VV_HIDDEN, 2);
  if (!lm->embedding || !lm->output_norm || !types ||
      (lm->embedding->type != GGML_TYPE_F32 &&
       lm->embedding->type != GGML_TYPE_F16))
    return 0;
  if (types->type == GGML_TYPE_F16)
    ggml_fp16_to_fp32_row(types->data, lm->type_embedding[0],
                          2 * AILO_VV_HIDDEN);
  else if (types->type == GGML_TYPE_F32)
    memcpy(lm->type_embedding, types->data, sizeof(lm->type_embedding));
  else
    return 0;

  lm->rope_theta =
      ailo_vv_file_f32(&w->file, "vibevoice.rope_theta", 1000000.0f);
  lm->norm_eps = ailo_vv_file_f32(&w->file, "vibevoice.rms_norm_eps", 1.0e-6f);
  return lm->rope_theta > 0.0f && lm->rope_theta <= 1.0e8f &&
         lm->norm_eps > 0.0f && lm->norm_eps <= 1.0e-3f &&
         load_stack(lm->input, w, "lm", AILO_VV_TEXT_LAYERS) &&
         load_stack(lm->speech, w, "tlm", AILO_VV_SPEECH_LAYERS);
}

static int seed_cache(struct ggml_tensor *dest, const ailo_vv_file *voice,
                      const char *name, int used) {
  const struct ggml_tensor *src = ggml_get_tensor(voice->tensors, name);
  if (!src || src->type != GGML_TYPE_F32 || src->ne[0] != AILO_VV_HEAD_SIZE ||
      src->ne[1] != AILO_VV_KV_HEADS || src->ne[2] != used || src->ne[3] != 1)
    return 0;
  ggml_fp32_to_fp16_row(src->data, dest->data, ggml_nelements(src));
  return 1;
}

int ailo_vv_kv_open(ailo_vv_kv *kv, ggml_backend_t backend,
                    const ailo_vv_file *voice, const char *prefix, int layers,
                    int capacity, int load_hidden) {
  struct ggml_init_params params;
  const struct ggml_tensor *hidden;
  char name[64];
  int i;

  snprintf(name, sizeof(name), "%s.seq_len", prefix);
  kv->used = ailo_vv_file_i32(voice, name, 0);
  if (kv->used < 1 || kv->used >= capacity || capacity > AILO_VV_CONTEXT)
    return 0;
  kv->capacity = capacity;
  params.mem_size = (2 * layers + 1) * ggml_tensor_overhead();
  params.mem_buffer = NULL;
  params.no_alloc = true;
  kv->context = ggml_init(params);
  if (!kv->context)
    return 0;
  for (i = 0; i < layers; ++i) {
    kv->key[i] =
        ggml_new_tensor_3d(kv->context, GGML_TYPE_F16, AILO_VV_HEAD_SIZE,
                           AILO_VV_KV_HEADS, capacity);
    kv->value[i] = ggml_dup_tensor(kv->context, kv->key[i]);
  }
  kv->buffer = ggml_backend_alloc_ctx_tensors(kv->context, backend);
  if (!kv->buffer)
    return 0;
  for (i = 0; i < layers; ++i) {
    snprintf(name, sizeof(name), "%s.k.%d", prefix, i);
    if (!seed_cache(kv->key[i], voice, name, kv->used))
      return 0;
    snprintf(name, sizeof(name), "%s.v.%d", prefix, i);
    if (!seed_cache(kv->value[i], voice, name, kv->used))
      return 0;
  }
  if (load_hidden) {
    snprintf(name, sizeof(name), "%s.last_hidden", prefix);
    hidden = ggml_get_tensor(voice->tensors, name);
    if (!hidden || hidden->type != GGML_TYPE_F32 ||
        hidden->ne[0] != AILO_VV_HIDDEN || hidden->ne[1] != kv->used ||
        hidden->ne[2] != 1 || hidden->ne[3] != 1)
      return 0;
    kv->last_hidden = malloc(AILO_VV_HIDDEN * sizeof(float));
    if (!kv->last_hidden)
      return 0;
    memcpy(kv->last_hidden,
           (const char *)hidden->data + (kv->used - 1) * hidden->nb[1],
           AILO_VV_HIDDEN * sizeof(float));
  }
  return 1;
}

void ailo_vv_kv_close(ailo_vv_kv *kv) {
  if (kv->buffer)
    ggml_backend_buffer_free(kv->buffer);
  if (kv->context)
    ggml_free(kv->context);
  free(kv->last_hidden);
}

static struct ggml_tensor *cache_view(struct ggml_context *ctx,
                                      struct ggml_tensor *tensor, int start,
                                      int count) {
  return ggml_view_3d(ctx, tensor, AILO_VV_HEAD_SIZE, AILO_VV_KV_HEADS, count,
                      tensor->nb[1], tensor->nb[2], start * tensor->nb[2]);
}

typedef struct ailo_vv_attention {
  ailo_vv_kv *kv;
  struct ggml_tensor *pos, *mask;
} ailo_vv_attention;

static struct ggml_tensor *attention(ailo_vv_work *work, const ailo_vv_lm *lm,
                                     const ailo_vv_attention *a, int layer,
                                     struct ggml_tensor *q,
                                     struct ggml_tensor *k,
                                     struct ggml_tensor *v, int tokens) {
  struct ggml_context *ctx = work->context;
  struct ggml_tensor *attn;
  ailo_vv_kv *kv = a->kv;
  const int end = kv->used + tokens;

  q = ggml_reshape_3d(ctx, q, AILO_VV_HEAD_SIZE, AILO_VV_HEADS, tokens);
  k = ggml_reshape_3d(ctx, k, AILO_VV_HEAD_SIZE, AILO_VV_KV_HEADS, tokens);
  v = ggml_reshape_3d(ctx, v, AILO_VV_HEAD_SIZE, AILO_VV_KV_HEADS, tokens);
  q = ggml_rope_ext(ctx, q, a->pos, NULL, AILO_VV_HEAD_SIZE,
                    GGML_ROPE_TYPE_NEOX, 0, lm->rope_theta, 1.0f, 0.0f, 1.0f,
                    0.0f, 0.0f);
  k = ggml_rope_ext(ctx, k, a->pos, NULL, AILO_VV_HEAD_SIZE,
                    GGML_ROPE_TYPE_NEOX, 0, lm->rope_theta, 1.0f, 0.0f, 1.0f,
                    0.0f, 0.0f);

  /* Cache reads alias the underlying storage. Schedule writes before
   * attention can reach the new slots. */
  ggml_build_forward_expand(
      work->graph,
      ggml_cpy(ctx, k, cache_view(ctx, kv->key[layer], kv->used, tokens)));
  ggml_build_forward_expand(
      work->graph,
      ggml_cpy(ctx, v, cache_view(ctx, kv->value[layer], kv->used, tokens)));
  k = cache_view(ctx, kv->key[layer], 0, end);
  v = cache_view(ctx, kv->value[layer], 0, end);
  q = ggml_permute(ctx, q, 0, 2, 1, 3);
  /* Flash attention reads the same half-precision values. Rounding at
   * insertion avoids recasting the entire prefix on every graph. */
  k = ggml_permute(ctx, k, 0, 2, 1, 3);
  v = ggml_permute(ctx, v, 0, 2, 1, 3);
  attn = ggml_flash_attn_ext(ctx, q, k, v, a->mask, 0.125f, 0.0f, 0.0f);
  ggml_prec_set_acc(attn, GGML_PREC_F32);
  return ggml_cont_2d(ctx, attn, AILO_VV_HIDDEN, tokens);
}

static struct ggml_tensor *column(struct ggml_context *ctx,
                                  struct ggml_tensor *x, int index) {
  return ggml_view_1d(ctx, x, x->ne[0], index * x->nb[1]);
}

static struct ggml_tensor *layer_graph(ailo_vv_work *work, const ailo_vv_lm *lm,
                                       const ailo_vv_layer *w, int layer,
                                       struct ggml_tensor *x,
                                       const ailo_vv_attention *a,
                                       const ailo_vv_attention *neg) {
  struct ggml_context *ctx = work->context;
  struct ggml_tensor *norm, *q, *k, *v, *attn, *other, *gate, *up, *ffn;

  norm = ailo_vv_norm(ctx, x, w->attention_norm, lm->norm_eps);
  q = ailo_vv_linear(ctx, w->query, norm, w->query_bias);
  k = ailo_vv_linear(ctx, w->key, norm, w->key_bias);
  v = ailo_vv_linear(ctx, w->value, norm, w->value_bias);
  if (neg) {
    attn = attention(work, lm, a, layer, column(ctx, q, 0), column(ctx, k, 0),
                     column(ctx, v, 0), 1);
    other = attention(work, lm, neg, layer, column(ctx, q, 1),
                      column(ctx, k, 1), column(ctx, v, 1), 1);
    attn = ggml_concat(ctx, attn, other, 1);
  } else {
    attn = attention(work, lm, a, layer, q, k, v, (int)x->ne[1]);
  }
  x = ggml_add(ctx, x, ggml_mul_mat(ctx, w->projection, attn));
  norm = ailo_vv_norm(ctx, x, w->ffn_norm, lm->norm_eps);
  gate = ggml_mul_mat(ctx, w->gate, norm);
  up = ggml_mul_mat(ctx, w->up, norm);
  ffn = ggml_mul_mat(ctx, w->down, ggml_swiglu_split(ctx, gate, up));
  return ggml_add(ctx, x, ffn);
}

static void alloc_attention(struct ggml_context *ctx, ailo_vv_attention *a,
                            ailo_vv_kv *kv, int tokens) {
  a->kv = kv;
  a->pos = ggml_new_tensor_1d(ctx, GGML_TYPE_I32, tokens);
  a->mask = ggml_new_tensor_2d(ctx, GGML_TYPE_F16, kv->used + tokens, tokens);
  ggml_set_input(a->pos);
  ggml_set_input(a->mask);
}

static void set_attention(const ailo_vv_attention *a, int tokens) {
  const int end = a->kv->used + tokens;
  int32_t positions[AILO_VV_TEXT_WINDOW];
  ggml_fp16_t *mask_data;
  int row, i;

  for (row = 0; row < tokens; ++row) {
    positions[row] = a->kv->used + row;
    mask_data = (ggml_fp16_t *)((char *)a->mask->data + row * a->mask->nb[1]);
    for (i = 0; i < end; ++i)
      mask_data[i] = i <= positions[row] ? 0 : 0xfc00;
  }
  ggml_backend_tensor_set(a->pos, positions, 0, ggml_nbytes(a->pos));
}

static int lm_forward(ailo_vv_work *work, const ailo_vv_lm *lm, ailo_vv_kv *kv,
                      ailo_vv_kv *negative, int speech, const float *input,
                      int tokens, float *output) {
  const ailo_vv_layer *stack = speech ? lm->speech : lm->input;
  const int count = speech ? AILO_VV_SPEECH_LAYERS : AILO_VV_TEXT_LAYERS;
  const int end = kv->used + tokens;
  struct ggml_context *ctx = work->context;
  struct ggml_tensor *x, *h;
  ailo_vv_attention a, neg;
  int i;

  if (tokens < 1 || tokens > AILO_VV_TEXT_WINDOW || end > kv->capacity ||
      (negative && negative->used == negative->capacity))
    return 0;
  ailo_vv_work_graph(work);
  x = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, AILO_VV_HIDDEN,
                         negative ? 2 : tokens);
  ggml_set_input(x);
  alloc_attention(ctx, &a, kv, tokens);
  if (negative)
    alloc_attention(ctx, &neg, negative, 1);
  h = x;
  for (i = 0; i < count; ++i)
    h = layer_graph(work, lm, &stack[i], i, h, &a, negative ? &neg : NULL);
  if (speech)
    h = ailo_vv_norm(ctx, h, lm->output_norm, lm->norm_eps);
  ggml_set_output(h);
  ggml_build_forward_expand(work->graph, h);
  if (!ailo_vv_work_allocate(work))
    return 0;
  set_attention(&a, tokens);
  if (negative) {
    /* CFG advances two caches with the same speech embedding. Batching the
     * projections lets both branches use each weight matrix together. */
    set_attention(&neg, 1);
    ggml_backend_tensor_set(x, input, 0, x->nb[1]);
    ggml_backend_tensor_set(x, input, x->nb[1], x->nb[1]);
  } else {
    ggml_backend_tensor_set(x, input, 0, ggml_nbytes(x));
  }
  if (!ailo_vv_work_compute(work))
    return 0;
  if (speech)
    ggml_backend_tensor_get(h, kv->last_hidden, (tokens - 1) * h->nb[1],
                            AILO_VV_HIDDEN * sizeof(float));
  else
    ggml_backend_tensor_get(h, output, 0, ggml_nbytes(h));
  kv->used = end;
  if (negative) {
    ggml_backend_tensor_get(h, negative->last_hidden, h->nb[1],
                            AILO_VV_HIDDEN * sizeof(float));
    ++negative->used;
  }
  return 1;
}

int ailo_vv_lm_step(ailo_vv_work *work, const ailo_vv_lm *lm, ailo_vv_kv *kv,
                    int speech, const float *input, int tokens, float *output) {
  return lm_forward(work, lm, kv, NULL, speech, input, tokens, output);
}

int ailo_vv_lm_guided(ailo_vv_work *work, const ailo_vv_lm *lm, ailo_vv_kv *kv,
                      ailo_vv_kv *negative, const float *input) {
  return lm_forward(work, lm, kv, negative, 1, input, 1, NULL);
}
