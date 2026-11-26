/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/speech.h"
#include "ailo/audio_capture.h"
#include <ctype.h>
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

struct speech_events {
  size_t interims, finals;
  char final_text[2048];
};

static int collect_event(void *user, ailo_speech_event event, const char *text,
                         size_t count) {
  struct speech_events *output = user;
  CHECK(count > 0 && count < sizeof(output->final_text));
  CHECK(text[0] != ' ');
  if (event == AILO_SPEECH_INTERIM)
    ++output->interims;
  else {
    CHECK(event == AILO_SPEECH_FINAL);
    CHECK(output->interims > 0);
    ++output->finals;
    memcpy(output->final_text, text, count);
    output->final_text[count] = '\0';
    CHECK(strstr(output->final_text, "<EOU>") == NULL);
  }
  return 1;
}

static void arguments(void) {
  ailo_speech_model_config config = {0};
  ailo_speech_model *model = NULL;
  ailo_speech_stream *stream = NULL;
  ailo_audio_capture *capture = NULL;
  ailo_speech_punctuation *punctuation = NULL;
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
  CHECK(ailo_speech_punctuation_open(NULL, NULL, &punctuation, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(punctuation == NULL);
  CHECK(ailo_speech_punctuation_apply(NULL, "test", 4, collect, NULL, &error) ==
        AILO_INVALID_ARGUMENT);
  ailo_speech_punctuation_close(NULL);
  CHECK(ailo_speech_stream_open_events(NULL, "en-US", collect_event, NULL,
                                       &stream,
                                       &error) == AILO_INVALID_ARGUMENT);
  CHECK(ailo_speech_stream_open_events_with_vad(
            NULL, "en-US", NULL, collect_event, NULL, &stream, &error) ==
        AILO_INVALID_ARGUMENT);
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
  CHECK(ailo_speech_stream_open_events(model, "en-US", collect_event, NULL, &a,
                                       &error) == AILO_UNSUPPORTED);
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

static void trained_events(const char *path, const char *pcm_path,
                           ailo_backend_policy backend) {
  ailo_speech_model_config config = {0};
  struct speech_events events = {0};
  ailo_speech_model *model;
  ailo_speech_stream *stream;
  ailo_error error;
  float pcm[320];
  const float silence[320] = {0};
  FILE *source = fopen(pcm_path, "rb");
  size_t count, utterance, quiet;
  CHECK(source != NULL);
  config.local_path = path;
  config.backend = backend;
  CHECK(ailo_speech_model_open(&config, &model, &error) == AILO_OK);
  CHECK(ailo_speech_stream_open_events(model, "en-US", collect_event, &events,
                                       &stream, &error) == AILO_OK);
  for (utterance = 1; utterance <= 2; ++utterance) {
    rewind(source);
    while ((count = fread(pcm, sizeof(float), 320, source)) > 0)
      CHECK(ailo_speech_stream_push(stream, pcm, count, &error) == AILO_OK);
    CHECK(!ferror(source));
    for (quiet = 0; quiet < 100; ++quiet)
      CHECK(ailo_speech_stream_push(stream, silence, 320, &error) == AILO_OK);
    CHECK(events.finals == utterance);
    CHECK(strstr(events.final_text, "what you can do for your country") !=
          NULL);
  }
  CHECK(ailo_speech_stream_finish(stream, &error) == AILO_OK);
  CHECK(events.finals == 2);
  ailo_speech_stream_close(stream);

  CHECK(ailo_speech_stream_open_events(model, "en-US", collect_event, &events,
                                       &stream, &error) == AILO_OK);
  ailo_speech_model_close(model);
  rewind(source);
  for (quiet = 0; quiet < 140; ++quiet) {
    count = fread(pcm, sizeof(float), 320, source);
    CHECK(count == 320);
    CHECK(ailo_speech_stream_push(stream, pcm, count, &error) == AILO_OK);
  }
  CHECK(events.finals == 2);
  CHECK(ailo_speech_stream_finish(stream, &error) == AILO_OK);
  CHECK(events.finals == 3 && strstr(events.final_text, "americans"));
  ailo_speech_stream_close(stream);
  fclose(source);
}

static void trained_vad(const char *path, const char *pcm_path,
                        const char *vad_path) {
  ailo_speech_model_config config = {0};
  struct speech_events events = {0};
  ailo_speech_model *model;
  ailo_speech_stream *stream;
  ailo_error error;
  ailo_status native_events;
  float pcm[320];
  const float silence[320] = {0};
  size_t utterance, frame;
  FILE *source = fopen(pcm_path, "rb");
  CHECK(source != NULL);
  config.local_path = path;
  CHECK(ailo_speech_model_open(&config, &model, &error) == AILO_OK);
  native_events = ailo_speech_stream_open_events(model, "en-US", collect_event,
                                                 &events, &stream, &error);
  CHECK(native_events == AILO_OK || native_events == AILO_UNSUPPORTED);
  ailo_speech_stream_close(stream);
  CHECK(ailo_speech_stream_open_events_with_vad(
            model, "en-US", "/dev/null/ailo-invalid-vad", collect_event,
            &events, &stream, &error) == AILO_MODEL_FAILED);
  CHECK(stream == NULL);
  CHECK(ailo_speech_stream_open_events_with_vad(model, "en-US", vad_path,
                                                collect_event, &events, &stream,
                                                &error) == AILO_OK);
  ailo_speech_model_close(model);
  for (utterance = 0; utterance < 3; ++utterance) {
    rewind(source);
    for (frame = 0; frame < 140; ++frame) {
      CHECK(fread(pcm, sizeof(float), 320, source) == 320);
      CHECK(ailo_speech_stream_push(stream, pcm, 320, &error) == AILO_OK);
    }
    /* With no native EOU event, only the detector can commit this text. */
    if (native_events == AILO_UNSUPPORTED)
      CHECK(events.finals == utterance);
    for (frame = 0; frame < 150; ++frame)
      CHECK(ailo_speech_stream_push(stream, silence, 320, &error) == AILO_OK);
    CHECK(events.finals == utterance + 1);
    CHECK(strstr(events.final_text, "my fellow American") != NULL);
  }
  CHECK(ailo_speech_stream_finish(stream, &error) == AILO_OK);
  CHECK(events.finals == 3);
  ailo_speech_stream_close(stream);
  fclose(source);
}

static void trained_punctuation(const char *path, const char *vocab) {
  static const char speech[] =
      "and so my fellow americans ask not what your country can do for you "
      "ask what you can do for your country";
  static const char expected[] =
      "And so, my fellow Americans, ask not what your country can do for you. "
      "Ask what you can do for your country.";
  static const char question[] = "yes i checked the logs did you restart the "
                                 "service if not we can do it now";
  ailo_speech_punctuation *model;
  ailo_error error;
  struct transcript out = {{0}, 0, 1};
  char long_text[1680];
  size_t next, at;
  int i;
  ailo_status status =
      ailo_speech_punctuation_open(path, vocab, &model, &error);
  if (status != AILO_OK)
    fprintf(stderr, "punctuation: %s\n", error.message);
  CHECK(status == AILO_OK);
  for (i = 0; i < 2; ++i) {
    out.used = 0;
    status = ailo_speech_punctuation_apply(model, speech, sizeof(speech) - 1,
                                           collect, &out, &error);
    if (status != AILO_OK || strcmp(out.text, expected) != 0)
      fprintf(stderr, "punctuation: %s [%s]\n", error.message, out.text);
    CHECK(status == AILO_OK && strcmp(out.text, expected) == 0);
  }
  out.used = 0;
  CHECK(ailo_speech_punctuation_apply(model, question, sizeof(question) - 1,
                                      collect, &out, &error) == AILO_OK);
  CHECK(strcmp(out.text,
               "Yes, I checked the logs. Did you restart the service? If not, "
               "we can do it now.") == 0);
  for (at = 0; at < sizeof(long_text); at += 12)
    memcpy(long_text + at, "hello world ", 12);
  out.used = 0;
  CHECK(ailo_speech_punctuation_apply(model, long_text, sizeof(long_text),
                                      collect, &out, &error) == AILO_OK);
  for (at = 0, next = 0; at < out.used; ++at)
    if (strchr(".,?-:", out.text[at]) == NULL) {
      CHECK(next < sizeof(long_text));
      CHECK(tolower((unsigned char)out.text[at]) == long_text[next++]);
    }
  CHECK(next == sizeof(long_text));
  out.used = 0;
  out.accept = 0;
  CHECK(ailo_speech_punctuation_apply(model, speech, sizeof(speech) - 1,
                                      collect, &out, &error) == AILO_CANCELLED);
  CHECK(strcmp(out.text, expected) == 0);
  CHECK(ailo_speech_punctuation_apply(
            model, speech, AILO_SPEECH_UTTERANCE_MAX_BYTES + 1, collect, &out,
            &error) == AILO_INVALID_ARGUMENT);
  ailo_speech_punctuation_close(model);
}

struct trained_input {
  const char *path;
  const char *pcm;
  ailo_backend_policy backend;
  const char *mode;
  const char *vad;
};

static void *train_worker(void *data) {
  const struct trained_input *input = data;
  if (strcmp(input->mode, "events") == 0)
    trained_events(input->path, input->pcm, input->backend);
  else if (input->vad)
    trained_vad(input->path, input->pcm, input->vad);
  else if (strcmp(input->mode, "punctuation") == 0)
    trained_punctuation(input->path, input->pcm);
  else
    trained(input->path, input->pcm, input->backend);
  return NULL;
}

int main(int argc, char **argv) {
  if (argc == 1)
    arguments();
  else if (argc == 4 ||
           (argc == 5 && (strcmp(argv[4], "events") == 0 ||
                          strcmp(argv[4], "punctuation") == 0)) ||
           (argc == 6 && strcmp(argv[4], "vad") == 0)) {
    struct trained_input input;
    pthread_t worker;
    pthread_attr_t attributes;
    input.path = argv[1];
    input.pcm = argv[2];
    input.mode = argc >= 5 ? argv[4] : "";
    input.vad = argc == 6 ? argv[5] : NULL;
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
