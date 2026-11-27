/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * VibeVoice Realtime graph scheduling derived from LocalAI vibevoice.cpp,
 * copyright (c) 2026 Ettore Di Giacinto. See NOTICES for provenance. */
#define _POSIX_C_SOURCE 200809L
#include "ailo_vibevoice_internal.h"

#include "ailo/tts.h"
#include "ailo_error_internal.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PENDING_BYTES 4096

struct ailo_tts_model {
  ailo_vv_weights weights;
  ailo_vv_file voice;
  ailo_vv_lm lm;
  ailo_vv_head head;
  ailo_vv_decoder decoder;
  struct llama_model *vocabulary;
  const struct llama_vocab *vocab;
  struct ggml_tensor *connect_in, *connect_in_bias, *connect_norm;
  struct ggml_tensor *connect_out, *connect_out_bias;
  struct ggml_tensor *eos_in, *eos_in_bias, *eos_out, *eos_out_bias;
  int threads, steps;
  float guidance;
  ailo_u32 seed;
};

struct ailo_tts_stream {
  const ailo_tts_model *model;
  ailo_vv_work work;
  ailo_vv_kv text, speech, negative;
  ailo_vv_sampler sampler;
  ailo_vv_decode_state decoder;
  ggml_backend_t backend;
  ggml_threadpool_t pool;
  ailo_tts_pcm_sink sink;
  void *user;
  ailo_u32 rng;
  int closed, tokens_in_window, any_text, emitted;
  size_t pending_size;
  char pending[PENDING_BYTES + 1];
  llama_token tokens[PENDING_BYTES + 1], window[AILO_VV_TEXT_WINDOW];
  float embeddings[AILO_VV_TEXT_WINDOW * AILO_VV_HIDDEN];
  float text_hidden[AILO_VV_TEXT_WINDOW * AILO_VV_HIDDEN];
  float latent[AILO_VV_SPEECH_WINDOW * AILO_VV_LATENT];
  float pcm[AILO_VV_SPEECH_WINDOW * AILO_VV_AUDIO_FRAME];
};

static int load_connector(ailo_tts_model *model) {
  const ailo_vv_weights *w = &model->weights;
  const int h = AILO_VV_HIDDEN;

  model->connect_in = ailo_vv_matrix(w, "ac.fc1.weight", AILO_VV_LATENT, h);
  model->connect_in_bias = ailo_vv_vector(w, "ac.fc1.bias", h);
  model->connect_norm = ailo_vv_vector(w, "ac.norm.weight", h);
  model->connect_out = ailo_vv_matrix(w, "ac.fc2.weight", h, h);
  model->connect_out_bias = ailo_vv_vector(w, "ac.fc2.bias", h);
  model->eos_in = ailo_vv_matrix(w, "eos.fc1.weight", h, h);
  model->eos_in_bias = ailo_vv_vector(w, "eos.fc1.bias", h);
  model->eos_out = ailo_vv_matrix(w, "eos.fc2.weight", h, 1);
  model->eos_out_bias = ailo_vv_vector(w, "eos.fc2.bias", 1);
  return model->connect_in && model->connect_in_bias && model->connect_norm &&
         model->connect_out && model->connect_out_bias && model->eos_in &&
         model->eos_in_bias && model->eos_out && model->eos_out_bias;
}

static int load_vocabulary(ailo_tts_model *model, const char *path) {
  struct llama_model_params params = llama_model_default_params();
  char pretokenizer[24];
  int count;

  params.vocab_only = true;
  params.n_gpu_layers = 0;
  model->vocabulary = llama_model_load_from_file(path, params);
  if (!model->vocabulary)
    return 0;
  model->vocab = llama_model_get_vocab(model->vocabulary);
  count = llama_vocab_n_tokens(model->vocab);
  return count > 150000 && count <= AILO_VV_VOCAB_ROWS &&
         llama_vocab_type(model->vocab) == LLAMA_VOCAB_TYPE_BPE &&
         llama_model_meta_val_str(model->vocabulary, "tokenizer.ggml.pre",
                                  pretokenizer, sizeof(pretokenizer)) >= 0 &&
         strcmp(pretokenizer, "qwen2") == 0;
}

