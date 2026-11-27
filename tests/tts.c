/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _GNU_SOURCE
#include "ailo/tts.h"

#include <float.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct audio {
  size_t count, chunks;
  double sum_of_squares, first;
  ailo_u32 digest;
  int cancel;
} audio;

static double seconds(clockid_t clock) {
  struct timespec now;
  if (clock_gettime(clock, &now))
    return -1.0;
  return (double)now.tv_sec + (double)now.tv_nsec * 1.0e-9;
}

static int sink(void *user, const float *pcm, size_t count) {
  audio *out = user;
  size_t i;
  ailo_u32 bits;
  if (out->cancel)
    return 0;
  if (count == 0 || count > 19200)
    return -1;
  if (out->chunks++ == 0) {
    out->first = seconds(CLOCK_MONOTONIC);
    out->digest = 2166136261U;
  }
  for (i = 0; i < count; ++i) {
    if (!(pcm[i] >= -FLT_MAX && pcm[i] <= FLT_MAX))
      return -1;
    out->sum_of_squares += (double)pcm[i] * pcm[i];
    memcpy(&bits, &pcm[i], sizeof(bits));
    out->digest = (out->digest ^ bits) * 16777619U;
  }
  out->count += count;
  return 1;
}

static int check(int condition, const char *message, const ailo_error *error) {
  if (!condition)
    fprintf(stderr, "%s (%s)\n", message, error ? error->message : "");
  return condition;
}

static int wav_test(const char *path) {
  const float signal[] = {-1.5f, -0.5f, 0.0f, 0.5f, 1.5f};
  const unsigned char expected[] = {
      'R', 'I', 'F', 'F', 46, 0,   0,  0, 'W', 'A', 'V', 'E', 'f', 'm',
      't', ' ', 16,  0,   0,  0,   1,  0, 1,   0,   192, 93,  0,   0,
      128, 187, 0,   0,   2,  0,   16, 0, 'd', 'a', 't', 'a', 10,  0,
      0,   0,   0,   128, 0,  192, 0,  0, 0,   64,  255, 127};
  unsigned char data[sizeof(expected) + 1];
  ailo_tts_wav *wav;
  ailo_error error;
  FILE *file;
  size_t length;
  int ok;
  if (ailo_tts_wav_open(path, &wav, &error) != AILO_OK)
    return 0;
  ok = ailo_tts_wav_write(wav, signal, 2) > 0 &&
       ailo_tts_wav_write(wav, &signal[2], 3) > 0;
  if (ailo_tts_wav_close(wav, &error) != AILO_OK || !ok)
    return 0;
  file = fopen(path, "rb");
  if (!file)
    return 0;
  length = fread(data, 1, sizeof(data), file);
  fclose(file);
  remove(path);
  return length == sizeof(expected) && memcmp(data, expected, length) == 0;
}

typedef struct arguments {
  int count, result;
  char **strings;
} arguments;

