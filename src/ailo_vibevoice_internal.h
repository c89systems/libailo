/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_VIBEVOICE_INTERNAL_H
#define AILO_VIBEVOICE_INTERNAL_H

#include "ailo_vibevoice_ggml.h"

#include "ailo/base.h"

/* Realtime 0.5B model layout. No other VibeVoice graph uses this layout. */
#define AILO_VV_TEXT_WINDOW 5
#define AILO_VV_SPEECH_WINDOW 6
#define AILO_VV_HIDDEN 896
#define AILO_VV_HEADS 14
#define AILO_VV_KV_HEADS 2
#define AILO_VV_HEAD_SIZE 64
#define AILO_VV_LATENT 64
#define AILO_VV_TEXT_LAYERS 4
#define AILO_VV_SPEECH_LAYERS 20
#define AILO_VV_CONTEXT 8192
#define AILO_VV_VOCAB_ROWS 151936
#define AILO_VV_FFN 4864
#define AILO_VV_KV_WIDTH (AILO_VV_HEAD_SIZE * AILO_VV_KV_HEADS)
#define AILO_VV_GRAPH_NODES 4096

typedef struct ailo_vv_file {
  void *map;
  size_t size;
  struct gguf_context *metadata;
  struct ggml_context *tensors;
  ggml_backend_buffer_t buffer;
} ailo_vv_file;

/* Caller initializes the handle to zero. Weight files are caller-owned,
 * trusted GGUFs and must remain unchanged while a session uses them. */
ailo_status ailo_vv_file_open(ailo_vv_file *, const char *, ailo_error *);
void ailo_vv_file_close(ailo_vv_file *);
int ailo_vv_file_i32(const ailo_vv_file *, const char *, int fallback);
float ailo_vv_file_f32(const ailo_vv_file *, const char *, float fallback);
const char *ailo_vv_file_str(const ailo_vv_file *, const char *);

typedef struct ailo_vv_weights {
  ailo_vv_file file;
  struct ggml_context *vectors;
} ailo_vv_weights;

/* Matrices can remain in checkpoint precision. Promote small vectors used
 * with F32 activations once at load time. */
struct ggml_tensor *ailo_vv_matrix(const ailo_vv_weights *, const char *,
                                   int columns, int rows);
struct ggml_tensor *ailo_vv_vector(const ailo_vv_weights *, const char *,
                                   int columns);
int ailo_vv_weights_vectors_init(ailo_vv_weights *);

typedef struct ailo_vv_work {
  ggml_backend_t backend;
  ggml_gallocr_t allocator;
  struct ggml_context *context;
  struct ggml_cgraph *graph;
} ailo_vv_work;

int ailo_vv_work_open(ailo_vv_work *, ggml_backend_t);
void ailo_vv_work_close(ailo_vv_work *);
void ailo_vv_work_graph(ailo_vv_work *);
int ailo_vv_work_allocate(ailo_vv_work *);
int ailo_vv_work_compute(ailo_vv_work *);
struct ggml_tensor *ailo_vv_linear(struct ggml_context *, struct ggml_tensor *,
                                   struct ggml_tensor *, struct ggml_tensor *);
struct ggml_tensor *ailo_vv_norm(struct ggml_context *, struct ggml_tensor *,
                                 struct ggml_tensor *, float);

typedef struct ailo_vv_layer {
  struct ggml_tensor *attention_norm, *query, *query_bias, *key, *key_bias;
  struct ggml_tensor *value, *value_bias, *projection;
  struct ggml_tensor *ffn_norm, *gate, *up, *down;
} ailo_vv_layer;

typedef struct ailo_vv_lm {
  ailo_vv_layer input[AILO_VV_TEXT_LAYERS], speech[AILO_VV_SPEECH_LAYERS];
  struct ggml_tensor *embedding, *output_norm;
  float type_embedding[2][AILO_VV_HIDDEN];
  float rope_theta, norm_eps;
} ailo_vv_lm;

typedef struct ailo_vv_kv {
  struct ggml_context *context;
  ggml_backend_buffer_t buffer;
  struct ggml_tensor *key[AILO_VV_SPEECH_LAYERS];
  struct ggml_tensor *value[AILO_VV_SPEECH_LAYERS];
  int used, capacity;
  float *last_hidden;
} ailo_vv_kv;