ailo_status ailo_tts_model_open(const ailo_tts_model_config *config,
                                ailo_tts_model **out, ailo_error *error) {
  ailo_tts_model *model;
  const char *kind;
  ailo_status status;

  if (out)
    *out = NULL;
  if (!out || !config || !config->model_path || !config->vocab_path ||
      !config->voice_path || config->threads < 0 || config->threads > 64 ||
      config->diffusion_steps < 0 ||
      config->diffusion_steps > AILO_VV_DIFFUSION_MAX_STEPS ||
      (config->guidance != 0.0f &&
       !(config->guidance >= 1.0f && config->guidance <= 5.0f)))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Invalid VibeVoice model configuration");
  model = calloc(1, sizeof(*model));
  if (!model)
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Could not allocate TTS model");
  model->threads = config->threads ? config->threads : 4;
  model->steps = config->diffusion_steps ? config->diffusion_steps : 20;
  model->guidance = config->guidance != 0.0f ? config->guidance : 1.5f;
  model->seed = config->seed;

  status = ailo_vv_file_open(&model->weights.file, config->model_path, error);
  if (status != AILO_OK)
    goto fail;
  kind = ailo_vv_file_str(&model->weights.file, "vibevoice.variant");
  if (!kind || strcmp(kind, "realtime-0.5b") != 0) {
    status = ailo_error_set(error, AILO_MODEL_FAILED,
                            "Expected a VibeVoice Realtime 0.5B GGUF");
    goto fail;
  }
  if (!ailo_vv_weights_vectors_init(&model->weights)) {
    status = ailo_error_set(error, AILO_NO_MEMORY,
                            "Could not allocate VibeVoice weight vectors");
    goto fail;
  }
  if (!ailo_vv_lm_load(&model->lm, &model->weights) ||
      !ailo_vv_head_load(&model->head, &model->weights) ||
      !ailo_vv_decoder_load(&model->decoder, &model->weights) ||
      !load_connector(model)) {
    status =
        ailo_error_set(error, AILO_MODEL_FAILED,
                       "VibeVoice GGUF tensors do not match Realtime 0.5B");
    goto fail;
  }
  status = ailo_vv_file_open(&model->voice, config->voice_path, error);
  if (status != AILO_OK)
    goto fail;
  kind = ailo_vv_file_str(&model->voice, "general.architecture");
  if (!kind || strcmp(kind, "vibevoice-voice") != 0 ||
      !load_vocabulary(model, config->vocab_path)) {
    status = ailo_error_set(error, AILO_MODEL_FAILED,
                            "Expected a VibeVoice preset and Qwen2 vocab GGUF");
    goto fail;
  }
  *out = model;
  ailo_error_clear(error);
  return AILO_OK;
fail:
  ailo_tts_model_close(model);
  return status;
}

void ailo_tts_model_close(ailo_tts_model *model) {
  if (!model)
    return;
  if (model->vocabulary)
    llama_model_free(model->vocabulary);
  if (model->weights.vectors)
    ggml_free(model->weights.vectors);
  if (model->decoder.packed)
    ggml_free(model->decoder.packed);
  ailo_vv_file_close(&model->voice);
  ailo_vv_file_close(&model->weights.file);
  free(model);
}

ailo_status ailo_tts_stream_open(const ailo_tts_model *model,
                                 ailo_tts_pcm_sink sink, void *user,
                                 ailo_tts_stream **out, ailo_error *error) {
  ailo_tts_stream *stream;
  struct ggml_threadpool_params pool_params;
  struct timespec now;

  if (out)
    *out = NULL;
  if (!model || !sink || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "TTS stream requires a model and PCM sink");
  stream = calloc(1, sizeof(*stream));
  if (!stream)
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Could not allocate TTS stream");
  stream->model = model;
  stream->sink = sink;
  stream->user = user;
  stream->rng = model->seed
                    ? model->seed
                    : (ailo_u32)time(NULL) ^ (ailo_u32)(uintptr_t)stream;
  if (!model->seed && !clock_gettime(CLOCK_MONOTONIC, &now))
    stream->rng ^= (ailo_u32)now.tv_nsec;
  if (!stream->rng)
    stream->rng = 1;
  stream->backend = ggml_backend_cpu_init();
  if (!stream->backend)
    goto fail;
  ggml_backend_cpu_set_n_threads(stream->backend, model->threads);
  if (model->threads > 1) {
    ggml_threadpool_params_init(&pool_params, model->threads);
    /* Diffusion submits many small graphs. Keep workers between submissions
     * and park them while text or playback is waiting. */
    pool_params.poll = 0;
    stream->pool = ggml_threadpool_new(&pool_params);
    if (!stream->pool)
      goto fail;
    ggml_backend_cpu_set_threadpool(stream->backend, stream->pool);
  }

  if (!ailo_vv_kv_open(&stream->text, stream->backend, &model->voice,
                       "voice.lm", AILO_VV_TEXT_LAYERS, AILO_VV_CONTEXT, 0) ||
      !ailo_vv_kv_open(&stream->speech, stream->backend, &model->voice,
                       "voice.tts_lm", AILO_VV_SPEECH_LAYERS, AILO_VV_CONTEXT,
                       1) ||
      (model->guidance > 1.0f &&
       !ailo_vv_kv_open(&stream->negative, stream->backend, &model->voice,
                        "voice.neg_tts_lm", AILO_VV_SPEECH_LAYERS,
                        AILO_VV_CONTEXT, 1)) ||
      !ailo_vv_work_open(&stream->work, stream->backend) ||
      !ailo_vv_sampler_open(&stream->sampler, stream->backend, &model->head,
                            model->steps, model->guidance) ||
      !ailo_vv_decode_open(&stream->decoder, stream->backend))
    goto fail;
  *out = stream;
  ailo_error_clear(error);
  return AILO_OK;
fail:
  ailo_tts_stream_close(stream);
  return ailo_error_set(error, AILO_MODEL_FAILED,
                        "Could not initialize VibeVoice CPU session or preset");
}