static int run(int argc, char **argv) {
  const char *first = "Good morning, this is a live test.\n";
  const char *last = "The text is arriving in pieces for speech synthesis.";
  ailo_tts_model_config config;
  ailo_tts_model *model = NULL;
  ailo_tts_stream *stream = NULL;
  ailo_error error;
  ailo_status status;
  audio out, whole;
  char joined[160];
  double start, elapsed, cpu, duration, setup;
  size_t before;
  int ok = 0;

  memset(&config, 0, sizeof(config));
  ailo_error_clear(&error);
  if (!check(ailo_tts_model_open(&config, &model, &error) ==
                     AILO_INVALID_ARGUMENT &&
                 !model,
             "Accepted missing checkpoint paths", &error) ||
      !check(ailo_tts_stream_open(NULL, sink, NULL, &stream, &error) ==
                     AILO_INVALID_ARGUMENT &&
                 !stream,
             "Accepted missing stream model", &error))
    return 1;
  if (argc == 1)
    return 0;
  if (argc == 2)
    return !check(wav_test(argv[1]), "WAV did not preserve incremental PCM",
                  NULL);
  if (argc < 4 || argc > 7)
    return 2;
  config.model_path = argv[1];
  config.vocab_path = argv[2];
  config.voice_path = argv[3];
  config.seed = 503;
  if (argc > 4)
    config.threads = atoi(argv[4]);
  if (argc > 5)
    config.diffusion_steps = atoi(argv[5]);
  if (argc > 6)
    config.guidance = (float)atof(argv[6]);
  memset(&out, 0, sizeof(out));
  setup = seconds(CLOCK_MONOTONIC);
  if (!check(ailo_tts_model_open(&config, &model, &error) == AILO_OK,
             "VibeVoice model open failed", &error) ||
      !check(ailo_tts_stream_open(model, sink, &out, &stream, &error) ==
                 AILO_OK,
             "VibeVoice stream open failed", &error))
    goto done;
  start = seconds(CLOCK_MONOTONIC);
  setup = start - setup;
  cpu = seconds(CLOCK_PROCESS_CPUTIME_ID);
  status = ailo_tts_stream_push(stream, first, strlen(first), &error);
  if (!check(status == AILO_OK, "Prefix synthesis failed", &error) ||
      !check(out.count > 0 && out.sum_of_squares > 1.0e-6,
             "Prefix produced no audible PCM before suffix", NULL))
    goto done;
  before = out.count;
  if (!check(ailo_tts_stream_push(stream, last, strlen(last), &error) ==
                 AILO_OK,
             "Suffix synthesis failed", &error) ||
      !check(ailo_tts_stream_finish(stream, &error) == AILO_OK, "Finish failed",
             &error) ||
      !check(out.count > before, "Suffix produced no further audio", NULL))
    goto done;
  cpu = seconds(CLOCK_PROCESS_CPUTIME_ID) - cpu;
  elapsed = seconds(CLOCK_MONOTONIC) - start;
  duration = (double)out.count / AILO_TTS_SAMPLE_RATE;
  printf("setup=%.3fs first_pcm=%.3fs wall=%.3fs cpu=%.3fs audio=%.3fs "
         "cpu/audio=%.3f "
         "RTF=%.3f chunks=%lu\n",
         setup, out.first - start, elapsed, cpu, duration, cpu / duration,
         elapsed / duration, (unsigned long)out.chunks);
  if (!check(ailo_tts_stream_push(stream, "again", 5, &error) ==
                 AILO_INVALID_ARGUMENT,
             "Accepted text after finish", &error))
    goto done;
  ailo_tts_stream_close(stream);
  stream = NULL;
  memset(&whole, 0, sizeof(whole));
  snprintf(joined, sizeof(joined), "%s%s", first, last);
  if (!check(ailo_tts_stream_open(model, sink, &whole, &stream, &error) ==
                     AILO_OK &&
                 ailo_tts_stream_push(stream, joined, strlen(joined), &error) ==
                     AILO_OK &&
                 ailo_tts_stream_finish(stream, &error) == AILO_OK,
             "Whole input comparison failed", &error) ||
      !check(whole.count == out.count && whole.digest == out.digest,
             "Splitting text changed the waveform", NULL))
    goto done;
  ailo_tts_stream_close(stream);
  stream = NULL;
  out.cancel = 1;
  if (!check(ailo_tts_stream_open(model, sink, &out, &stream, &error) ==
                 AILO_OK,
             "Could not reopen stream for cancellation check", &error) ||
      !check(ailo_tts_stream_push(stream, first, strlen(first), &error) ==
                 AILO_CANCELLED,
             "Sink cancellation was not propagated", &error))
    goto done;
  ailo_tts_stream_close(stream);
  stream = NULL;
  if (!check(ailo_tts_stream_open(model, sink, &out, &stream, &error) ==
                 AILO_OK,
             "Could not reopen stream for UTF-8 check", &error) ||
      !check(ailo_tts_stream_push(stream, "\xc3", 1, &error) == AILO_OK &&
                 ailo_tts_stream_push(stream, "\xa9 ", 2, &error) == AILO_OK &&
                 ailo_tts_stream_push(stream, "\xc3", 1, &error) == AILO_OK,
             "Rejects fragmented UTF-8 input", &error) ||
      !check(ailo_tts_stream_finish(stream, &error) == AILO_INVALID_ARGUMENT,
             "Accepted a truncated UTF-8 sequence", &error))
    goto done;
  ok = 1;
done:
  ailo_tts_stream_close(stream);
  ailo_tts_model_close(model);
  return !ok;
}

static void *worker(void *user) {
  arguments *args = user;
  args->result = run(args->count, args->strings);
  return NULL;
}

int main(int argc, char **argv) {
  pthread_attr_t attr;
  pthread_t thread;
  arguments args;
  int error;
  if (argc <= 2)
    return run(argc, argv);
  if (pthread_attr_init(&attr))
    return 1;
#ifdef __GLIBC__
  /* Keep pthread-owned guards and constrain default nested GGML workers. */
  if (pthread_attr_setstacksize(&attr, 128 * 1024) ||
      pthread_setattr_default_np(&attr)) {
    pthread_attr_destroy(&attr);
    return 1;
  }
#endif
  args.count = argc;
  args.strings = argv;
  args.result = 1;
  error = pthread_create(&thread, NULL, worker, &args);
  pthread_attr_destroy(&attr);
  if (error || pthread_join(thread, NULL))
    return 1;
  return args.result;
}
