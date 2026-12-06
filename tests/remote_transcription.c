/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/remote_transcription.h"
#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      fprintf(stderr, "%d: %s (%s)\n", __LINE__, #condition, error.message);   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

struct observations {
  ailo_remote_transcription *client;
  unsigned turn, speakers, fragments;
  size_t used;
  int live_clock;
  char text[2048];
};

static int observe(void *user, const ailo_transcription_event *event) {
  struct observations *out = user;
  ailo_error error = {0};
  size_t i;
  CHECK(ailo_remote_transcription_poll(out->client, 0, &error) == AILO_BUSY);
  CHECK(!event->turn_id.hi && event->turn_id.lo == out->turn);
  if (event->kind == AILO_TRANSCRIPTION_TEXT) {
    if (out->live_clock) {
      double ms = event->timestamp.milliseconds.hi * 4294967296.0 +
                  event->timestamp.milliseconds.lo;
      double now = (double)time(NULL) * 1000;
      CHECK(event->timestamp.clock == AILO_SPEECH_CLOCK_UNIX);
      CHECK(ms > now - 30000 && ms < now + 2000);
    }
    CHECK(!event->speaker && !(event->flags & ~AILO_SPEECH_TURN_CONTIGUOUS) &&
          event->text_size &&
          out->used + event->text_size + 2 < sizeof(out->text));
    if (!(event->flags & AILO_SPEECH_TURN_CONTIGUOUS))
      out->text[out->used++] = ' ';
    for (i = 0; i < event->text_size; ++i)
      out->text[out->used++] = (char)tolower((unsigned char)event->text[i]);
    ++out->fragments;
  } else if (event->kind == AILO_TRANSCRIPTION_DIARIZATION) {
    CHECK(!event->text && !event->text_size && event->speaker < 8);
    out->speakers |= 1U << event->speaker;
  } else {
    CHECK(event->kind == AILO_TRANSCRIPTION_TURN_END && !event->text);
    ++out->turn;
  }
  return 1;
}

static volatile sig_atomic_t finish_requested;
#ifdef AILO_TEST_WS_BACKPRESSURE
static int step_wall_clock;
int __real_clock_gettime(clockid_t, struct timespec *);

int __wrap_clock_gettime(clockid_t clock, struct timespec *now) {
  const int status = __real_clock_gettime(clock, now);
  if (!status && clock == CLOCK_REALTIME &&
      __atomic_load_n(&step_wall_clock, __ATOMIC_RELAXED))
    now->tv_sec += 60;
  return status;
}
#endif

static void request_finish(int signal) {
  (void)signal;
  finish_requested = 1;
}

static int drain_capture(int mix) {
  ailo_remote_transcription_config config = {0};
  ailo_remote_transcription *client = NULL;
  struct observations out = {0};
  ailo_error error = {0};
  struct sigaction action;
  sigset_t blocked, previous;

  memset(&action, 0, sizeof(action));
  action.sa_handler = request_finish;
  CHECK(sigemptyset(&action.sa_mask) == 0);
  CHECK(sigaction(SIGINT, &action, NULL) == 0);
  CHECK(sigemptyset(&blocked) == 0 && sigaddset(&blocked, SIGINT) == 0);
  CHECK(sigprocmask(SIG_BLOCK, &blocked, &previous) == 0);
  config.url = getenv("AILO_SERVER_URL");
  config.bearer_token = getenv("AILO_API_KEY");
  config.ca_file = getenv("AILO_CA_FILE");
  config.input =
      mix ? AILO_SPEECH_INPUT_PLAYBACK : AILO_SPEECH_INPUT_MICROPHONE;
  CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                      &error) == AILO_OK);
  out.client = client;
  out.turn = 1;
  out.live_clock = 1;
  /* Do not poll before finishing. Only the device's queued audio can reach
   * the server. The fixture signals after playing an utterance into it. */
  while (!finish_requested)
    sigsuspend(&previous);
#ifdef AILO_TEST_WS_BACKPRESSURE
  /* The first buffered frame predates this wall-clock step. */
  __atomic_store_n(&step_wall_clock, 1, __ATOMIC_RELAXED);
#endif
  CHECK(ailo_remote_transcription_finish(client, &error) == AILO_OK);
  if (!out.fragments || !strstr(out.text, "quilter"))
    fprintf(stderr, "Drained capture transcript: %s (%u fragments)\n", out.text,
            out.fragments);
  CHECK(out.fragments && strstr(out.text, "quilter"));
  client->destroy(client);
  return 0;
}

