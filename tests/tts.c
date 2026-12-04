/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _GNU_SOURCE
#include "ailo/tts.h"
#include "ailo/audio_playback.h"
#include "ailo/speech.h"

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
  int reject;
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
  if (out->reject)
    return out->reject > 0 ? 0 : -1;
  if (count == 0 || count > 1024)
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

typedef struct synthesis {
  const ailo_tts_model *model;
  const char *text;
  audio out;
  int ok;
} synthesis;

static void *synthesize(void *user) {
  synthesis *job = user;
  ailo_tts_stream *stream = NULL;
  ailo_error error;
  job->ok = check(ailo_tts_stream_open(job->model, NULL, sink, &job->out,
                                       &stream, &error) == AILO_OK &&
                      ailo_tts_stream_push(stream, job->text, strlen(job->text),
                                           &error) == AILO_OK &&
                      ailo_tts_stream_finish(stream, &error) == AILO_OK,
                  "Concurrent synthesis failed", &error);
  ailo_tts_stream_close(stream);
  return NULL;
}

static int concurrent_test(const ailo_tts_model *model, const char *text,
                           const audio *expected) {
  synthesis left = {0}, right = {0};
  pthread_t thread;
  left.model = right.model = model;
  left.text = right.text = text;
  if (pthread_create(&thread, NULL, synthesize, &left))
    return 0;
  synthesize(&right);
  return pthread_join(thread, NULL) == 0 && left.ok && right.ok &&
         left.out.count == expected->count &&
         right.out.count == expected->count &&
         left.out.digest == expected->digest &&
         right.out.digest == expected->digest;
}

static int fragmentation_test(const ailo_tts_model *model) {
  const char sentence[] = "Good morning. ";
  const char next[] = "The sky is blue today. ";
  char joined[sizeof(sentence) + sizeof(next)];
  ailo_tts_stream_config options = {0};
  ailo_error error;
  audio result[2] = {{0}, {0}};
  unsigned split;
  options.speed = 1.5f;
  snprintf(joined, sizeof(joined), "%s%s", sentence, next);
  for (split = 0; split < 2; ++split) {
    ailo_tts_stream *stream = NULL;
    int ok =
        ailo_tts_stream_open(model, &options, sink, &result[split], &stream,
                             &error) == AILO_OK &&
        stream->push(stream, split ? sentence : joined,
                     strlen(split ? sentence : joined), &error) == AILO_OK &&
        (!split ||
         (result[split].count &&
          stream->push(stream, next, strlen(next), &error) == AILO_OK)) &&
        stream->finish(stream, &error) == AILO_OK;
    ailo_tts_stream_close(stream);
    if (!check(ok, "Two-sentence synthesis failed", &error))
      return 0;
  }
  return check(result[0].count && result[0].count == result[1].count &&
                   result[0].digest == result[1].digest,
               "Batching two terminated sentences changed their PCM", NULL);
}

static int abbreviation_test(const ailo_tts_model *model) {
  const char sentence[] = "Dr. A. Smith will see you now. ";
  const size_t title = sizeof("Dr. A. ") - 1;
  audio result[2] = {{0}, {0}};
  ailo_error error;
  unsigned split;
  for (split = 0; split < 2; ++split) {
    ailo_tts_stream *stream = NULL;
    int ok =
        ailo_tts_stream_open(model, NULL, sink, &result[split], &stream,
                             &error) == AILO_OK &&
        stream->push(stream, sentence, split ? title : sizeof(sentence) - 1,
                     &error) == AILO_OK;
    if (ok && split)
      ok = result[split].count == 0 &&
           stream->push(stream, sentence + title, sizeof(sentence) - 1 - title,
                        &error) == AILO_OK;
    ok = ok && result[split].count && stream->finish(stream, &error) == AILO_OK;
    ailo_tts_stream_close(stream);
    if (!check(ok, "A title committed before the following name", &error))
      return 0;
  }
  {
    static const char option[] = "Choose option A. ";
    ailo_tts_stream *stream = NULL;
    audio out = {0};
    const int ok =
        ailo_tts_stream_open(model, NULL, sink, &out, &stream, &error) ==
            AILO_OK &&
        stream->push(stream, option, sizeof(option) - 1, &error) == AILO_OK &&
        out.count > 0;
    ailo_tts_stream_close(stream);
    if (!check(ok, "A complete option sentence did not stream", &error))
      return 0;
  }
  return check(result[0].count == result[1].count &&
                   result[0].digest == result[1].digest,
               "Splitting after a title changed the spoken sentence", NULL);
}

