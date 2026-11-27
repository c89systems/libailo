/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * Causal acoustic decoder derived from LocalAI vibevoice.cpp, copyright
 * (c) 2026 Ettore Di Giacinto. See NOTICES for provenance. */
#define _POSIX_C_SOURCE 200809L
#include "ailo_vibevoice_internal.h"

#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const int stage_depth[AILO_VV_DECODER_STAGES] = {8, 3, 3, 3, 3, 3, 3};
static const int up_stride[AILO_VV_DECODER_STAGES - 1] = {8, 5, 5, 4, 2, 2};

static int load_conv(ailo_vv_conv *conv, const ailo_vv_weights *weights,
                     const char *prefix, int taps, int second, int third,
                     int bias_channels) {
  char name[80];
  struct ggml_tensor *t;

  snprintf(name, sizeof(name), "%s.weight", prefix);
  t = ggml_get_tensor(weights->file.tensors, name);
  if (!t || t->ne[0] != taps || t->ne[1] != second || t->ne[2] != third ||
      t->ne[3] != 1 || (t->type != GGML_TYPE_F16 && t->type != GGML_TYPE_F32))
    return 0;
  conv->kernel = t;
  snprintf(name, sizeof(name), "%s.bias", prefix);
  conv->bias = ailo_vv_vector(weights, name, bias_channels);
  return conv->bias != NULL;
}

static int load_block(ailo_vv_dec_block *block, const ailo_vv_weights *w,
                      int stage, int index, int channels) {
  char prefix[64], name[80];
  struct ggml_tensor *t;
  snprintf(prefix, sizeof(prefix), "at.dec.stage_%d_block_%d.weight.", stage,
           index);
#define LOAD_VECTOR(field, suffix, size)                                       \
  snprintf(name, sizeof(name), "%s%s", prefix, suffix);                        \
  block->field = ailo_vv_vector(w, name, size);                                \
  if (!block->field)                                                           \
  return 0
  LOAD_VECTOR(norm, "norm", channels);
  LOAD_VECTOR(mix_scale, "gamma", channels);
  LOAD_VECTOR(ffn_norm, "ffn_norm", channels);
  LOAD_VECTOR(ffn_scale, "ffn_gamma", channels);
  LOAD_VECTOR(mixer.bias, "mixer_bias", channels);
  LOAD_VECTOR(expand_bias, "ffn_linear1_bias", 4 * channels);
  LOAD_VECTOR(reduce_bias, "ffn_linear2_bias", channels);
#undef LOAD_VECTOR
  snprintf(name, sizeof(name), "%smixer_weight", prefix);
  t = ggml_get_tensor(w->file.tensors, name);
  if (!t || t->ne[0] != 7 || t->ne[1] != 1 || t->ne[2] != channels ||
      t->ne[3] != 1 || (t->type != GGML_TYPE_F16 && t->type != GGML_TYPE_F32))
    return 0;
  block->mixer.kernel = t;
  snprintf(name, sizeof(name), "%sffn_linear1", prefix);
  block->expand = ailo_vv_matrix(w, name, channels, 4 * channels);
  snprintf(name, sizeof(name), "%sffn_linear2", prefix);
  block->reduce = ailo_vv_matrix(w, name, 4 * channels, channels);
  return block->expand && block->reduce;
}

static int pack_upsampling(ailo_vv_decoder *dec) {
  enum { TILE = 32 };
  struct ggml_init_params params;
  struct ggml_tensor *source, *packed;
  float row[TILE], *out;
  size_t rows, channels, i, channel, r, start, count;
  const char *data;

  params.mem_size = 1024;
  params.mem_buffer = NULL;
  params.no_alloc = false;
  for (i = 0; i < AILO_VV_DECODER_STAGES - 1; ++i) {
    source = dec->up[i].kernel;
    params.mem_size +=
        ggml_tensor_overhead() + 64 + ggml_nelements(source) * sizeof(float);
  }
  dec->packed = ggml_init(params);
  if (!dec->packed)
    return 0;

  /* The GGML transposed convolution CPU op packs these weights on every
   * call. Save the same float coefficients in dot-product order once. */
  for (i = 0; i < AILO_VV_DECODER_STAGES - 1; ++i) {
    source = dec->up[i].kernel;
    rows = (size_t)(source->ne[0] * source->ne[1]);
    channels = (size_t)source->ne[2];
    packed = ggml_new_tensor_2d(dec->packed, GGML_TYPE_F32, channels, rows);
    out = packed->data;
    for (start = 0; start < rows; start += TILE) {
      count = rows - start < TILE ? rows - start : TILE;
      for (channel = 0; channel < channels; ++channel) {
        data = (const char *)source->data + channel * source->nb[2] +
               start * source->nb[0];
        if (source->type == GGML_TYPE_F16)
          ggml_fp16_to_fp32_row((const ggml_fp16_t *)data, row, count);
        else
          memcpy(row, data, count * sizeof(float));
        for (r = 0; r < count; ++r)
          out[(start + r) * channels + channel] = row[r];
      }
    }
    dec->up[i].kernel = packed;
  }
  return 1;
}