static void check_idle(ailo_remote_transcription *client) {
  ailo_error error = {0};
  struct timespec start, now;
  CHECK(clock_gettime(CLOCK_MONOTONIC, &start) == 0);
  /* Exceed Knurl's 120-second default without sending audio. Only the SDK's
   * scheduled KeepAlive messages should keep this socket open. */
  do {
    CHECK(client->poll(client, 1000, &error) == AILO_OK);
    CHECK(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
  } while (now.tv_sec - start.tv_sec < 125);
}

static int observe_formatted(void *user,
                             const ailo_transcription_event *event) {
  unsigned *fragments = user;
  ailo_error error = {0};
  size_t i;
  CHECK(event->kind == AILO_TRANSCRIPTION_TEXT &&
        event->text_size == AILO_SPEECH_UTTERANCE_MAX_BYTES + 1 &&
        event->text[0] == 'A' && event->text[event->text_size - 1] == '.');
  for (i = 1; i + 1 < event->text_size; ++i)
    CHECK(event->text[i] == 'a');
  ++*fragments;
  return 1;
}

static int formatted_fragment(const char *url, const char *ca_file) {
  ailo_remote_transcription_config config = {0};
  ailo_remote_transcription *client = NULL;
  ailo_error error = {0};
  unsigned fragments = 0, attempt;
  ailo_status status = AILO_OK;
  config.url = url;
  config.bearer_token = "fixture";
  config.ca_file = ca_file;
  config.timeout_ms = 2000;
  CHECK(ailo_remote_transcription_new(&config, observe_formatted, &fragments,
                                      &client, &error) == AILO_OK);
  for (attempt = 0; attempt < 8 && status == AILO_OK; ++attempt)
    status = client->poll(client, 250, &error);
  CHECK(fragments == 1 && status == AILO_INVALID_JSON);
  client->destroy(client);
  puts("Accepted formatted text above the raw ASR limit and enforced the WSS "
       "message limit");
  return 0;
}

#ifdef AILO_TEST_WS_BACKPRESSURE
#include "ailo/audio_capture.h"
#include <curl/curl.h>
#include <opus.h>
#include <stdint.h>

static ailo_audio_capture short_capture;
static int use_short_capture, short_capture_read;
static uint64_t short_capture_epoch;

ailo_status __real_ailo_audio_capture_open(ailo_audio_capture **, ailo_error *);
void __real_ailo_audio_capture_close(ailo_audio_capture *);
void __real_ailo_audio_capture_stop(ailo_audio_capture *);
uint64_t __real_ailo_audio_capture_epoch_ms(ailo_audio_capture *);

static ailo_status read_short_capture(ailo_audio_capture *self, float *out,
                                      size_t capacity, size_t *frames,
                                      unsigned timeout, ailo_error *error) {
  (void)self;
  (void)timeout;
  (void)error;
  if (!capacity)
    return AILO_INVALID_ARGUMENT;
  *frames = short_capture_read ? 0 : 1;
  if (*frames)
    out[0] = 0.5f;
  short_capture_read = 1;
  return AILO_OK;
}

ailo_status __wrap_ailo_audio_capture_open(ailo_audio_capture **out,
                                           ailo_error *error) {
  if (!use_short_capture)
    return __real_ailo_audio_capture_open(out, error);
  short_capture.read = read_short_capture;
  *out = &short_capture;
  return AILO_OK;
}

void __wrap_ailo_audio_capture_close(ailo_audio_capture *capture) {
  if (capture != &short_capture)
    __real_ailo_audio_capture_close(capture);
}

void __wrap_ailo_audio_capture_stop(ailo_audio_capture *capture) {
  if (capture != &short_capture)
    __real_ailo_audio_capture_stop(capture);
}

uint64_t __wrap_ailo_audio_capture_epoch_ms(ailo_audio_capture *capture) {
  return capture == &short_capture
             ? short_capture_epoch
             : __real_ailo_audio_capture_epoch_ms(capture);
}

static enum { idle, arm_write, pending_write, retry_write } write_stage;
static int control_opcode;
static unsigned int pending_opcode;

CURLcode __real_curl_ws_send(CURL *, const void *, size_t, size_t *, curl_off_t,
                             unsigned int);
CURLcode __real_curl_ws_recv(CURL *, void *, size_t, size_t *,
                             const struct curl_ws_frame **);

CURLcode __wrap_curl_ws_send(CURL *curl, const void *bytes, size_t size,
                             size_t *sent, curl_off_t total,
                             unsigned int flags) {
  if ((write_stage == arm_write || write_stage == retry_write) &&
      flags != pending_opcode) {
    fputs("Control write overtook pending data frame\n", stderr);
    abort();
  }
  if (write_stage == arm_write) {
    write_stage = pending_write;
    *sent = 0;
    return CURLE_AGAIN;
  }
  if (write_stage == retry_write)
    write_stage = idle;
  return __real_curl_ws_send(curl, bytes, size, sent, total, flags);
}

CURLcode __wrap_curl_ws_recv(CURL *curl, void *bytes, size_t capacity,
                             size_t *received,
                             const struct curl_ws_frame **info) {
  static struct curl_ws_frame frame;
  if (write_stage != pending_write)
    return __real_curl_ws_recv(curl, bytes, capacity, received, info);
  if (capacity < 4)
    return CURLE_TOO_LARGE;
  write_stage = retry_write;
  frame.flags = control_opcode;
  frame.len = *received = control_opcode == CURLWS_PING ? 4 : 2;
  memcpy(bytes, control_opcode == CURLWS_PING ? "idle" : "\x03\xe8", frame.len);
  *info = &frame;
  return CURLE_OK;
}

static int check_tail(const char *path) {
  ailo_error error = {0};
  unsigned char packet[AILO_TRANSCRIPTION_MAX_PACKET_BYTES], size[2];
  float decoded[AILO_TRANSCRIPTION_FRAME_SAMPLES];
  FILE *file = fopen(path, "rb");
  int result, i, frames = 0;
  float energy = 0;
  OpusDecoder *decoder =
      opus_decoder_create(AILO_SPEECH_SAMPLE_RATE, 1, &result);
  CHECK(file && decoder && result == OPUS_OK);
  while (fread(size, 1, sizeof(size), file) == sizeof(size)) {
    const unsigned len = ((unsigned)size[0] << 8) | size[1];
    CHECK(len > 0 && len <= sizeof(packet));
    CHECK(fread(packet, 1, len, file) == len);
    CHECK(opus_decode_float(decoder, packet, (opus_int32)len, decoded,
                            AILO_TRANSCRIPTION_FRAME_SAMPLES,
                            0) == AILO_TRANSCRIPTION_FRAME_SAMPLES);
    if (++frames != 2)
      continue;
    /* All of the last 64 input samples lie inside the encoder's delay.
     * The waveform must be present in the padded frame, not merely sent. */
    for (i = 32; i < 160; ++i)
      energy += decoded[i] * decoded[i];
  }
  CHECK(!ferror(file) && frames == 2 && energy > 0.1f);
  fclose(file);
  opus_decoder_destroy(decoder);
  return 0;
}
#endif

static int finish_fragment(const char *url, const char *ca_file,
                           const char *mode) {
  ailo_remote_transcription_config config = {0};
  ailo_remote_transcription *client = NULL;
  ailo_error error = {0};
  struct observations out = {0};
  float pcm[AILO_TRANSCRIPTION_FRAME_SAMPLES] = {0};
  const int complete = !strcmp(mode, "complete");
  const int joined = !strcmp(mode, "joined");
  const int truncated = !strcmp(mode, "truncated");
  const int tail = !strncmp(mode, "tail-", 5);
  const int no_capture_clock = !strcmp(mode, "capture-no-clock");
  const int server_closed =
      !strcmp(mode, "peer-close") || !strcmp(mode, "ping");
  const int finish_error = !strcmp(mode, "finish-error");
  config.url = url;
  config.bearer_token = "fixture";
  config.ca_file = ca_file;
  config.timeout_ms = strcmp(mode, "slow-metadata") ? 2000 : 0;
#ifdef AILO_TEST_WS_BACKPRESSURE
  if (!strncmp(mode, "capture-", 8)) {
    use_short_capture = 1;
    short_capture_epoch = !strcmp(mode, "capture-short") ? 123456789U : 0U;
    config.input = AILO_SPEECH_INPUT_MICROPHONE;
  }
#endif
  if (!strcmp(mode, "startup-deadline")) {
    CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                        &error) == AILO_IO_FAILED);
    CHECK(!client && strstr(error.message, "timed out"));
    return 0;
  }
  CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                      &error) == AILO_OK);
  out.client = client;
  out.turn = 1;