static int terminator_test(const ailo_tts_model *model) {
  ailo_error error;
  char block[512];
  unsigned scenario, i;
  for (scenario = 0; scenario < 4; ++scenario) {
    ailo_tts_stream *stream = NULL;
    audio out = {0};
    const int split = scenario % 2, too_long = scenario >= 2;
    int ok = ailo_tts_stream_open(model, NULL, sink, &out, &stream, &error) ==
             AILO_OK;
    memset(block, ' ', sizeof(block));
    memcpy(block, "Hello", 5);
    for (i = 0; ok && i < 8192 / sizeof(block); ++i) {
      ok = stream->push(stream, block, sizeof(block), &error) == AILO_OK;
      memset(block, ' ', 5);
    }
    ok = ok && !out.count;
    if (ok && too_long)
      ok = stream->push(stream, split ? "A" : "A. ", split ? 1 : 3, &error) ==
               AILO_INVALID_ARGUMENT &&
           !out.count;
    else if (ok)
      ok = stream->push(stream, ". ", split ? 1 : 2, &error) == AILO_OK &&
           (!split ||
            (!out.count && stream->push(stream, " ", 1, &error) == AILO_OK)) &&
           out.count > 0 && stream->finish(stream, &error) == AILO_OK;
    ailo_tts_stream_close(stream);
    if (!check(ok, "Pending limit depends on sentence terminator fragments",
               &error))
      return 0;
  }
  return 1;
}

static int artifact_test(const char *cache, const char *digest,
                         const char *operation) {
  ailo_tts_model_config config = {0};
  ailo_tts_model *model = NULL;
  const char *checksums[1];
  char *path = NULL;
  ailo_error error;
  ailo_status status;
  synthesis job = {0};

  checksums[0] = digest;
  config.source.repo = "fixture/kokoro";
  config.source.revision = "fixed";
  config.source.filename = "kokoro.tmod";
  config.source.cache_root = cache;
  config.source.sha256 = checksums;
  config.source.sha256_count = 1;
  config.source.offline = 1;
  if (strcmp(operation, "path") == 0) {
    if (!check(ailo_artifact_cache_path(&config.source, &path, &error) ==
                   AILO_OK,
               "Could not resolve the shared cache path", &error))
      return 1;
    puts(path);
    ailo_string_free(path);
    return 0;
  }

  status = ailo_tts_model_open(&config, &model, &error);
  if (strcmp(operation, "hit") == 0) {
    if (check(status == AILO_OK, "Could not open cached Kokoro", &error)) {
      job.model = model;
      job.text = "Good morning. ";
      synthesize(&job);
    }
    ailo_tts_model_close(model);
    return !check(job.ok && job.out.sum_of_squares > 1.0e-6,
                  "Cached model produced no audible PCM", NULL);
  }
  ailo_tts_model_close(model);
  return !check(status == AILO_DOWNLOAD_FAILED && !model,
                "Accepted a missing or invalid cache entry", &error);
}

typedef struct recognized_speech {
  ailo_speech_stream *stream;
  char text[256];
  size_t length, pending;
  float triplet[3];
} recognized_speech;

static int transcript_sink(void *user, const void *data, size_t bytes) {
  recognized_speech *result = user;
  if (bytes >= sizeof(result->text) - result->length)
    return -1;
  memcpy(result->text + result->length, data, bytes);
  result->length += bytes;
  result->text[result->length] = '\0';
  return 1;
}

static int recognize_pcm(void *user, const float *pcm, size_t frames) {
  recognized_speech *result = user;
  float audio16[320];
  size_t i, used = 0;

  /* The test recognizer takes 16 kHz. Filter and decimate each three 24 kHz
   * samples to two, carrying the partial group across TTS callbacks. */
  for (i = 0; i < frames; ++i) {
    result->triplet[result->pending++] = pcm[i];
    if (result->pending != 3)
      continue;
    audio16[used++] = (2.0f * result->triplet[0] + result->triplet[1]) / 3.0f;
    audio16[used++] = (result->triplet[1] + 2.0f * result->triplet[2]) / 3.0f;
    result->pending = 0;
    if (used == sizeof(audio16) / sizeof(audio16[0])) {
      if (ailo_speech_stream_push(result->stream, audio16, used, NULL) !=
          AILO_OK)
        return -1;
      used = 0;
    }
  }
  return (!used || ailo_speech_stream_push(result->stream, audio16, used,
                                           NULL) == AILO_OK)
             ? 1
             : -1;
}

