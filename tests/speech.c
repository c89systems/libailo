/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/speech.h"
#include "ailo/audio_capture.h"
#include "ailo/speech_receiver.h"
#include <ctype.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

struct speaker_turns {
  size_t samples, first_preview, finals, changes, overlaps;
  unsigned speakers, last_speaker;
};

static int collect_turn(void *user, ailo_speech_event event, unsigned speaker,
                        unsigned flags, const char *text, size_t count) {
  struct speaker_turns *turns = user;
  CHECK(speaker <= 8 && (flags & ~AILO_SPEECH_TURN_OVERLAP) == 0);
  CHECK(count > 0 && count <= AILO_SPEECH_UTTERANCE_MAX_BYTES);
  if (event == AILO_SPEECH_INTERIM) {
    if (speaker && turns->first_preview == 0)
      turns->first_preview = turns->samples;
    return 1;
  }
  CHECK(event == AILO_SPEECH_FINAL);
  ++turns->finals;
  if (flags & AILO_SPEECH_TURN_OVERLAP)
    ++turns->overlaps;
  if (speaker) {
    turns->speakers |= 1U << (speaker - 1);
    if (speaker != turns->last_speaker) {
      ++turns->changes;
      turns->last_speaker = speaker;
    }
  }
  printf("[speaker %u flags %u] %.*s\n", speaker, flags, (int)count, text);
  return 1;
}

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
  ailo_speech_receiver_config receiver_config =
      ailo_speech_receiver_default_config();
  ailo_speech_receiver *receiver = NULL;
  ailo_speech_model *model = NULL;
  ailo_speech_stream *stream = NULL;
  ailo_audio_capture *capture = NULL;
  ailo_speech_punctuation *punctuation = NULL;
  ailo_error error;
  float sample = 0;
  size_t frames = 99;
#if defined(__APPLE__)
  const ailo_status capture_unavailable = AILO_UNSUPPORTED;
#else
  const ailo_status capture_unavailable = AILO_IO_FAILED;