void ailo_tts_stream_close(ailo_tts_stream *stream) {
  if (!stream)
    return;
  ailo_vv_decode_close(&stream->decoder);
  ailo_vv_sampler_close(&stream->sampler);
  ailo_vv_work_close(&stream->work);
  ailo_vv_kv_close(&stream->negative);
  ailo_vv_kv_close(&stream->speech);
  ailo_vv_kv_close(&stream->text);
  if (stream->backend)
    ggml_backend_free(stream->backend);
  if (stream->pool)
    ggml_threadpool_free(stream->pool);
  free(stream);
}

static int project(ailo_tts_stream *s, const float *input, float *output,
                   int eos) {
  const ailo_tts_model *m = s->model;
  struct ggml_context *ctx = s->work.context;
  struct ggml_tensor *x, *h;

  ailo_vv_work_graph(&s->work);
  x = ggml_new_tensor_1d(ctx, GGML_TYPE_F32,
                         eos ? AILO_VV_HIDDEN : AILO_VV_LATENT);
  ggml_set_input(x);
  if (eos) {
    h = ailo_vv_linear(ctx, m->eos_in, x, m->eos_in_bias);
    h = ailo_vv_linear(ctx, m->eos_out, ggml_relu(ctx, h), m->eos_out_bias);
  } else {
    h = ailo_vv_linear(ctx, m->connect_in, x, m->connect_in_bias);
    h = ailo_vv_norm(ctx, h, m->connect_norm, 1.0e-6f);
    h = ailo_vv_linear(ctx, m->connect_out, h, m->connect_out_bias);
  }
  ggml_set_output(h);
  ggml_build_forward_expand(s->work.graph, h);
  if (!ailo_vv_work_allocate(&s->work))
    return 0;
  ggml_backend_tensor_set(x, input, 0, ggml_nbytes(x));
  if (!ailo_vv_work_compute(&s->work))
    return 0;
  ggml_backend_tensor_get(h, output, 0, ggml_nbytes(h));
  return 1;
}

static void add_type(float *x, int tokens, const float *type) {
  int col, i;
  for (col = 0; col < tokens; ++col)
    for (i = 0; i < AILO_VV_HIDDEN; ++i)
      x[col * AILO_VV_HIDDEN + i] += type[i];
}

static int input_step(ailo_tts_stream *s) {
  const ailo_vv_lm *lm = &s->model->lm;
  const struct ggml_tensor *embedding = lm->embedding;
  const char *row;
  int i, token;
  float *out;

  for (i = 0; i < s->tokens_in_window; ++i) {
    token = s->window[i];
    if (token < 0 || token >= AILO_VV_VOCAB_ROWS)
      return 0;
    row = (const char *)embedding->data + token * embedding->nb[1];
    out = s->embeddings + i * AILO_VV_HIDDEN;
    if (embedding->type == GGML_TYPE_F16)
      ggml_fp16_to_fp32_row((const ggml_fp16_t *)row, out, AILO_VV_HIDDEN);
    else
      memcpy(out, row, AILO_VV_HIDDEN * sizeof(float));
  }
  if (!ailo_vv_lm_step(&s->work, lm, &s->text, 0, s->embeddings,
                       s->tokens_in_window, s->text_hidden))
    return 0;
  add_type(s->text_hidden, s->tokens_in_window, lm->type_embedding[1]);
  return ailo_vv_lm_step(&s->work, lm, &s->speech, 1, s->text_hidden,
                         s->tokens_in_window, NULL);
}