#ifdef AILO_TEST_WS_BACKPRESSURE
  if (!strcmp(mode, "blocked-finish") || !strcmp(mode, "blocked-keepalive")) {
    const struct timespec delay = {10, 100000000L};
    const int finishing = !strcmp(mode, "blocked-finish");
    if (!finishing)
      CHECK(nanosleep(&delay, NULL) == 0);
    control_opcode = CURLWS_CLOSE;
    pending_opcode = CURLWS_TEXT;
    write_stage = arm_write;
    CHECK((finishing ? client->finish(client, &error)
                     : client->poll(client, 0, &error)) == AILO_IO_FAILED);
    CHECK(write_stage == idle && strstr(error.message, "closed the stream"));
    client->destroy(client);
    return 0;
  } else if (!strncmp(mode, "blocked-", 8)) {
    const int close_during_write = !strcmp(mode, "blocked-close");
    control_opcode = close_during_write ? CURLWS_CLOSE : CURLWS_PING;
    pending_opcode = CURLWS_BINARY;
    write_stage = arm_write;
    CHECK(client->push(client, pcm, AILO_TRANSCRIPTION_FRAME_SAMPLES, &error) ==
          (close_during_write ? AILO_IO_FAILED : AILO_OK));
    CHECK(write_stage == idle);
    if (close_during_write) {
      CHECK(strstr(error.message, "closed the stream"));
      client->destroy(client);
      return 0;
    }
  }
