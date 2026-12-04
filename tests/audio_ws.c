/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/audio_ws.h"
#include "ailo/routes.h"
#include <ctype.h>
#include <opus.h>
#include <pthread.h>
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

struct observations {
  ailo_audio_ws *session;
  pthread_mutex_t mutex;
  pthread_cond_t ready;
  unsigned block, blocked, release;
  unsigned metadata, closed, flushed, cleared, sequence;
  unsigned nonzero, speakers, turn, fragments, first;
  int accept;
  size_t bytes, frames, used;
  char text[2048];
};

static unsigned number(const char *json, const char *key) {
  const char *start = strstr(json, key);
  CHECK(start != NULL);
  start += strlen(key);
  CHECK(*start >= '0' && *start <= '9');
  return (unsigned)strtoul(start, NULL, 10);
}

static int send(void *user, ailo_audio_ws_kind kind, const void *data,
                size_t size) {
  struct observations *out = user;
  ailo_error error;
  char message[2048];
  const unsigned char *pcm = data;
  const char *start, *end;
  size_t i;
  CHECK(!out->closed);
  if (out->session)
    CHECK(ailo_audio_ws_receive(out->session, kind, data, size, &error) ==
          AILO_BUSY);
  if (kind == AILO_AUDIO_WS_BINARY) {
    CHECK(out->metadata == 1 && size > 0 && size <= 1024 && size % 2 == 0);
    for (i = 0; i < size; ++i)
      if (pcm[i])
        out->nonzero = 1;
    out->bytes += size;
    if (out->block) {
      CHECK(!pthread_mutex_lock(&out->mutex));
      out->blocked = 1;
      CHECK(!pthread_cond_broadcast(&out->ready));
      while (!out->release)
        CHECK(!pthread_cond_wait(&out->ready, &out->mutex));
      out->block = 0;
      CHECK(!pthread_mutex_unlock(&out->mutex));
    }
    return out->accept;
  }
  CHECK(kind == AILO_AUDIO_WS_TEXT && size < sizeof(message));
  memcpy(message, data, size);
  message[size] = '\0';
  if (strstr(message, "\"type\":\"Metadata\"")) {
    CHECK(++out->metadata == 1);
    CHECK(strstr(message, "\"request_id\":\"req_"));
    CHECK(strstr(message, "\"channels\":1"));
    CHECK(strstr(message, "\"encoding\":\"linear16\"")
              ? strstr(message, "\"sample_rate\":24000") &&
                    strstr(message, "\"model_name\":\"local\"")
              : strstr(message, "\"encoding\":\"opus\"") &&
                    strstr(message, "\"sample_rate\":16000"));
    return out->accept;
  }
  CHECK(out->metadata == 1);
  if (strstr(message, "\"type\":\"Flushed\"")) {
    ++out->flushed;
    CHECK(number(message, "\"sequence_id\":") == out->sequence++);
  } else if (strstr(message, "\"type\":\"Cleared\"")) {
    ++out->cleared;
    CHECK(number(message, "\"sequence_id\":") == out->sequence++);
  } else {
    CHECK(number(message, "\"turn_id\":") == out->turn);
    if (strstr(message, "\"type\":\"Transcript\"")) {
      CHECK(!strstr(message, "\"speaker\""));
      start = strstr(message, "\"text\":\"");
      CHECK(start);
      start += 8;
      end = strstr(start, "\",\"turn_id\":");
      CHECK(end && end > start);
      CHECK(out->used + (size_t)(end - start) + 2 < sizeof(out->text));
      out->text[out->used++] = ' ';
      for (; start < end; ++start)
        out->text[out->used++] = (char)tolower((unsigned char)*start);
      if (!out->fragments++)
        out->first = (unsigned)out->frames;
    } else if (strstr(message, "\"type\":\"Diarization\"")) {
      unsigned speaker = number(message, "\"speaker\":");
      CHECK(speaker <= 8 && !strstr(message, "\"text\""));
      CHECK(strstr(message, "\"overlap\":"));
      out->speakers |= 1U << speaker;
    } else {
      CHECK(strstr(message, "\"type\":\"TurnEnd\""));
      ++out->turn;
    }
  }
  return out->accept;
}

static int closed(void *user) {
  struct observations *out = user;
  CHECK(++out->closed == 1);
  return out->accept;
}

