/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/speech.h"
#include "ailo/audio_capture.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%d: %s\n", __LINE__, #condition);                       \
      abort();                                                                 \
    }                                                                          \
  } while (0)

struct transcript {
  char text[2048];
  size_t used;
  int accept;
};

static int collect(void *user, const void *text, size_t count) {
  struct transcript *output = user;
  CHECK(count > 0);
  CHECK(count < sizeof(output->text) - output->used);
  memcpy(output->text + output->used, text, count);
  output->used += count;
  output->text[output->used] = '\0';
  return output->accept;
}

static void arguments(void) {
  ailo_speech_model_config config = {0};
  ailo_speech_model *model = NULL;
  ailo_speech_stream *stream = NULL;
  ailo_audio_capture *capture = NULL;
  ailo_error error;
  float sample = 0;
  size_t frames = 99;
  CHECK(ailo_speech_model_open(NULL, &model, &error) == AILO_INVALID_ARGUMENT);
  CHECK(model == NULL && error.status == AILO_INVALID_ARGUMENT);
  config.local_path = "/dev/null/ailo-invalid-model";
  CHECK(ailo_speech_model_open(&config, &model, &error) == AILO_MODEL_FAILED);
  CHECK(model == NULL && error.status == AILO_MODEL_FAILED);
  CHECK(ailo_speech_model_backend(NULL) == AILO_BACKEND_AUTO);
  CHECK(ailo_speech_stream_open(NULL, "en-US", collect, NULL, &stream,
                                &error) == AILO_INVALID_ARGUMENT);
  CHECK(stream == NULL);
  CHECK(ailo_speech_stream_push(NULL, NULL, 0, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(ailo_speech_stream_finish(NULL, &error) == AILO_INVALID_ARGUMENT);
  CHECK(ailo_audio_capture_open(NULL, &error) == AILO_INVALID_ARGUMENT);
  CHECK(ailo_audio_capture_open(&capture, &error) == AILO_IO_FAILED);
  CHECK(capture == NULL);
  CHECK(ailo_audio_capture_read(NULL, &sample, 1, &frames, 5, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(frames == 0);
  ailo_speech_model_close(NULL);
  ailo_speech_stream_close(NULL);
  ailo_audio_capture_close(NULL);
}

static void decode(const char *path, ailo_speech_stream *stream,
                   struct transcript *text, size_t chunk,
                   ailo_status expected) {
  float pcm[997];
  size_t count;
  ailo_status status = AILO_OK;
  ailo_error error;
  FILE *file = fopen(path, "rb");
  CHECK(file != NULL);
  CHECK(chunk <= sizeof(pcm) / sizeof(pcm[0]));
  while (status == AILO_OK &&
         (count = fread(pcm, sizeof(float), chunk, file)) > 0)
    status = ailo_speech_stream_push(stream, pcm, count, &error);
  if (status != AILO_OK && status != expected)
    fprintf(stderr, "push: %s\n", error.message);
  CHECK(status == expected && !ferror(file));
  CHECK(text->used > 0);
  if (expected == AILO_OK) {
    CHECK(ailo_speech_stream_finish(stream, &error) == AILO_OK);
    CHECK(strstr(text->text, "your country") != NULL);
    CHECK(strstr(text->text, "<en-US>") == NULL);
  }
  CHECK(ailo_speech_stream_finish(stream, &error) == AILO_INVALID_ARGUMENT);
  CHECK(ailo_speech_stream_push(stream, pcm, 1, &error) ==
        AILO_INVALID_ARGUMENT);
  fclose(file);
}

static void trained(const char *path, const char *pcm,
                    ailo_backend_policy backend) {
  ailo_speech_model_config config;
  struct transcript first = {{0}, 0, 1}, second = {{0}, 0, 1};
  struct transcript cancel = {{0}, 0, 0}, fail = {{0}, 0, -1};
  ailo_speech_model *model;
  ailo_speech_stream *a, *b, *c, *d;
  ailo_error error;
  config.local_path = path;
  config.backend = backend;
  config.threads = 2;
  if (ailo_speech_model_open(&config, &model, &error) != AILO_OK) {
    fprintf(stderr, "model: %s\n", error.message);
    abort();
  }
  CHECK(ailo_speech_model_backend(model) ==
        (backend == AILO_BACKEND_AUTO ? AILO_BACKEND_CPU : backend));
  CHECK(ailo_speech_stream_open(model, "bad-locale", collect, &first, &a,
                                &error) == AILO_INVALID_ARGUMENT);
  CHECK(a == NULL);
  CHECK(ailo_speech_stream_open(model, "en-US", collect, &first, &a, &error) ==
        AILO_OK);
  CHECK(ailo_speech_stream_open(model, "en-US", collect, &second, &b, &error) ==
        AILO_OK);
  CHECK(ailo_speech_stream_open(model, "en-US", collect, &cancel, &c, &error) ==
        AILO_OK);
  CHECK(ailo_speech_stream_open(model, "en-US", collect, &fail, &d, &error) ==
        AILO_OK);
  ailo_speech_model_close(model);
  decode(pcm, a, &first, 137, AILO_OK);
  decode(pcm, b, &second, 997, AILO_OK);
  CHECK(strcmp(first.text, second.text) == 0);
  decode(pcm, c, &cancel, 320, AILO_CANCELLED);
  decode(pcm, d, &fail, 320, AILO_SINK_FAILED);
  ailo_speech_stream_close(a);
  ailo_speech_stream_close(b);
  ailo_speech_stream_close(c);
  ailo_speech_stream_close(d);
  puts(first.text);
}

struct trained_input {
  const char *path;
  const char *pcm;
  ailo_backend_policy backend;
};

static void *train_worker(void *data) {
  const struct trained_input *input = data;
  trained(input->path, input->pcm, input->backend);
  return NULL;
}

int main(int argc, char **argv) {
  if (argc == 1)
    arguments();
  else if (argc == 4) {
    struct trained_input input;
    pthread_t worker;
    pthread_attr_t attributes;
    input.path = argv[1];
    input.pcm = argv[2];
    input.backend = strcmp(argv[3], "vulkan") == 0 ? AILO_BACKEND_VULKAN
                                                   : AILO_BACKEND_AUTO;
    CHECK(pthread_attr_init(&attributes) == 0);
    CHECK(pthread_attr_setstacksize(&attributes, 128 * 1024) == 0);
    CHECK(pthread_create(&worker, &attributes, train_worker, &input) == 0);
    CHECK(pthread_attr_destroy(&attributes) == 0);
    CHECK(pthread_join(worker, NULL) == 0);
  } else
    return 2;
  return 0;
}