int ailo_vv_decoder_load(ailo_vv_decoder *dec, const ailo_vv_weights *w) {
  struct ggml_tensor *scale, *bias;
  int stage, block, channels, i = 0;
  char name[64];

  if (!load_conv(&dec->stem, w, "at.dec.stem", 7, AILO_VV_LATENT, 2048, 2048) ||
      !load_conv(&dec->head, w, "at.dec.head", 7, 32, 1, 1))
    return 0;
  channels = 2048;
  for (stage = 0; stage < AILO_VV_DECODER_STAGES; ++stage) {
    if (stage) {
      channels /= 2;
      snprintf(name, sizeof(name), "at.dec.up_%d", stage);
      if (!load_conv(&dec->up[stage - 1], w, name, 2 * up_stride[stage - 1],
                     channels, 2 * channels, channels))
        return 0;
    }
    for (block = 0; block < stage_depth[stage]; ++block)
      if (!load_block(&dec->blocks[i++], w, stage, block, channels))
        return 0;
  }
  scale = ailo_vv_vector(w, "speech.scaling", 1);
  bias = ailo_vv_vector(w, "speech.bias", 1);
  if (!scale || !bias)
    return 0;
  dec->scale = *(const float *)scale->data;
  dec->bias = *(const float *)bias->data;
  return dec->scale > FLT_MIN && dec->scale <= FLT_MAX &&
         dec->bias >= -FLT_MAX && dec->bias <= FLT_MAX && pack_upsampling(dec);
}

int ailo_vv_decode_open(ailo_vv_decode_state *state, ggml_backend_t backend) {
  return ailo_vv_work_open(&state->work, backend);
}

void ailo_vv_decode_close(ailo_vv_decode_state *state) {
  int i;
  for (i = 0; i < AILO_VV_DECODER_CACHES; ++i)
    free(state->cache[i].history);
  ailo_vv_work_close(&state->work);
}

static struct ggml_tensor *slice_time(struct ggml_context *ctx,
                                      struct ggml_tensor *tensor, int start,
                                      int length) {
  return ggml_view_2d(ctx, tensor, length, tensor->ne[1], tensor->nb[1],
                      start * tensor->nb[0]);
}

static struct ggml_tensor *to_channels(struct ggml_context *ctx,
                                       struct ggml_tensor *x) {
  return ggml_cont(ctx, ggml_transpose(ctx, x));
}

static struct ggml_tensor *channel_vector(struct ggml_context *ctx,
                                          struct ggml_tensor *weight) {
  return ggml_reshape_2d(ctx, weight, 1, weight->ne[0]);
}

struct ggml_tensor *ailo_vv_overlap_add(struct ggml_context *ctx,
                                        struct ggml_tensor *weights,
                                        struct ggml_tensor *with_history,
                                        int stride, int frames) {
  const int channels = (int)(weights->ne[1] / (2 * stride));
  struct ggml_tensor *taps, *head, *tail, *output;
  size_t channel_stride;

  /* Kernel length is exactly two hops, so each output hop is the sum of
   * the current input head and the preceding input tail. */
  taps = ggml_mul_mat(ctx, weights, to_channels(ctx, with_history));
  channel_stride = 2 * stride * taps->nb[0];
  head = ggml_view_3d(ctx, taps, stride, channels, frames, channel_stride,
                      taps->nb[1], taps->nb[1]);
  tail = ggml_view_3d(ctx, taps, stride, channels, frames, channel_stride,
                      taps->nb[1], stride * taps->nb[0]);
  output = ggml_permute(ctx, ggml_add(ctx, tail, head), 0, 2, 1, 3);
  return ggml_cont_2d(ctx, output, frames * stride, channels);
}

static struct ggml_tensor *causal_conv(ailo_vv_work *work,
                                       ailo_vv_conv_state *state,
                                       struct ggml_tensor *x,
                                       const ailo_vv_conv *w, int depthwise,
                                       int transpose_stride) {
  struct ggml_context *ctx = work->context;
  struct ggml_tensor *with_history, *y, *kernel;
  const int taps = (int)w->kernel->ne[0];
  const int length = (int)x->ne[0];
  const int history = transpose_stride ? 1 : taps - 1;

  /* Retain the minimum left context per convolution across every decoder
   * call. Transposed convolution emits only the new input's time range. */
  state->prefix = ggml_new_tensor_2d(ctx, GGML_TYPE_F32, history, x->ne[1]);
  if (!state->history)
    state->history = calloc((size_t)history * (size_t)x->ne[1], sizeof(float));
  if (!state->history)
    return NULL;
  ggml_set_input(state->prefix);
  with_history = ggml_concat(ctx, state->prefix, x, 0);
  state->tail = ggml_cont(ctx, slice_time(ctx, with_history, length, history));
  ggml_set_output(state->tail);

  kernel = w->kernel;
  if (transpose_stride) {
    y = ailo_vv_overlap_add(ctx, kernel, with_history, transpose_stride,
                            length);
  } else {
    if (kernel->type != GGML_TYPE_F16)
      kernel = ggml_cast(ctx, kernel, GGML_TYPE_F16);
    if (depthwise)
      y = ggml_conv_1d_dw(ctx, kernel, with_history, 1, 0, 1);
    else
      y = ggml_conv_1d(ctx, kernel, with_history, 1, 0, 1);
  }
  return ggml_add(ctx, y, channel_vector(ctx, w->bias));
}

