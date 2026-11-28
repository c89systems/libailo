/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/tts.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>

static int attempts;

int __real_pthread_create(pthread_t *, const pthread_attr_t *,
                          void *(*)(void *), void *);

int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
                          void *(*start)(void *), void *arg) {
  /* Fail after one worker starts so the runtime must join it on error. */
  if (++attempts == 2)
    return EAGAIN;
  return __real_pthread_create(thread, attr, start, arg);
}

int main(int argc, char **argv) {
  ailo_tts_model_config config = {0};
  ailo_tts_model *model = NULL;
  ailo_error error;
  if (argc != 2)
    return 2;
  config.source.local_path = argv[1];
  config.threads = 4;
  if (ailo_tts_model_open(&config, &model, &error) != AILO_MODEL_FAILED ||
      model || attempts != 2) {
    ailo_tts_model_close(model);
    fputs("Partial worker startup did not return an error\n", stderr);
    return 1;
  }
  config.threads = 1;
  if (ailo_tts_model_open(&config, &model, &error) != AILO_OK) {
    fprintf(stderr, "Model could not reopen: %s\n", error.message);
    return 1;
  }
  ailo_tts_model_close(model);
  return 0;
}