#endif
  CHECK(ailo_speech_model_open(NULL, &model, &error) == AILO_INVALID_ARGUMENT);
  CHECK(!receiver_config.offline && receiver_config.enable_vad);
  CHECK(receiver_config.input == AILO_SPEECH_INPUT_PCM);
  CHECK(ailo_speech_receiver_poll(NULL, 0, &error) == AILO_INVALID_ARGUMENT);
  receiver_config.enable_punctuation = 1;
  CHECK(ailo_speech_receiver_new(&receiver_config, collect_turn, NULL,
                                 &receiver, &error) == AILO_INVALID_ARGUMENT);
  CHECK(receiver == NULL);
  ailo_speech_receiver_destroy(NULL);
  CHECK(model == NULL && error.status == AILO_INVALID_ARGUMENT);
  config.source.local_path = "/dev/null/ailo-invalid-model";
  CHECK(ailo_speech_model_open(&config, &model, &error) == AILO_IO_FAILED);
  CHECK(model == NULL && error.status == AILO_IO_FAILED);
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
  CHECK(ailo_audio_capture_open_playback(NULL, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(ailo_speech_stream_open_turns(NULL, NULL, collect_turn, NULL, &stream,
                                      &error) == AILO_INVALID_ARGUMENT);
  CHECK(stream == NULL);
  CHECK(ailo_audio_capture_open(&capture, &error) == capture_unavailable);
  CHECK(capture == NULL);
  CHECK(ailo_audio_capture_open_playback(&capture, &error) ==
        capture_unavailable);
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
    status = stream->push(stream, pcm, count, &error);
  if (status != AILO_OK && status != expected)
    fprintf(stderr, "push: %s\n", error.message);
  CHECK(status == expected && !ferror(file));
  CHECK(text->used > 0);
  if (expected == AILO_OK) {
    CHECK(stream->finish(stream, &error) == AILO_OK);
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
  ailo_speech_model_config config = {0};
  struct transcript first = {{0}, 0, 1}, second = {{0}, 0, 1};
  struct transcript cancel = {{0}, 0, 0}, fail = {{0}, 0, -1};
  ailo_speech_model *model;
  ailo_speech_stream *a, *b, *c, *d;
  ailo_error error;
  config.source.local_path = path;
  config.backend = backend;
  config.threads = 2;
  if (ailo_speech_model_open(&config, &model, &error) != AILO_OK) {
    fprintf(stderr, "model: %s\n", error.message);
    abort();
  }
  CHECK(ailo_speech_model_backend(model) ==
        (backend == AILO_BACKEND_AUTO ? AILO_BACKEND_CPU : backend));
  CHECK(model->backend(model) == ailo_speech_model_backend(model));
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
  model->close(model);
  decode(pcm, a, &first, 137, AILO_OK);
  decode(pcm, b, &second, 997, AILO_OK);
  CHECK(strcmp(first.text, second.text) == 0);
  decode(pcm, c, &cancel, 320, AILO_CANCELLED);
  decode(pcm, d, &fail, 320, AILO_SINK_FAILED);
  a->close(a);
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
  config.source.local_path = path;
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
  config.source.local_path = path;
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

static double monotonic_seconds(void) {
  struct timespec now;
  CHECK(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
  return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static void trained_turns(const char *path, const char *pcm_path,
                          ailo_backend_policy backend, const char *diarization,
                          const char *vad, unsigned expected_changes) {
  ailo_speech_model_config model_config = {0};
  ailo_speech_turn_config config = {0};
  struct speaker_turns turns = {0};
  ailo_speech_model *model;
  ailo_speech_stream *stream;
  ailo_error error;
  ailo_status status;
  float pcm[640];
  size_t count;
  double start;
  FILE *source = fopen(pcm_path, "rb");
  CHECK(source != NULL);
  model_config.source.local_path = path;
  model_config.backend = backend;
  CHECK(ailo_speech_model_open(&model_config, &model, &error) == AILO_OK);
  config.language = "en-US";
  config.diarization_path = path;
  CHECK(ailo_speech_stream_open_turns(model, &config, collect_turn, &turns,
                                      &stream, &error) == AILO_MODEL_FAILED);
  CHECK(stream == NULL);
  config.diarization_path = diarization;
  config.vad_path = vad;
  status = ailo_speech_stream_open_turns(model, &config, collect_turn, &turns,
                                         &stream, &error);
  if (status != AILO_OK)
    fprintf(stderr, "%s\n", error.message);
  CHECK(status == AILO_OK);
  ailo_speech_model_close(model);
  start = monotonic_seconds();
  while ((count = fread(pcm, sizeof(float), 640, source)) > 0) {
    turns.samples += count;
    status = ailo_speech_stream_push(stream, pcm, count, &error);
    if (status != AILO_OK)
      fprintf(stderr, "%s\n", error.message);
    CHECK(status == AILO_OK);
  }
  CHECK(!ferror(source));
  CHECK(turns.first_preview > 0 &&
        turns.first_preview < 3 * AILO_SPEECH_SAMPLE_RATE);
  CHECK(turns.finals > 0);
  CHECK(ailo_speech_stream_finish(stream, &error) == AILO_OK);
  printf("First attributed preview at %.3fs audio. Processed %.2fs audio in "
         "%.2fs.\n",
         (double)turns.first_preview / AILO_SPEECH_SAMPLE_RATE,
         (double)turns.samples / AILO_SPEECH_SAMPLE_RATE,
         monotonic_seconds() - start);
  fflush(stdout);
  CHECK((turns.speakers & 3) == 3);
  if (expected_changes)
    CHECK(turns.speakers == 3 && turns.changes == expected_changes);
  else
    CHECK(turns.overlaps > 0);
  CHECK(ailo_speech_stream_finish(stream, &error) == AILO_INVALID_ARGUMENT);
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
    status =
        model->apply(model, speech, sizeof(speech) - 1, collect, &out, &error);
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
  model->close(model);
}

struct managed_turns {
  ailo_speech_receiver *receiver;
  struct transcript text;
  size_t samples, first_delta, deltas, finals, changes;
  unsigned last_speaker;
  int reentry_checked;
};

static int managed_turn(void *user, ailo_speech_event event, unsigned speaker,
                        unsigned flags, const char *text, size_t size) {
  struct managed_turns *state = user;
  ailo_error error;
  CHECK(event == AILO_SPEECH_DELTA || event == AILO_SPEECH_FINAL);
  CHECK(speaker <= 8 && (flags & ~AILO_SPEECH_TURN_OVERLAP) == 0);
  if (!state->reentry_checked) {
    CHECK(state->receiver->finish(state->receiver, &error) == AILO_BUSY);
    state->reentry_checked = 1;
  }
  if (event == AILO_SPEECH_DELTA) {
    CHECK(size > 0);
    if (!state->deltas++)
      state->first_delta = state->samples;
  } else {
    ++state->finals;
  }
  if (!size)
    return 1;
  CHECK(text[0] != ' ' && text[size - 1] != ' ');
  CHECK(!memchr(text, '\r', size) && !memchr(text, '\n', size));
  if (speaker && speaker != state->last_speaker) {
    CHECK(speaker == 1 + state->changes % 2);
    ++state->changes;
    state->last_speaker = speaker;
  }
  if (state->text.used)
    collect(&state->text, " ", 1);
  return collect(&state->text, text, size);
}

static volatile sig_atomic_t finish_requested;
static void request_finish(int signal) {
  (void)signal;
  finish_requested = 1;
}

static void drain_capture(const char *model, const char *vad) {
  ailo_artifact_source recognizer = {0}, detector = {0};
  ailo_speech_receiver_config config = {0};
  struct managed_turns state = {0};
  struct sigaction action;
  sigset_t blocked, previous;
  ailo_error error;

  memset(&action, 0, sizeof(action));
  action.sa_handler = request_finish;
  CHECK(sigemptyset(&action.sa_mask) == 0);
  CHECK(sigaction(SIGINT, &action, NULL) == 0);
  CHECK(sigemptyset(&blocked) == 0 && sigaddset(&blocked, SIGINT) == 0);
  CHECK(pthread_sigmask(SIG_BLOCK, &blocked, &previous) == 0);
  recognizer.local_path = model;
  detector.local_path = vad;
  config.recognizer = &recognizer;
  config.vad = &detector;
  config.enable_vad = 1;
  config.input = AILO_SPEECH_INPUT_PLAYBACK;
  state.text.accept = 1;
  CHECK(ailo_speech_receiver_new(&config, managed_turn, &state, &state.receiver,
                                 &error) == AILO_OK);
  /* The fixture queues one short utterance without calling poll. */
  while (!finish_requested)
    sigsuspend(&previous);
  CHECK(state.receiver->finish(state.receiver, &error) == AILO_OK);
  CHECK(state.finals > 0);
  puts(state.text.text);
  state.receiver->destroy(state.receiver);
}

static void trained_receiver(const char *asr_path, const char *pcm_path,
                             const char *diar_path, const char *vad_path,
                             const char *punctuation_dir) {
  ailo_artifact_source asr = {0}, diarization = {0}, vad = {0};
  ailo_artifact_source model = {0}, vocabulary = {0};
  ailo_speech_receiver_config config = {0};
  struct managed_turns state = {0};
  ailo_error error;
  ailo_status status;
  FILE *source = fopen(pcm_path, "rb");
  char model_path[1024], vocab_path[1024];
  float pcm[640];
  size_t count, at;
  CHECK(source != NULL);
  CHECK(snprintf(model_path, sizeof(model_path), "%s/punctuation.mnn",
                 punctuation_dir) < (int)sizeof(model_path));
  CHECK(snprintf(vocab_path, sizeof(vocab_path), "%s/vocab.gguf",
                 punctuation_dir) < (int)sizeof(vocab_path));
  asr.local_path = asr_path;
  diarization.local_path = diar_path;
  vad.local_path = vad_path;
  model.local_path = model_path;
  vocabulary.local_path = vocab_path;
  config.recognizer = &asr;
  config.diarization = &diarization;
  config.vad = &vad;
  config.punctuation_model = &model;
  config.punctuation_vocabulary = &vocabulary;
  config.enable_vad = 1;
  config.enable_diarization = 1;
  config.enable_punctuation = 1;
  status = ailo_speech_receiver_new(&config, managed_turn, &state,
                                    &state.receiver, &error);
  if (status != AILO_OK)
    fprintf(stderr, "%s\n", error.message);
  CHECK(status == AILO_OK);
  CHECK(state.receiver->poll(state.receiver, 0, &error) ==
        AILO_INVALID_ARGUMENT);
  state.text.accept = 1;
  while ((count = fread(pcm, sizeof(float), 640, source)) > 0) {
    state.samples += count;
    CHECK(state.receiver->push(state.receiver, pcm, count, &error) == AILO_OK);
  }
  CHECK(!ferror(source));
  CHECK(state.first_delta > 0 && state.first_delta < state.samples / 3);
  CHECK(state.deltas > 4 && state.finals > 0);
  CHECK(state.receiver->finish(state.receiver, &error) == AILO_OK);
  CHECK(state.receiver->push(state.receiver, pcm, 1, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(state.reentry_checked && state.changes == 4);
  CHECK(strchr(state.text.text, '.') != NULL);
  for (at = 0; at < state.text.used; ++at)
    state.text.text[at] = (char)tolower((unsigned char)state.text.text[at]);
  CHECK(strstr(state.text.text, "quilter") != NULL);
  CHECK(strstr(state.text.text, "phoebe") != NULL);
  state.receiver->destroy(state.receiver);
  fclose(source);
}

struct trained_input {
  const char *path;
  const char *pcm;
  ailo_backend_policy backend;
  const char *mode;
  const char *vad;
  const char *diarization;
  unsigned expected_changes;
  unsigned long minimum_file_timestamp;
  const char *punctuation_dir;
};

struct file_timing {
  unsigned long first, last;
  size_t fragments, used;
  int accept;
  char text[2048];
};

static int file_fragment(void *opaque, const ailo_speech_fragment *fragment) {
  struct file_timing *seen = opaque;
  const ailo_speech_timestamp *stamp = &fragment->timestamp;
  CHECK(stamp->clock == AILO_SPEECH_CLOCK_AUDIO && stamp->milliseconds.hi == 0);
  if (fragment->size) {
    size_t i;
    CHECK(stamp->milliseconds.lo >= seen->last &&
          stamp->milliseconds.lo < 60000);
    seen->last = stamp->milliseconds.lo;
    if (!seen->fragments)
      seen->first = seen->last;
    if (seen->used && !(fragment->flags & AILO_SPEECH_TURN_CONTIGUOUS))
      seen->text[seen->used++] = ' ';
    CHECK(fragment->size < sizeof(seen->text) - seen->used);
    for (i = 0; i < fragment->size; ++i)
      seen->text[seen->used++] =
          (char)tolower((unsigned char)fragment->text[i]);
    seen->text[seen->used] = '\0';
    ++seen->fragments;
    return seen->accept;
  }
  return 1;
}

static void trained_file(const char *model, const char *path,
                         unsigned long minimum_timestamp, int check_edges) {
  ailo_artifact_source source = {0};
  ailo_speech_receiver_config config = {0};
  struct file_timing seen = {0};
  ailo_error error;
  ailo_status status;
  source.local_path = model;
  config.recognizer = &source;
  config.offline = 1;
  seen.accept = 1;
  status =
      ailo_speech_transcribe_file(&config, path, file_fragment, &seen, &error);
  if (status != AILO_OK)
    fprintf(stderr, "%s\n", error.message);
  CHECK(status == AILO_OK && seen.fragments > 2 && seen.last > 1000 &&
        seen.first >= minimum_timestamp);
  if (check_edges) {
    const char *opening = strstr(seen.text, "fellow americans");
    const char *closing = strstr(seen.text, "for your country");
    if (!opening || !closing)
      fprintf(stderr, "JFK file transcript: %s\n", seen.text);
    CHECK(opening && opening - seen.text < 40);
    CHECK(closing && strlen(closing) < 24);
  }
  seen.last = 0;
  seen.fragments = 0;
  seen.used = 0;
  seen.accept = 0;
  CHECK(ailo_speech_transcribe_file(&config, path, file_fragment, &seen,
                                    &error) == AILO_CANCELLED);
  CHECK(seen.fragments == 1);
}

static void *train_worker(void *data) {
  const struct trained_input *input = data;
  if (strcmp(input->mode, "events") == 0)
    trained_events(input->path, input->pcm, input->backend);
  else if (strcmp(input->mode, "file") == 0 ||
           strcmp(input->mode, "file-jfk") == 0)
    trained_file(input->path, input->pcm, input->minimum_file_timestamp,
                 strcmp(input->mode, "file-jfk") == 0);
  else if (input->punctuation_dir)
    trained_receiver(input->path, input->pcm, input->diarization, input->vad,
                     input->punctuation_dir);
  else if (input->diarization)
    trained_turns(input->path, input->pcm, input->backend, input->diarization,
                  input->vad, input->expected_changes);
  else if (input->vad)
    trained_vad(input->path, input->pcm, input->vad);
  else if (strcmp(input->mode, "punctuation") == 0)
    trained_punctuation(input->path, input->pcm);
  else
    trained(input->path, input->pcm, input->backend);
  return NULL;
}

static void capture_startup_disconnect(const char *ready_path) {
  ailo_audio_capture *capture = NULL;
  ailo_error error = {0};
  ailo_status status = AILO_OK;
  float sample;
  size_t frames;
  unsigned attempt;
  FILE *ready;
  CHECK(ailo_audio_capture_open(&capture, &error) == AILO_OK);
  CHECK(capture->read(capture, &sample, 1, &frames, 250, &error) == AILO_OK &&
        frames == 0);
  ready = fopen(ready_path, "w");
  CHECK(ready && fclose(ready) == 0);
  for (attempt = 0; attempt < 8 && status == AILO_OK; ++attempt) {
    status = capture->read(capture, &sample, 1, &frames, 250, &error);
    CHECK(frames == 0);
  }
  CHECK(status == AILO_IO_FAILED && strstr(error.message, "disconnected"));
  capture->close(capture);
}
int main(int argc, char **argv) {
  if (argc == 1)
    arguments();
  else if (argc == 3 && strcmp(argv[1], "--capture-startup-disconnect") == 0)
    capture_startup_disconnect(argv[2]);
  else if (argc == 5 && strcmp(argv[1], "--capture-drain") == 0 &&
           strcmp(argv[4], "--mix") == 0)
    drain_capture(argv[2], argv[3]);
  else if (argc == 4 ||
           (argc == 5 &&
            (strcmp(argv[4], "events") == 0 || strcmp(argv[4], "file") == 0 ||
             strcmp(argv[4], "file-jfk") == 0 ||
             strcmp(argv[4], "punctuation") == 0)) ||
           (argc == 6 &&
            (strcmp(argv[4], "vad") == 0 || strcmp(argv[4], "file") == 0)) ||
           ((argc == 7 || argc == 8) && strcmp(argv[4], "turns") == 0) ||
           (argc == 8 && strcmp(argv[4], "receiver") == 0)) {
    struct trained_input input;
    pthread_t worker;
    pthread_attr_t attributes;
    input.path = argv[1];
    input.pcm = argv[2];
    input.mode = argc >= 5 ? argv[4] : "";
    input.vad = argc == 6 ? argv[5] : argc >= 7 && *argv[6] ? argv[6] : NULL;
    input.diarization = argc >= 7 ? argv[5] : NULL;
    input.punctuation_dir =
        argc == 8 && strcmp(input.mode, "receiver") == 0 ? argv[7] : NULL;
    input.expected_changes = argc == 8 && !input.punctuation_dir
                                 ? (unsigned)strtoul(argv[7], NULL, 10)
                                 : 4;
    input.minimum_file_timestamp = argc == 6 && strcmp(input.mode, "file") == 0
                                       ? strtoul(argv[5], NULL, 10)
                                       : 0;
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