static struct ggml_tensor *decoder_block(ailo_vv_work *work,
                                         ailo_vv_conv_state *cache,
                                         struct ggml_tensor *x,
                                         const ailo_vv_dec_block *w) {
  struct ggml_context *ctx = work->context;
  struct ggml_tensor *h;

  h = ailo_vv_norm(ctx, to_channels(ctx, x), w->norm, 1.0e-5f);
  h = causal_conv(work, cache, to_channels(ctx, h), &w->mixer, 1, 0);
  if (!h)
    return NULL;
  x = ggml_add(ctx, x, ggml_mul(ctx, h, channel_vector(ctx, w->mix_scale)));
  h = ailo_vv_norm(ctx, to_channels(ctx, x), w->ffn_norm, 1.0e-5f);
  h = ailo_vv_linear(ctx, w->expand, h, w->expand_bias);
  h = ailo_vv_linear(ctx, w->reduce, ggml_gelu(ctx, h), w->reduce_bias);
  h = to_channels(ctx, ggml_mul(ctx, h, w->ffn_scale));
  return ggml_add(ctx, x, h);
}

static int build_decoder(ailo_vv_decode_state *state,
                         const ailo_vv_decoder *dec, int frames) {
  ailo_vv_work *work = &state->work;
  struct ggml_context *ctx = work->context;
  struct ggml_tensor *h;
  int stage, block, i = 0, c = 0;

  ailo_vv_work_graph(work);
  state->latent =
      ggml_new_tensor_2d(ctx, GGML_TYPE_F32, frames, AILO_VV_LATENT);
  ggml_set_input(state->latent);
  h = causal_conv(work, &state->cache[c++], state->latent, &dec->stem, 0, 0);
  for (stage = 0; h && stage < AILO_VV_DECODER_STAGES; ++stage) {
    if (stage)
      h = causal_conv(work, &state->cache[c++], h, &dec->up[stage - 1], 0,
                      up_stride[stage - 1]);
    for (block = 0; h && block < stage_depth[stage]; ++block)
      h = decoder_block(work, &state->cache[c++], h, &dec->blocks[i++]);
  }
  if (!h)
    return 0;
  h = causal_conv(work, &state->cache[c++], h, &dec->head, 0, 0);
  if (!h)
    return 0;
  state->output = h;
  ggml_set_output(h);
  ggml_build_forward_expand(work->graph, h);
  for (i = 0; i < c; ++i)
    ggml_build_forward_expand(work->graph, state->cache[i].tail);
  if (!ailo_vv_work_allocate(work))
    return 0;
  state->graph_frames = frames;
  return 1;
}

int ailo_vv_decode(ailo_vv_decode_state *state, const ailo_vv_decoder *dec,
                   const float *latent, int frames, float *pcm) {
  float *packed;
  int i, j;
  ailo_vv_conv_state *entry;

  if (frames <= 0 || frames > AILO_VV_SPEECH_WINDOW)
    return 0;
  if (frames != state->graph_frames && !build_decoder(state, dec, frames))
    return 0;
  packed = state->latent->data;
  for (i = 0; i < AILO_VV_LATENT; ++i)
    for (j = 0; j < frames; ++j)
      packed[i * frames + j] =
          latent[j * AILO_VV_LATENT + i] / dec->scale - dec->bias;
  for (i = 0; i < AILO_VV_DECODER_CACHES; ++i) {
    entry = &state->cache[i];
    ggml_backend_tensor_set(entry->prefix, entry->history, 0,
                            ggml_nbytes(entry->prefix));
  }
  if (!ailo_vv_work_compute(&state->work))
    return 0;
  for (i = 0; i < AILO_VV_DECODER_CACHES; ++i) {
    entry = &state->cache[i];
    ggml_backend_tensor_get(entry->tail, entry->history, 0,
                            ggml_nbytes(entry->tail));
  }
  if (ggml_nelements(state->output) != frames * AILO_VV_AUDIO_FRAME)
    return 0;
  ggml_backend_tensor_get(state->output, pcm, 0, ggml_nbytes(state->output));
  return 1;
}