static double uniform(ailo_tts_stream *s) {
  ailo_u32 x = s->rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  s->rng = x;
  return ((double)x + 0.5) / 4294967296.0;
}

static void gaussian(ailo_tts_stream *s, float *latent) {
  double radius, angle;
  int i;
  for (i = 0; i < AILO_VV_LATENT; i += 2) {
    radius = sqrt(-2.0 * log(uniform(s)));
    angle = 6.283185307179586 * uniform(s);
    latent[i] = (float)(radius * cos(angle));
    latent[i + 1] = (float)(radius * sin(angle));
  }
}

static int sample_speech(ailo_tts_stream *s, float *latent) {
  const ailo_vv_lm *lm = &s->model->lm;

  gaussian(s, latent);
  if (!ailo_vv_sample(&s->sampler, latent, s->speech.last_hidden,
                      s->negative.last_hidden) ||
      !project(s, latent, s->embeddings, 0))
    return 0;
  add_type(s->embeddings, 1, lm->type_embedding[0]);
  if (s->model->guidance > 1.0f)
    return ailo_vv_lm_guided(&s->work, lm, &s->speech, &s->negative,
                             s->embeddings);
  return ailo_vv_lm_step(&s->work, lm, &s->speech, 1, s->embeddings, 1, NULL);
}

static ailo_status emit_speech(ailo_tts_stream *s, int offset, int frames,
                               ailo_error *error) {
  int result;
  if (!ailo_vv_decode(&s->decoder, &s->model->decoder,
                      s->latent + offset * AILO_VV_LATENT, frames, s->pcm))
    return ailo_error_set(error, AILO_MODEL_FAILED,
                          "VibeVoice acoustic decoder failed");
  result = s->sink(s->user, s->pcm, (size_t)frames * AILO_VV_AUDIO_FRAME);
  if (result <= 0)
    return ailo_error_set(
        error, result == 0 ? AILO_CANCELLED : AILO_SINK_FAILED,
        result == 0 ? "TTS sink cancelled" : "TTS sink failed");
  s->emitted = 1;
  return AILO_OK;
}

static ailo_status run_window(ailo_tts_stream *s, int final_text, int *ended,
                              ailo_error *error) {
  int frames, emitted = 0;
  float eos;
  ailo_status status;
  const int speech_limit =
      s->speech.capacity - s->speech.used - s->tokens_in_window;
  const int max_frames = speech_limit < AILO_VV_SPEECH_WINDOW
                             ? speech_limit
                             : AILO_VV_SPEECH_WINDOW;

  *ended = 0;
  if (max_frames < 1 || s->text.used + s->tokens_in_window > s->text.capacity ||
      (s->model->guidance > 1.0f &&
       s->negative.used + max_frames > s->negative.capacity))
    return ailo_error_set(error, AILO_CONTEXT_LIMIT,
                          "VibeVoice reached the model context limit");
  if (s->tokens_in_window && !input_step(s))
    goto model_error;
  s->tokens_in_window = 0;

  for (frames = 0; frames < max_frames; ++frames) {
    if (!sample_speech(s, s->latent + frames * AILO_VV_LATENT))
      goto model_error;
    /* An empty input window is normal while a producer is still writing.
     * Only accept model EOS after feeding the explicit turn separator. */
    if (final_text) {
      if (!project(s, s->speech.last_hidden, &eos, 1))
        goto model_error;
      if (eos > 0.0f) {
        ++frames;
        *ended = 1;
        break;
      }
    }
    if (!s->emitted && frames + 1 == AILO_VV_SPEECH_WINDOW / 2 &&
        frames + 1 < max_frames) {
      /* Start playback while the rest of the first window is computing. */
      emitted = frames + 1;
      status = emit_speech(s, 0, emitted, error);
      if (status != AILO_OK)
        return status;
    }
  }
  return emit_speech(s, emitted, frames - emitted, error);
model_error:
  return ailo_error_set(error, AILO_MODEL_FAILED,
                        "VibeVoice CPU graph execution failed");
}

static int ascii_space(unsigned char byte) {
  return byte == ' ' || (byte >= '\t' && byte <= '\r');
}

static size_t stable_prefix(const char *text, size_t end) {
  unsigned char last;
  while (end) {
    while (end && !ascii_space((unsigned char)text[end - 1]))
      --end;
    while (end && ascii_space((unsigned char)text[end - 1]))
      --end;
    if (!end)
      break;
    last = (unsigned char)text[end - 1];
    /* Qwen2 can attach CR/LF directly to punctuation. Keep that group
     * together unless the preceding character clearly ended a word. */
    if ((text[end] != '\r' && text[end] != '\n') ||
        (last >= 'a' && last <= 'z') || (last >= 'A' && last <= 'Z') ||
        (last >= '0' && last <= '9'))
      return end;
  }
  return 0;
}