int ailo_vv_lm_load(ailo_vv_lm *, const ailo_vv_weights *);
int ailo_vv_kv_open(ailo_vv_kv *, ggml_backend_t, const ailo_vv_file *,
                    const char *prefix, int layers, int capacity,
                    int load_hidden);
void ailo_vv_kv_close(ailo_vv_kv *);
int ailo_vv_lm_step(ailo_vv_work *, const ailo_vv_lm *, ailo_vv_kv *,
                    int speech, const float *, int columns, float *);
int ailo_vv_lm_guided(ailo_vv_work *, const ailo_vv_lm *, ailo_vv_kv *,
                      ailo_vv_kv *, const float *);

#define AILO_VV_DIFFERENTIAL_LAYERS 4
#define AILO_VV_TIME_WIDTH 256
#define AILO_VV_DIFFUSION_MAX_STEPS 40

typedef struct ailo_vv_head_layer {
  struct ggml_tensor *norm, *gate, *up, *down, *modulation;
} ailo_vv_head_layer;

typedef struct ailo_vv_head {
  struct ggml_tensor *noisy, *condition, *time_in, *time_out;
  struct ggml_tensor *final_modulation, *final_projection;
  ailo_vv_head_layer layers[AILO_VV_DIFFERENTIAL_LAYERS];
} ailo_vv_head;

typedef struct ailo_vv_step {
  float a, sigma, carry, predict, correct;
  float time_embedding[AILO_VV_TIME_WIDTH];
} ailo_vv_step;

typedef struct ailo_vv_sampler {
  ailo_vv_work work;
  struct ggml_tensor *noisy, *condition, *time, *prediction;
  ailo_vv_step *schedule;
  int steps;
  float guidance;
} ailo_vv_sampler;

int ailo_vv_head_load(ailo_vv_head *, const ailo_vv_weights *);
int ailo_vv_sampler_open(ailo_vv_sampler *, ggml_backend_t,
                         const ailo_vv_head *, int steps, float guidance);
void ailo_vv_sampler_close(ailo_vv_sampler *);
int ailo_vv_sample(ailo_vv_sampler *, float *latent, const float *condition,
                   const float *negative);

#define AILO_VV_AUDIO_FRAME 3200
#define AILO_VV_DECODER_STAGES 7
#define AILO_VV_DECODER_BLOCKS 26
#define AILO_VV_DECODER_CACHES                                                 \
  (AILO_VV_DECODER_STAGES + AILO_VV_DECODER_BLOCKS + 1)

typedef struct ailo_vv_conv {
  struct ggml_tensor *kernel, *bias;
} ailo_vv_conv;

typedef struct ailo_vv_dec_block {
  struct ggml_tensor *norm, *mix_scale, *ffn_norm, *ffn_scale;
  struct ggml_tensor *expand, *expand_bias, *reduce, *reduce_bias;
  ailo_vv_conv mixer;
} ailo_vv_dec_block;

typedef struct ailo_vv_decoder {
  ailo_vv_conv stem, up[AILO_VV_DECODER_STAGES - 1], head;
  ailo_vv_dec_block blocks[AILO_VV_DECODER_BLOCKS];
  struct ggml_context *packed;
  float scale, bias;
} ailo_vv_decoder;

typedef struct ailo_vv_conv_state {
  struct ggml_tensor *prefix, *tail;
  float *history;
} ailo_vv_conv_state;

typedef struct ailo_vv_decode_state {
  ailo_vv_work work;
  ailo_vv_conv_state cache[AILO_VV_DECODER_CACHES];
  struct ggml_tensor *latent, *output;
  int graph_frames;
} ailo_vv_decode_state;

int ailo_vv_decoder_load(ailo_vv_decoder *, const ailo_vv_weights *);
int ailo_vv_decode_open(ailo_vv_decode_state *, ggml_backend_t);
void ailo_vv_decode_close(ailo_vv_decode_state *);
int ailo_vv_decode(ailo_vv_decode_state *, const ailo_vv_decoder *,
                   const float *, int frames, float *);
struct ggml_tensor *ailo_vv_overlap_add(struct ggml_context *,
                                        struct ggml_tensor *packed,
                                        struct ggml_tensor *with_history,
                                        int stride, int frames);

#endif
