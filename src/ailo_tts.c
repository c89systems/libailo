/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/tts.h"
#include "ailo_error_internal.h"
#include "ailo_tts_stream_internal.h"
#include "vox.h"

#include <lonejson.h>
#include <stdlib.h>
#include <string.h>

struct tts_model_state {
  ailo_tts_model shell;
  vox_engine *engine;
  vox_voice *voice;
};

struct tts_stream_state {
  ailo_tts_stream shell;
  vox_session *session;
  ailo_tts_pcm_sink sink;
  void *user;
  int closed;
  size_t tail;
  char input[2049];
  float pcm[1024];
};

static ailo_status vox_error(vox_status status, ailo_error *error) {
  ailo_status code;
  switch (status) {
  case VOX_ERR_CANCELLED:
    code = AILO_CANCELLED;
    break;
  case VOX_ERR_IO:
    code = AILO_IO_FAILED;
    break;
  case VOX_ERR_ARG:
    code = AILO_INVALID_ARGUMENT;
    break;
  case VOX_ERR_OOM:
    code = AILO_NO_MEMORY;
    break;
  case VOX_ERR_UNSUPPORTED:
    code = AILO_UNSUPPORTED;
    break;
  default:
    code = AILO_MODEL_FAILED;
    break;
  }
  return ailo_error_set(error, code, vox_last_error());
}

ailo_status ailo_tts_model_open(const ailo_tts_model_config *config,
                                ailo_tts_model **out, ailo_error *error) {
  struct tts_model_state *model;
  vox_engine_opts options;
  vox_status result;
  ailo_status status;
  char *path = NULL;
  if (out)
    *out = NULL;
  if (!config || !out || (config->speaker && !*config->speaker) ||
      config->threads < 0)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Invalid Kokoro model configuration");
  status = ailo_artifact_acquire(&config->source, &path, error);
  if (status != AILO_OK)
    return status;
  model = calloc(1, sizeof(*model));
  if (!model) {
    ailo_string_free(path);
    return ailo_error_set(error, AILO_NO_MEMORY, "Allocating Kokoro model");
  }
  model->shell.state = model;
  model->shell.close = ailo_tts_model_close;
  vox_engine_opts_default(&options);
  options.device = "cpu";
  options.n_threads = config->threads ? (unsigned)config->threads : 4U;
  result = vox_engine_open(path, &options, &model->engine);
  ailo_string_free(path);
  if (result == VOX_OK &&
      vox_engine_sample_rate(model->engine) != AILO_TTS_SAMPLE_RATE) {
    ailo_tts_model_close(&model->shell);
    return ailo_error_set(error, AILO_MODEL_FAILED,
                          "Kokoro synthesis requires a 24 kHz model");
  }
  if (result == VOX_OK)
    result = vox_voice_from_speaker(
        model->engine, config->speaker ? config->speaker : "af_heart", NULL,
        &model->voice);
  if (result != VOX_OK) {
    status = vox_error(result, error);
    ailo_tts_model_close(&model->shell);
    return status;
  }
  *out = &model->shell;
  ailo_error_clear(error);
  return AILO_OK;
}

void ailo_tts_model_close(ailo_tts_model *self) {
  if (self) {
    struct tts_model_state *model = self->state;
    vox_voice_free(model->voice);
    vox_engine_close(model->engine);
    free(model);
  }
}

struct tts_options {
  char text[128];
  size_t used;
};

static lonejson_status option_bytes(void *user, const void *data, size_t size,
                                    lonejson_error *error) {
  struct tts_options *options = user;
  (void)error;
  if (size > sizeof(options->text) - options->used - 2)
    return LONEJSON_STATUS_IO_ERROR;
  memcpy(options->text + options->used, data, size);
  options->used += size;
  return LONEJSON_STATUS_OK;
}

static ailo_status stream_options(struct tts_options *options, float speed,
                                  ailo_error *error) {
  static const char prefix[] = "{\"markup\":\"off\",\"stream\":{\"commit\":"
                               "\"sentence\",\"idle_ms\":0},\"speed\":";
  lonejson *runtime = lonejson_new(NULL, NULL);
  lonejson_writer writer = {0};
  lonejson_status status;

  if (!runtime)
    return ailo_error_set(error, AILO_NO_MEMORY, "Allocating Kokoro options");
  memcpy(options->text, prefix, sizeof(prefix) - 1);
  options->used = sizeof(prefix) - 1;
  status =
      lonejson_writer_init_sink(runtime, &writer, option_bytes, options, NULL);
  if (status == LONEJSON_STATUS_OK)
    status = lonejson_writer_f64(&writer, speed, NULL);
  if (status == LONEJSON_STATUS_OK)
    status = lonejson_writer_finish(&writer, NULL);
  lonejson_writer_cleanup(&writer);
  lonejson_free(runtime);
  if (status != LONEJSON_STATUS_OK)
    return ailo_error_set(error, AILO_INTERNAL_ERROR,
                          "Encoding Kokoro options");
  options->text[options->used++] = '}';
  options->text[options->used] = '\0';
  return AILO_OK;
}