static int intelligibility_test(const ailo_tts_model_config *tts,
                                const char *recognizer_path) {
  const char *text = "Good morning. The sky is blue today. Follow the "
                     "[installation](/docs/setup) instructions.";
  ailo_speech_model_config asr = {0};
  ailo_speech_model *recognizer = NULL;
  ailo_tts_model *model = NULL;
  ailo_tts_stream *stream = NULL;
  ailo_error error;
  recognized_speech heard = {0};
  int ok = 0;

  asr.source.local_path = recognizer_path;
  asr.backend = AILO_BACKEND_CPU;
  if (!check(ailo_speech_model_open(&asr, &recognizer, &error) == AILO_OK &&
                 ailo_speech_stream_open(recognizer, "en-US", transcript_sink,
                                         &heard, &heard.stream,
                                         &error) == AILO_OK,
             "Recognizer initialization failed", &error) ||
      !check(ailo_tts_model_open(tts, &model, &error) == AILO_OK &&
                 ailo_tts_stream_open(model, NULL, recognize_pcm, &heard,
                                      &stream, &error) == AILO_OK,
             "TTS initialization failed", &error) ||
      !check(ailo_tts_stream_push(stream, text, strlen(text), &error) ==
                     AILO_OK &&
                 ailo_tts_stream_finish(stream, &error) == AILO_OK,
             "Synthesis failed", &error) ||
      !check(ailo_speech_stream_finish(heard.stream, &error) == AILO_OK,
             "Recognition failed", &error))
    goto done;
  printf("Recognized: %s\n", heard.text);
  ok = check(strstr(heard.text, "good morning") != NULL &&
                 strstr(heard.text, "sky is blue") != NULL &&
                 strstr(heard.text, "installation") != NULL,
             "Synthesized speech did not contain the expected words", NULL);
done:
  ailo_tts_stream_close(stream);
  ailo_tts_model_close(model);
  ailo_speech_stream_close(heard.stream);
  ailo_speech_model_close(recognizer);
  return !ok;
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
       wav->write(wav, &signal[2], 3) > 0;
  if (wav->close(wav, &error) != AILO_OK || !ok)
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
  const char *first = "Good morning. ";
  const char *last = "The sky is blue today.";
  ailo_tts_model_config config;
  ailo_tts_stream_config stream_config = {0};
  ailo_tts_model *model = NULL;
  ailo_tts_stream *stream = NULL;
  ailo_error error;
  ailo_status status;
  audio out, whole;
  char joined[160];
  char unfinished[512];
  double start, elapsed, cpu, duration, setup;
  size_t before, i;
  int ok = 0;

  memset(&config, 0, sizeof(config));
  ailo_error_clear(&error);
  if (argc == 5 && strcmp(argv[1], "--artifact") == 0)
    return artifact_test(argv[2], argv[3], argv[4]);
  config.source.max_bytes = ailo_u64_from_ulong(16);
  if (!check(ailo_tts_model_open(&config, &model, &error) ==
                     AILO_OUT_OF_RANGE &&
                 !model,
             "Default Kokoro model ignored its size limit", &error) ||
      !check(ailo_tts_stream_open(NULL, NULL, sink, NULL, &stream, &error) ==
                     AILO_INVALID_ARGUMENT &&
                 !stream,
             "Accepted missing stream model", &error))
    return 1;
  config.source.max_bytes = ailo_u64_from_ulong(0);
  if (argc == 1)
    return 0;
  if (argc == 2)
    return !check(wav_test(argv[1]), "WAV did not preserve incremental PCM",
                  NULL);
  if (argc != 3 && argc != 4)
    return 2;
  config.source.local_path = argv[1];
  if (argc == 4 && strcmp(argv[2], "--recognize") == 0)
    return intelligibility_test(&config, argv[3]);
  if (argc != 3 || strcmp(argv[2], "--trained") != 0)
    return 2;
  memset(&out, 0, sizeof(out));
  setup = seconds(CLOCK_MONOTONIC);
  if (!check(ailo_tts_model_open(&config, &model, &error) == AILO_OK,
             "Kokoro model open failed", &error) ||
      !check(ailo_tts_stream_open(model, NULL, sink, &out, &stream, &error) ==
                 AILO_OK,
             "Kokoro stream open failed", &error))
    goto done;
  start = seconds(CLOCK_MONOTONIC);
  setup = start - setup;
  cpu = seconds(CLOCK_PROCESS_CPUTIME_ID);
  if (!check(ailo_tts_stream_push(stream, first, strlen(first) - 1, &error) ==
                     AILO_OK &&
                 out.count == 0,
             "Unfinished sentence emitted PCM", &error))
    goto done;
  status = stream->push(stream, " ", 1, &error);
  if (!check(status == AILO_OK, "Prefix synthesis failed", &error) ||
      !check(out.count > 0 && out.sum_of_squares > 1.0e-6,
             "Prefix produced no audible PCM before suffix", NULL))
    goto done;
  before = out.count;
  if (!check(ailo_tts_stream_push(stream, last, strlen(last), &error) ==
                 AILO_OK,
             "Suffix synthesis failed", &error) ||
      !check(out.count == before, "Unfinished suffix emitted PCM", NULL) ||
      !check(stream->finish(stream, &error) == AILO_OK, "Finish failed",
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
  stream->close(stream);
  stream = NULL;
  memset(&whole, 0, sizeof(whole));
  snprintf(joined, sizeof(joined), "%s%s", first, last);
  if (!check(ailo_tts_stream_open(model, &stream_config, sink, &whole, &stream,
                                  &error) == AILO_OK &&
                 ailo_tts_stream_push(stream, joined, strlen(joined), &error) ==
                     AILO_OK &&
                 ailo_tts_stream_finish(stream, &error) == AILO_OK,
             "Whole input comparison failed", &error) ||
      !check(whole.count == out.count && whole.digest == out.digest,
             "Splitting text changed the waveform", NULL))
    goto done;
  ailo_tts_stream_close(stream);
  stream = NULL;
  if (!check(concurrent_test(model, joined, &whole),
             "Shared model produced different concurrent PCM", NULL))
    goto done;
  stream_config.speed = 4.5f;
  if (!check(ailo_tts_stream_open(model, &stream_config, sink, &out, &stream,
                                  &error) == AILO_INVALID_ARGUMENT &&
                 !stream,
             "Accepted speed outside the native synthesis range", &error))
    goto done;
  stream_config.speed = 1.6f;
  memset(&out, 0, sizeof(out));
  if (!check(ailo_tts_stream_open(model, &stream_config, sink, &out, &stream,
                                  &error) == AILO_OK &&
                 stream->push(stream, joined, strlen(joined), &error) ==
                     AILO_OK &&
                 stream->finish(stream, &error) == AILO_OK,
             "Fractional synthesis speed failed", &error) ||
      !check(out.count && (double)out.count < (double)whole.count * 0.85 &&
                 out.sum_of_squares > 1.0e-6,
             "Faster synthesis did not shorten audible speech", NULL))
    goto done;
  stream->close(stream);
  stream = NULL;
  for (i = 0; i < 2; ++i) {
    out.reject = i ? -1 : 1;
    if (!check(ailo_tts_stream_open(model, NULL, sink, &out, &stream, &error) ==
                   AILO_OK,
               "Could not reopen stream for sink rejection check", &error) ||
        !check(ailo_tts_stream_push(stream, first, strlen(first), &error) ==
                       (i ? AILO_SINK_FAILED : AILO_CANCELLED) &&
                   ailo_tts_stream_finish(stream, &error) ==
                       AILO_INVALID_ARGUMENT,
               "Sink did not terminate the stream", &error))
      goto done;
    ailo_tts_stream_close(stream);
    stream = NULL;
  }
  memset(&out, 0, sizeof(out));
  if (!check(ailo_tts_stream_open(model, NULL, sink, &out, &stream, &error) ==
                 AILO_OK,
             "Could not reopen stream for UTF-8 check", &error) ||
      !check(ailo_tts_stream_push(stream, "\xc3", 1, &error) == AILO_OK &&
                 ailo_tts_stream_push(stream, "\xa9 ", 2, &error) == AILO_OK &&
                 ailo_tts_stream_push(stream, "\xc3", 1, &error) == AILO_OK,
             "Rejects fragmented UTF-8 input", &error) ||
      !check(ailo_tts_stream_finish(stream, &error) == AILO_INVALID_ARGUMENT,
             "Accepted a truncated UTF-8 sequence", &error))
    goto done;
  ailo_tts_stream_close(stream);
  stream = NULL;
  if (!check(ailo_tts_stream_open(model, NULL, sink, &out, &stream, &error) ==
                     AILO_OK &&
                 ailo_tts_stream_push(stream, "a\0b", 3, &error) ==
                     AILO_INVALID_ARGUMENT,
             "Accepted an embedded NUL", &error))
    goto done;
  ailo_tts_stream_close(stream);
  stream = NULL;
  if (!check(ailo_tts_stream_open(model, NULL, sink, &out, &stream, &error) ==
                 AILO_OK,
             "Could not reopen stream for pending text check", &error))
    goto done;
  memset(unfinished, 'a', sizeof(unfinished));
  for (i = 0; i < 8192 / sizeof(unfinished); ++i)
    if (!check(ailo_tts_stream_push(stream, unfinished, sizeof(unfinished),
                                    &error) == AILO_OK,
               "Rejected text within the pending limit", &error))
      goto done;
  if (!check(out.count == 0 && ailo_tts_stream_push(stream, "a", 1, &error) ==
                                   AILO_INVALID_ARGUMENT,
             "Did not bound unfinished text", &error))
    goto done;
  ailo_tts_stream_close(stream);
  stream = NULL;
  ok = fragmentation_test(model);
  if (!abbreviation_test(model))
    ok = 0;
  if (!terminator_test(model))
    ok = 0;
done:
  ailo_tts_stream_close(stream);
  if (model)
    model->close(model);
  return !ok;
}

static void *worker(void *user) {
  arguments *args = user;
  args->result = run(args->count, args->strings);
  return NULL;
}

static int playback_long_write(void) {
  const size_t frames = 27 * AILO_TTS_SAMPLE_RATE / 2;
  ailo_audio_playback *playback = NULL;
  ailo_error error = {0};
  float *pcm = malloc(frames * sizeof(*pcm));
  size_t i;
  int ok = 0;
  if (!pcm)
    return 1;
  for (i = 0; i < frames; ++i)
    pcm[i] = 0.25f;
  if (check(ailo_audio_playback_open(&playback, &error) == AILO_OK,
            "Could not open playback", &error) &&
      check(playback->write(playback, pcm, frames) == 1,
            "Long write timed out while PCM was playing", NULL))
    ok = check(playback->drain(playback, &error) == AILO_OK,
               "Could not drain playback", &error);
  free(pcm);
  ailo_audio_playback_close(playback);
  return !ok;
}

static int playback_startup_disconnect(const char *ready_path) {
  ailo_audio_playback *playback = NULL;
  ailo_error error = {0};
  struct timespec interval = {0, 20000000};
  float sample = 0.25f;
  unsigned attempt;
  FILE *ready;
  int ok = 0;
  if (!check(ailo_audio_playback_open(&playback, &error) == AILO_OK,
             "Could not open playback", &error))
    return 1;
  ready = fopen(ready_path, "w");
  if (!ready || fclose(ready))
    goto done;
  for (attempt = 0; attempt < 125; ++attempt) {
    nanosleep(&interval, NULL);
    if (playback->write(playback, NULL, 0) < 0)
      break;
  }
  ok = check(attempt < 125 && playback->write(playback, &sample, 1) < 0 &&
                 playback->drain(playback, &error) == AILO_IO_FAILED,
             "Playback did not report the startup disconnect", &error);
done:
  playback->close(playback);
  return !ok;
}

int main(int argc, char **argv) {
  pthread_attr_t attr;
  pthread_t thread;
  arguments args;
  int error;
  if (argc == 2 && strcmp(argv[1], "--playback-long-write") == 0)
    return playback_long_write();
  if (argc == 3 && strcmp(argv[1], "--playback-startup-disconnect") == 0)
    return playback_startup_disconnect(argv[2]);
  if (argc <= 2)
    return run(argc, argv);
  if (pthread_attr_init(&attr))
    return 1;
#ifdef __GLIBC__
  /* Keep pthread-owned guards and constrain Vox's default worker stack. */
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