#endif
  if (tail) {
    size_t count = sizeof(pcm) / sizeof(*pcm);
    size_t i;
    if (!strcmp(mode, "tail-partial"))
      --count;
    else if (!strcmp(mode, "tail-short"))
      count = 1;
    for (i = count > 64 ? count - 64 : 0; i < count; ++i)
      pcm[i] = i % 16 < 8 ? 0.5f : -0.5f;
    CHECK(client->push(client, pcm, count, &error) == AILO_OK);
  }
  if (server_closed) {
    unsigned attempt;
    ailo_status status = AILO_OK;
    for (attempt = 0; attempt < 8 && status == AILO_OK; ++attempt)
      status = client->poll(client, 250, &error);
    CHECK(status == AILO_IO_FAILED);
  } else
    CHECK(client->finish(client, &error) ==
          (truncated || finish_error || no_capture_clock ? AILO_IO_FAILED
                                                         : AILO_OK));
  if (no_capture_clock)
    CHECK(strstr(error.message,
                 "Could not correlate the PipeWire and wall clocks"));
  if (truncated)
    CHECK(strstr(error.message, "before ending the last turn"));
  if (tail)
    CHECK(!strcmp(out.text, !strcmp(mode, "tail-short") ? " 1" : " 2"));
  if (joined)
    CHECK(!strcmp(out.text, " \xe4\xbd\xa0\xe5\xa5\xbd"));
  CHECK(out.fragments == (joined                          ? 2U
                          : tail || complete || truncated ? 1U
                                                          : 0U) &&
        out.turn == (complete || tail || joined ? 2U : 1U));
  client->destroy(client);
  return 0;
}

struct remote_file_result {
  unsigned long last;
  size_t fragments;
};

static int file_event(void *user, const ailo_transcription_event *event) {
  struct remote_file_result *result = user;
  ailo_error error = {0};
  CHECK(event->timestamp.clock == AILO_SPEECH_CLOCK_AUDIO);
  CHECK(event->timestamp.milliseconds.hi == 0);
  if (event->kind == AILO_TRANSCRIPTION_TEXT) {
    CHECK(event->timestamp.milliseconds.lo >= result->last);
    result->last = event->timestamp.milliseconds.lo;
    ++result->fragments;
  }
  return 1;
}

static int remote_file(const char *url, const char *ca_file, const char *path) {
  ailo_remote_transcription_config config = {0};
  struct remote_file_result result = {0, 0};
  ailo_error error;
  ailo_status status;
  config.url = url;
  config.ca_file = ca_file;
  config.bearer_token = getenv("AILO_API_KEY");
  config.timeout_ms = 15000;
  status = ailo_remote_transcription_file(&config, path, file_event, &result,
                                          &error);
  if (status != AILO_OK)
    fprintf(stderr, "%s\n", error.message);
  CHECK(status == AILO_OK && result.fragments > 2 && result.last > 1000);
  return 0;
}