ailo_status ailo_tts_stream_open(const ailo_tts_model *self,
                                 const ailo_tts_stream_config *config,
                                 ailo_tts_pcm_sink sink, void *user,
                                 ailo_tts_stream **out, ailo_error *error) {
  const struct tts_model_state *model;
  struct tts_stream_state *stream;
  vox_gen_params params;
  struct tts_options options;
  vox_status result;
  ailo_status status;
  float speed = config && config->speed != 0.0f ? config->speed : 1.0f;
  if (out)
    *out = NULL;
  if (!self || !sink || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Kokoro requires a model and a PCM sink");
  if (!(speed >= 0.25f && speed <= 4.0f))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Kokoro speed must be from 0.25 to 4.0");
  status = stream_options(&options, speed, error);
  if (status != AILO_OK)
    return status;
  model = self->state;
  stream = calloc(1, sizeof(*stream));
  if (!stream)
    return ailo_error_set(error, AILO_NO_MEMORY, "Allocating Kokoro stream");
  vox_gen_params_default(&params);
  params.language = "en";
  /* Kokoro uses native sentence commits. Disable idle flushes so a pause
   * mid-word leaves the sentence open. Treat input as plain text. */
  params.extra_json = options.text;
  result = vox_session_create(model->engine, model->voice, &params,
                              &stream->session);
  if (result != VOX_OK) {
    free(stream);
    return vox_error(result, error);
  }
  stream->sink = sink;
  stream->user = user;
  stream->shell.state = stream;
  stream->shell.push = ailo_tts_stream_push;
  stream->shell.finish = ailo_tts_stream_finish;
  stream->shell.close = ailo_tts_stream_close;
  *out = &stream->shell;
  ailo_error_clear(error);
  return AILO_OK;
}

void ailo_tts_stream_close(ailo_tts_stream *self) {
  if (self) {
    struct tts_stream_state *stream = self->state;
    vox_session_free(stream->session);
    free(stream);
  }
}

void ailo_tts_stream_interrupt(ailo_tts_stream *self) {
  struct tts_stream_state *stream = self ? self->state : NULL;
  if (stream)
    vox_session_cancel(stream->session);
}

static ailo_status drain(struct tts_stream_state *stream, vox_status end,
                         ailo_error *error) {
  size_t frames;
  vox_status status;
  int accepted;
  for (;;) {
    status =
        vox_session_pull(stream->session, stream->pcm,
                         sizeof(stream->pcm) / sizeof(*stream->pcm), &frames);
    if (status == end)
      return AILO_OK;
    if (status < 0)
      return vox_error(status, error);
    if (status != VOX_OK || !frames)
      return ailo_error_set(error, AILO_MODEL_FAILED,
                            "Unexpected Kokoro stream status");
    accepted = stream->sink(stream->user, stream->pcm, frames);
    if (accepted == 0)
      return ailo_error_set(error, AILO_CANCELLED, "Kokoro PCM sink cancelled");
    if (accepted < 0)
      return ailo_error_set(error, AILO_SINK_FAILED, "Kokoro PCM sink failed");
  }
}

/* Vox consumes NUL-terminated UTF-8. Keep only a partial scalar across
 * calls and put complete scalars into its native sentence buffer. */
static int utf8_prefix(const char *text, size_t size, size_t *prefix) {
  const unsigned char *p = (const unsigned char *)text;
  size_t i = 0;
  unsigned byte, code, min_code;
  int trail;
  while (i < size) {
    *prefix = i;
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
    while (trail-- > 0) {
      if (i == size)
        return 1;
      byte = p[i++];
      if ((byte & 0xc0) != 0x80)
        return 0;
      code = (code << 6) | (byte & 63);
    }
    if (code < min_code || code > 0x10ffff ||
        (code >= 0xd800 && code <= 0xdfff))
      return 0;
  }
  *prefix = size;
  return 1;
}

ailo_status ailo_tts_stream_push(ailo_tts_stream *self, const char *text,
                                 size_t bytes, ailo_error *error) {
  struct tts_stream_state *stream = self ? self->state : NULL;
  size_t take, size, prefix;
  char saved;
  vox_status result;
  ailo_status status;
  if (!stream || stream->closed || (bytes && !text))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Invalid TTS input");
  while (bytes) {
    take = sizeof(stream->input) - 1 - stream->tail;
    if (take > bytes)
      take = bytes;
    memcpy(stream->input + stream->tail, text, take);
    size = stream->tail + take;
    if (!utf8_prefix(stream->input, size, &prefix)) {
      stream->closed = 1;
      return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                            "TTS input must be UTF-8 without NUL bytes");
    }
    if (prefix) {
      stream->input[size] = '\0';
      saved = stream->input[prefix];
      stream->input[prefix] = '\0';
      result = vox_session_feed_text(stream->session, stream->input);
      stream->input[prefix] = saved;
      status = result == VOX_OK ? drain(stream, VOX_AGAIN, error)
                                : vox_error(result, error);
      if (status != AILO_OK) {
        stream->closed = 1;
        return status;
      }
    }
    stream->tail = size - prefix;
    memmove(stream->input, stream->input + prefix, stream->tail);
    text += take;
    bytes -= take;
  }
  ailo_error_clear(error);
  return AILO_OK;
}

ailo_status ailo_tts_stream_finish(ailo_tts_stream *self, ailo_error *error) {
  struct tts_stream_state *stream = self ? self->state : NULL;
  vox_status result;
  ailo_status status;
  if (!stream || stream->closed)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "TTS stream ended");
  stream->closed = 1;
  if (stream->tail)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "TTS input ends inside a UTF-8 character");
  result = vox_session_end_text(stream->session);
  if (result != VOX_OK)
    return vox_error(result, error);
  status = drain(stream, VOX_DONE, error);
  if (status == AILO_OK)
    ailo_error_clear(error);
  return status;
}
