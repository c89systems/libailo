/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/transcription.h"
#include <ctype.h>
#include <opus.h>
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

struct observations {
  ailo_transcription *session;
  unsigned turn, speakers, attributed;
  unsigned long last_ms;
  size_t used, frames, first_text, text_events;
  char text[2048];
  int accept;
};

static int observe(void *opaque, const ailo_transcription_event *event) {
  struct observations *state = opaque;
  ailo_error error;
  CHECK(event->turn_id.hi == 0 && event->turn_id.lo == state->turn);
  CHECK(ailo_transcription_finish(state->session, &error) == AILO_BUSY);
  CHECK(event->timestamp.clock == AILO_SPEECH_CLOCK_AUDIO &&
        !event->timestamp.milliseconds.hi);
  if (event->kind == AILO_TRANSCRIPTION_DIARIZATION) {
    CHECK(!event->text && !event->text_size);
    CHECK(event->speaker <= 8 && !(event->flags & ~AILO_SPEECH_TURN_OVERLAP));
    if (event->speaker)
      state->speakers |= 1U << (event->speaker - 1);
    state->attributed = 1;
  } else if (event->kind == AILO_TRANSCRIPTION_TEXT) {
    CHECK(event->timestamp.milliseconds.lo >= state->last_ms);
    CHECK(event->timestamp.milliseconds.lo <=
          state->frames / (AILO_SPEECH_SAMPLE_RATE / 1000) + 100);
    state->last_ms = event->timestamp.milliseconds.lo;
    CHECK(state->attributed && event->text && event->text_size);
    CHECK(!event->speaker && !event->flags);
    CHECK(!memchr(event->text, '\n', event->text_size));
    CHECK(state->used + event->text_size + 2 <= sizeof(state->text));
    if (state->used)
      state->text[state->used++] = ' ';
    memcpy(state->text + state->used, event->text, event->text_size);
    state->used += event->text_size;
    state->text[state->used] = '\0';
    if (!state->text_events++)
      state->first_text = state->frames;
  } else {
    CHECK(event->kind == AILO_TRANSCRIPTION_TURN_END && state->attributed);
    CHECK(!event->text && !event->text_size && !event->speaker &&
          !event->flags);
    ++state->turn;
    state->attributed = 0;
  }
  return state->accept;
}