/* A successful span ends on a safe UTF-8 boundary. The vocabulary accepts
 * arbitrary byte tokens, so validate text before passing it across that API. */
static int valid_utf8(const char *text, size_t size) {
  const unsigned char *p = (const unsigned char *)text;
  size_t i = 0;
  unsigned byte, code, min_code;
  int trail;
  while (i < size) {
    byte = p[i++];
    if (byte > 0 && byte < 128)
      continue;
    if (byte >= 0xc2 && byte <= 0xdf) {
      trail = 1;
      min_code = 0x80;
      code = byte & 31;
    } else if (byte >= 0xe0 && byte <= 0xef) {
      trail = 2;
      min_code = 0x800;
      code = byte & 15;
    } else if (byte >= 0xf0 && byte <= 0xf4) {
      trail = 3;
      min_code = 0x10000;
      code = byte & 7;
    } else {
      return 0;
    }
    if ((size_t)trail > size - i)
      return 0;
    while (trail-- > 0) {
      byte = p[i++];
      if ((byte & 0xc0) != 0x80)
        return 0;
      code = (code << 6) | (byte & 63);
    }
    if (code < min_code || code > 0x10ffff ||
        (code >= 0xd800 && code <= 0xdfff))
      return 0;
  }
  return 1;
}

static ailo_status tokenize(ailo_tts_stream *s, size_t count, int final,
                            ailo_error *error) {
  int n, i, ended;
  ailo_status status;

  if (!valid_utf8(s->pending, count))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "TTS input is not valid UTF-8 text");
  n = llama_tokenize(s->model->vocab, s->pending, (int)count, s->tokens,
                     PENDING_BYTES + 1, false, false);
  if (n < 0)
    return ailo_error_set(error, AILO_MODEL_FAILED, "TTS tokenization failed");
  for (i = 0; i < n; ++i) {
    s->any_text = 1;
    s->window[s->tokens_in_window++] = s->tokens[i];
    if (s->tokens_in_window == AILO_VV_TEXT_WINDOW && (!final || i + 1 < n)) {
      status = run_window(s, 0, &ended, error);
      if (status != AILO_OK)
        return status;
    }
  }
  return AILO_OK;
}

ailo_status ailo_tts_stream_push(ailo_tts_stream *s, const char *text,
                                 size_t bytes, ailo_error *error) {
  size_t take, stable;
  ailo_status status;
  if (!s || s->closed || (bytes && !text))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Invalid TTS input");

  while (bytes) {
    take = PENDING_BYTES - s->pending_size;
    if (take > bytes)
      take = bytes;
    memcpy(s->pending + s->pending_size, text, take);
    text += take;
    bytes -= take;
    s->pending_size += take;

    /* The whitespace run belongs to the following word in Qwen BPE. A
     * sender's write boundary may occur inside that word or a UTF-8 scalar. */
    stable = stable_prefix(s->pending, s->pending_size);
    if (stable) {
      status = tokenize(s, stable, 0, error);
      if (status != AILO_OK) {
        s->closed = 1;
        return status;
      }
      s->pending_size -= stable;
      memmove(s->pending, s->pending + stable, s->pending_size);
    } else if (s->pending_size == PENDING_BYTES) {
      s->closed = 1;
      return ailo_error_set(error, AILO_OUT_OF_RANGE,
                            "TTS text exceeded the pending word limit");
    }
  }
  ailo_error_clear(error);
  return AILO_OK;
}

ailo_status ailo_tts_stream_finish(ailo_tts_stream *s, ailo_error *error) {
  int ended;
  ailo_status status;

  if (!s || s->closed)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "TTS stream ended");
  s->closed = 1;
  while (s->pending_size &&
         ascii_space((unsigned char)s->pending[s->pending_size - 1]))
    --s->pending_size;
  if (!s->pending_size && !s->any_text) {
    ailo_error_clear(error);
    return AILO_OK;
  }
  s->pending[s->pending_size++] = '\n';
  status = tokenize(s, s->pending_size, 1, error);
  if (status != AILO_OK)
    return status;
  do {
    status = run_window(s, 1, &ended, error);
    if (status != AILO_OK)
      return status;
  } while (!ended);
  ailo_error_clear(error);
  return AILO_OK;
}