static ailo_status text(ailo_audio_ws *ws, const char *json) {
  ailo_error error;
  const ailo_status status =
      ws->receive(ws, AILO_AUDIO_WS_TEXT, json, strlen(json), &error);
  CHECK(status == error.status);
  return status;
}

static void arguments(void) {
  struct observations out = {0};
  ailo_audio_ws_transport transport = {NULL, send, closed};
  ailo_audio_ws *session = NULL;
  ailo_error error;
  transport.user = &out;
  CHECK(ailo_speak_ws_new(NULL, &transport, &session, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(!session && !out.metadata);
  CHECK(ailo_listen_ws_new(NULL, &transport, &session, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(!session && !out.metadata);
  CHECK(ailo_audio_ws_receive(NULL, AILO_AUDIO_WS_TEXT, "{}", 2, &error) ==
        AILO_INVALID_ARGUMENT);
  ailo_audio_ws_destroy(NULL);
  ailo_audio_ws_interrupt(NULL);
}

static void *interrupted_speak(void *user) {
  struct observations *out = user;
  CHECK(text(out->session,
             "{\"type\":\"Speak\",\"text\":\"The window is open. Please take a "
             "moment to listen carefully. \"}") == AILO_CANCELLED);
  return NULL;
}

static void *interrupted_inference(void *user) {
  struct observations *out = user;
  CHECK(!pthread_mutex_lock(&out->mutex));
  out->blocked = 1;
  CHECK(!pthread_cond_broadcast(&out->ready));
  CHECK(!pthread_mutex_unlock(&out->mutex));
  CHECK(text(out->session,
             "{\"type\":\"Speak\",\"text\":\"The window is open so we can "
             "hear the morning birds in the garden and smell the fresh air "
             "from the hill while we read the new book on the wide table "
             "with our cups of tea in the bright sun. \"}") == AILO_CANCELLED);
  return NULL;
}

static void cancel_before_pcm(const ailo_speak_ws_config *original,
                              ailo_audio_ws_transport transport) {
  ailo_speak_ws_config config = *original;
  struct observations out = {0};
  struct timespec begin, end, warmup = {0, 250000000L};
  pthread_attr_t attrs;
  pthread_t worker;
  ailo_error error;
  config.stream.speed = 0.5f;
  transport.user = &out;
  out.accept = 1;
  CHECK(ailo_speak_ws_new(&config, &transport, &out.session, &error) ==
        AILO_OK);
  CHECK(!pthread_mutex_init(&out.mutex, NULL));
  CHECK(!pthread_cond_init(&out.ready, NULL));
  CHECK(!pthread_attr_init(&attrs));
  CHECK(!pthread_attr_setstacksize(&attrs, 128U * 1024U));
  CHECK(!pthread_create(&worker, &attrs, interrupted_inference, &out));
  CHECK(!pthread_attr_destroy(&attrs));
  CHECK(!pthread_mutex_lock(&out.mutex));
  while (!out.blocked)
    CHECK(!pthread_cond_wait(&out.ready, &out.mutex));
  CHECK(!pthread_mutex_unlock(&out.mutex));
  CHECK(!nanosleep(&warmup, NULL));
  CHECK(!clock_gettime(CLOCK_MONOTONIC, &begin));
  out.session->interrupt(out.session);
  CHECK(!pthread_join(worker, NULL));
  CHECK(!clock_gettime(CLOCK_MONOTONIC, &end));
  CHECK(end.tv_sec - begin.tv_sec < 5 && !out.bytes);
  CHECK(text(out.session, "{\"type\":\"Clear\"}") == AILO_OK);
  CHECK(out.cleared == 1);
  out.session->destroy(out.session);
  CHECK(!pthread_cond_destroy(&out.ready));
  CHECK(!pthread_mutex_destroy(&out.mutex));
}

static void speak(const char *path) {
  ailo_tts_model_config model_config = {0};
  ailo_tts_model *model = NULL;
  ailo_speak_ws_config config = {0};
  ailo_routes routes = {0};
  struct observations out = {0};
  ailo_audio_ws_transport transport = {NULL, send, closed};
  ailo_error error;
  size_t bytes;
  pthread_attr_t attrs;
  pthread_t worker;
  transport.user = &out;
  model_config.source.local_path = path;
  model_config.source.offline = 1;
  model_config.threads = 2;
  CHECK(ailo_tts_model_open(&model_config, &model, &error) == AILO_OK);
  config.model = model;
  config.model_name = "local";
  config.stream.speed = 1.4f;
  cancel_before_pcm(&config, transport);
  routes.speak = &config;
  CHECK(ailo_routes_audio_open(&routes, "/v1/speak?encoding=opus", &transport,
                               &out.session, &error) == AILO_INVALID_ARGUMENT);
  CHECK(!out.session && !out.metadata);
  CHECK(ailo_speak_ws_new(&config, &transport, &out.session, &error) ==
        AILO_CANCELLED);
  CHECK(!out.session && out.metadata == 1);
  out.metadata = 0;
  out.accept = 1;
  CHECK(ailo_routes_audio_open(
            &routes,
            "/v1/speak?model=local&encoding=linear16&sample_rate=24000",
            &transport, &out.session, &error) == AILO_OK);
  CHECK(out.metadata == 1);
  CHECK(text(out.session, "{\"type\":\"Speak\",\"type\":\"Close\"}") ==
        AILO_INVALID_JSON);
  CHECK(text(out.session, "{\"type\":\"Speak\",\"text\":\"\\u0000\"}") ==
        AILO_INVALID_ARGUMENT);
  CHECK(text(out.session, "{\"type\":\"Speak\",\"text\":\"Hello\"}") ==
        AILO_OK);
  CHECK(!out.bytes);
  CHECK(text(out.session, "{\"type\":\"Speak\",\"text\":\", world. \"}") ==
        AILO_OK);
  CHECK(out.bytes > 1024 && out.nonzero);
  bytes = out.bytes;
  CHECK(text(out.session,
             "{\"type\":\"Speak\",\"text\":\"Open the window\"}") == AILO_OK);
  CHECK(out.bytes == bytes);
  CHECK(text(out.session, "{\"type\":\"Flush\"}") == AILO_OK);
  CHECK(out.flushed == 1 && out.bytes > bytes);
  bytes = out.bytes;
  CHECK(text(out.session,
             "{\"type\":\"Speak\",\"text\":\"Discard these words\"}") ==
        AILO_OK);
  CHECK(text(out.session, "{\"type\":\"Clear\"}") == AILO_OK);
  CHECK(text(out.session, "{\"type\":\"Flush\"}") == AILO_OK);
  CHECK(out.flushed == 2 && out.cleared == 1 && out.bytes == bytes);

  out.block = 1;
  CHECK(!pthread_mutex_init(&out.mutex, NULL));
  CHECK(!pthread_cond_init(&out.ready, NULL));
  CHECK(!pthread_attr_init(&attrs));
  CHECK(!pthread_attr_setstacksize(&attrs, 128U * 1024U));
  CHECK(!pthread_create(&worker, &attrs, interrupted_speak, &out));
  CHECK(!pthread_attr_destroy(&attrs));
  CHECK(!pthread_mutex_lock(&out.mutex));
  while (!out.blocked)
    CHECK(!pthread_cond_wait(&out.ready, &out.mutex));
  out.session->interrupt(out.session);
  out.release = 1;
  CHECK(!pthread_cond_broadcast(&out.ready));
  CHECK(!pthread_mutex_unlock(&out.mutex));
  CHECK(!pthread_join(worker, NULL));
  CHECK(!pthread_cond_destroy(&out.ready));
  CHECK(!pthread_mutex_destroy(&out.mutex));
  CHECK(out.bytes > bytes && out.bytes <= bytes + 1024);
  CHECK(text(out.session, "{\"type\":\"Clear\"}") == AILO_OK);
  bytes = out.bytes;
  CHECK(text(out.session, "{\"type\":\"Speak\",\"text\":\"Ready again\"}") ==
        AILO_OK);
  CHECK(text(out.session, "{\"type\":\"Flush\"}") == AILO_OK);
  CHECK(out.bytes > bytes && out.flushed == 3 && out.cleared == 2);
  bytes = out.bytes;
  CHECK(text(out.session,
             "{\"type\":\"Speak\",\"text\":\"Discard on close\"}") == AILO_OK);
  CHECK(text(out.session, "{\"type\":\"Close\"}") == AILO_OK);
  CHECK(out.bytes == bytes && out.closed == 1);
  CHECK(text(out.session, "{\"type\":\"Flush\"}") == AILO_INVALID_ARGUMENT);
  out.session->destroy(out.session);
  model->close(model);
}

static void *listen(void *user) {
  char **paths = user;
  struct observations out = {0};
  ailo_audio_ws_transport transport = {NULL, send, closed};
  ailo_speech_receiver_config config = {0};
  ailo_artifact_source asr = {0}, diarization = {0}, vad = {0};
  ailo_artifact_source punctuation = {0}, vocabulary = {0};
  char model_path[1024], vocab_path[1024];
  float pcm[AILO_TRANSCRIPTION_FRAME_SAMPLES];
  unsigned char packet[AILO_TRANSCRIPTION_MAX_PACKET_BYTES];
  OpusEncoder *encoder;
  FILE *audio;
  size_t count;
  int result, bytes;
  ailo_error error;
  transport.user = &out;
  audio = fopen(paths[1], "rb");
  CHECK(audio);
  encoder = opus_encoder_create(AILO_SPEECH_SAMPLE_RATE, 1,
                                OPUS_APPLICATION_VOIP, &result);
  CHECK(encoder && result == OPUS_OK);
  CHECK(opus_encoder_ctl(encoder, OPUS_SET_BITRATE(24000)) == OPUS_OK);
  CHECK(snprintf(model_path, sizeof(model_path), "%s/punctuation.mnn",
                 paths[4]) < (int)sizeof(model_path));
  CHECK(snprintf(vocab_path, sizeof(vocab_path), "%s/vocab.gguf", paths[4]) <
        (int)sizeof(vocab_path));
  asr.local_path = paths[0];
  diarization.local_path = paths[2];
  vad.local_path = paths[3];
  punctuation.local_path = model_path;
  vocabulary.local_path = vocab_path;
  config.recognizer = &asr;
  config.diarization = &diarization;
  config.vad = &vad;
  config.punctuation_model = &punctuation;
  config.punctuation_vocabulary = &vocabulary;
  config.enable_vad = 1;
  config.enable_diarization = 1;
  config.enable_punctuation = 1;
  config.offline = 1;
  out.accept = 1;
  out.turn = 1;
  CHECK(ailo_listen_ws_new(&config, &transport, &out.session, &error) ==
        AILO_OK);
  CHECK(out.metadata == 1);
  CHECK(text(out.session, "{\"type\":\"KeepAlive\"}") == AILO_OK);
  CHECK(text(out.session, "{\"type\":\"Speak\"}") == AILO_INVALID_ARGUMENT);
  CHECK(ailo_audio_ws_receive(out.session, AILO_AUDIO_WS_BINARY, "", 0,
                              &error) == AILO_INVALID_ARGUMENT);
  while ((count = fread(pcm, sizeof(float), AILO_TRANSCRIPTION_FRAME_SAMPLES,
                        audio)) > 0) {
    memset(pcm + count, 0,
           (AILO_TRANSCRIPTION_FRAME_SAMPLES - count) * sizeof(float));
    bytes = opus_encode_float(encoder, pcm, AILO_TRANSCRIPTION_FRAME_SAMPLES,
                              packet, sizeof(packet));
    CHECK(bytes > 0);
    out.frames += count;
    CHECK(out.session->receive(out.session, AILO_AUDIO_WS_BINARY, packet,
                               (size_t)bytes, &error) == AILO_OK);
  }
  CHECK(!ferror(audio));
  CHECK(out.fragments > 4 && out.first && out.first < out.frames / 3);
  CHECK(!out.closed);
  CHECK(text(out.session, "{\"type\":\"CloseStream\"}") == AILO_OK);
  CHECK(out.closed == 1 && out.turn > 2 && (out.speakers & 6U) == 6U);
  CHECK(strchr(out.text, '.') && strstr(out.text, "quilter") &&
        strstr(out.text, "phoebe"));
  CHECK(text(out.session, "{\"type\":\"KeepAlive\"}") == AILO_INVALID_ARGUMENT);
  out.session->destroy(out.session);
  opus_encoder_destroy(encoder);
  fclose(audio);
  return NULL;
}

int main(int argc, char **argv) {
  arguments();
  if (argc == 2)
    speak(argv[1]);
  else if (argc == 6) {
    pthread_attr_t attrs;
    pthread_t worker;
    CHECK(!pthread_attr_init(&attrs));
    CHECK(!pthread_attr_setstacksize(&attrs, 128U * 1024U));
    CHECK(!pthread_create(&worker, &attrs, listen, argv + 1));
    CHECK(!pthread_attr_destroy(&attrs));
    CHECK(!pthread_join(worker, NULL));
  } else
    CHECK(argc == 1);
  return 0;
}