int main(int argc, char **argv) {
  ailo_remote_transcription_config config = {0};
  ailo_remote_transcription *client = NULL;
  struct observations out = {0};
  ailo_error error = {0};
  float chunk[257];
  size_t count;
  FILE *audio;
  struct timespec sent, now;
#ifdef AILO_TEST_WS_BACKPRESSURE
  if (argc == 3 && !strcmp(argv[1], "--check-tail"))
    return check_tail(argv[2]);
#endif
  if (argc >= 2 && !strcmp(argv[1], "--capture-drain"))
    return drain_capture(argc == 3 && !strcmp(argv[2], "--mix"));
  if (argc == 4 && !strcmp(argv[1], "--formatted-fragment"))
    return formatted_fragment(argv[2], argv[3]);
  if (argc == 5 && !strcmp(argv[1], "--finish-fragment"))
    return finish_fragment(argv[2], argv[3], argv[4]);
  CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                      &error) == AILO_INVALID_ARGUMENT);
  CHECK(!client && ailo_remote_transcription_poll(NULL, 0, &error) ==
                       AILO_INVALID_ARGUMENT);
  config.url = "ws://localhost:1/v1/listen";
  config.bearer_token = "test";
  CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                      &error) == AILO_INVALID_ARGUMENT);
  config.url = "wss://user@localhost:1/v1/listen";
  CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                      &error) == AILO_INVALID_ARGUMENT);
  config.url = "wss://localhost:1/v1/listen";
  config.bearer_token = "line\r\nbreak";
  CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                      &error) == AILO_INVALID_ARGUMENT);
  ailo_remote_transcription_destroy(NULL);

  if (argc == 5 && !strcmp(argv[1], "--file"))
    return remote_file(argv[2], argv[3], argv[4]);
  if (argc == 1)
    return 0;
  CHECK(argc == 4 || (argc == 5 && !strcmp(argv[4], "--long-idle")));
  config.url = argv[1];
  config.ca_file = argv[2];
  config.bearer_token = "invalid";
  config.timeout_ms = 15000;
  CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                      &error) == AILO_IO_FAILED);
  CHECK(!client && strstr(error.message, "authorization"));
  config.bearer_token = getenv("AILO_API_KEY");
  CHECK(ailo_remote_transcription_new(&config, observe, &out, &client,
                                      &error) == AILO_OK);
  out.client = client;
  out.turn = 1;
  if (argc == 5) {
    check_idle(client);
    CHECK(!out.fragments && out.turn == 1);
    puts("Same Listen session stayed open for more than two minutes without "
         "audio");
  }
  chunk[0] = 2.0f;
  CHECK(ailo_remote_transcription_push(client, chunk, 1, &error) ==
        AILO_INVALID_ARGUMENT);
  audio = fopen(argv[3], "rb");
  CHECK(audio);
  while ((count = fread(chunk, sizeof(float), 257, audio)) > 0) {
    CHECK(client->push(client, chunk, count, &error) == AILO_OK);
    CHECK(ailo_remote_transcription_poll(client, 1, &error) == AILO_OK);
  }
  CHECK(!ferror(audio));
  fclose(audio);
  /* The fixture sends faster than playback. Give the worker time to deliver
   * text over the still-open stream before sending CloseStream. */
  CHECK(clock_gettime(CLOCK_MONOTONIC, &sent) == 0);
  now = sent;
  while (!out.fragments && now.tv_sec - sent.tv_sec < 5) {
    CHECK(client->poll(client, 100, &error) == AILO_OK);
    CHECK(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
  }
  CHECK(out.fragments);
  CHECK(ailo_remote_transcription_finish(client, &error) == AILO_OK);
  CHECK(client->poll(client, 0, &error) == AILO_INVALID_ARGUMENT);
  CHECK(out.turn > 2 && (out.speakers & 6U) == 6U && strchr(out.text, '.') &&
        strstr(out.text, "quilter") && strstr(out.text, "phoebe"));
  if (argc == 5)
    puts("Transcribed both speakers and finished the session after the idle "
         "period");
  client->destroy(client);
  return 0;
}