static void arguments(void) {
  ailo_transcription *session = NULL;
  ailo_speech_receiver_config config = {0};
  ailo_error error;
  CHECK(ailo_transcription_new(NULL, observe, NULL, &session, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(!session);
  CHECK(ailo_transcription_new(&config, NULL, NULL, &session, &error) ==
        AILO_INVALID_ARGUMENT);
  config.input = AILO_SPEECH_INPUT_PLAYBACK;
  CHECK(ailo_transcription_new(&config, observe, NULL, &session, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(ailo_transcription_push(NULL, NULL, 0, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(ailo_transcription_finish(NULL, &error) == AILO_INVALID_ARGUMENT);
  ailo_transcription_destroy(NULL);
}

static void live(char **paths, int accept) {
  ailo_artifact_source asr = {0}, diarization = {0}, vad = {0};
  ailo_artifact_source punctuation = {0}, vocabulary = {0};
  ailo_speech_receiver_config config = {0};
  struct observations state = {0};
  unsigned char packet[AILO_TRANSCRIPTION_MAX_PACKET_BYTES];
  /* Code 3, one 20 ms frame, padding flag with no padding length byte. */
  const unsigned char truncated[] = {0xfb, 0x41};
  float pcm[AILO_TRANSCRIPTION_FRAME_SAMPLES];
  char model_path[1024], vocab_path[1024];
  ailo_error error;
  ailo_status status = AILO_OK;
  size_t count, i;
  int result, bytes = 0;
  FILE *source = fopen(paths[1], "rb");
  OpusEncoder *encoder = opus_encoder_create(AILO_SPEECH_SAMPLE_RATE, 1,
                                             OPUS_APPLICATION_VOIP, &result);
  CHECK(source && result == OPUS_OK && encoder);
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
  state.turn = 1;
  state.accept = accept;
  status =
      ailo_transcription_new(&config, observe, &state, &state.session, &error);
  if (status != AILO_OK)
    fprintf(stderr, "%s\n", error.message);
  CHECK(status == AILO_OK);
  CHECK(state.session->push(state.session, NULL, 1, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(state.session->push(state.session, truncated, sizeof(truncated),
                            &error) == AILO_INVALID_ARGUMENT);
  CHECK(state.session->push(state.session, packet, sizeof(packet) + 1,
                            &error) == AILO_INVALID_ARGUMENT);
  while (status == AILO_OK &&
         (count = fread(pcm, sizeof(float), AILO_TRANSCRIPTION_FRAME_SAMPLES,
                        source)) != 0) {
    memset(pcm + count, 0,
           (AILO_TRANSCRIPTION_FRAME_SAMPLES - count) * sizeof(float));
    bytes = opus_encode_float(encoder, pcm, AILO_TRANSCRIPTION_FRAME_SAMPLES,
                              packet, sizeof(packet));
    CHECK(bytes > 0);
    if (!state.frames) {
      /* Force the stereo bit while retaining the original packet bytes. */
      const unsigned char header = packet[0];
      packet[0] |= 4U;
      CHECK(state.session->push(state.session, packet, (size_t)bytes, &error) ==
            AILO_INVALID_ARGUMENT);
      packet[0] = header;
      CHECK(state.session->push(state.session, packet, 0, &error) ==
            AILO_INVALID_ARGUMENT);
    }
    state.frames += count;
    status = state.session->push(state.session, packet, (size_t)bytes, &error);
  }
  CHECK(!ferror(source));
  if (accept > 0) {
    if (status != AILO_OK)
      fprintf(stderr, "%s\n", error.message);
    CHECK(status == AILO_OK);
    CHECK(state.text_events > 4 && state.first_text < state.frames / 3);
    CHECK(state.session->finish(state.session, &error) == AILO_OK);
    CHECK(state.turn > 2 && state.speakers == 3 && !state.attributed);
    CHECK(strchr(state.text, '.') != NULL);
    for (i = 0; i < state.used; ++i)
      state.text[i] = (char)tolower((unsigned char)state.text[i]);
    CHECK(strstr(state.text, "quilter") && strstr(state.text, "phoebe"));
    printf(
        "First text at %.2f seconds, %lu text fragments, %u completed turns\n",
        (double)state.first_text / AILO_SPEECH_SAMPLE_RATE,
        (unsigned long)state.text_events, state.turn - 1);
  } else {
    CHECK(status == (accept == 0 ? AILO_CANCELLED : AILO_SINK_FAILED));
  }
  CHECK(ailo_transcription_finish(state.session, &error) ==
        AILO_INVALID_ARGUMENT);
  CHECK(ailo_transcription_push(state.session, packet, (size_t)bytes, &error) ==
        AILO_INVALID_ARGUMENT);
  state.session->destroy(state.session);
  opus_encoder_destroy(encoder);
  fclose(source);
}

static void *worker(void *opaque) {
  char **paths = opaque;
  live(paths, 1);
  live(paths, 0);
  live(paths, -1);
  return NULL;
}

int main(int argc, char **argv) {
  pthread_attr_t attrs;
  pthread_t thread;
  arguments();
  if (argc == 1)
    return 0;
  CHECK(argc == 6);
  CHECK(pthread_attr_init(&attrs) == 0);
  CHECK(pthread_attr_setstacksize(&attrs, 128U * 1024U) == 0);
  CHECK(pthread_create(&thread, &attrs, worker, argv + 1) == 0);
  CHECK(pthread_attr_destroy(&attrs) == 0);
  CHECK(pthread_join(thread, NULL) == 0);
  return 0;
}
