/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * PipeWire stream setup derived from PipeWire's audio-capture.c example,
 * Copyright (c) 2022 Wim Taymans, MIT. */
#include "ailo_audio_capture_internal.h"
#include "ailo_error_internal.h"

#include <errno.h>
#include <math.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Absorb transient inference stalls without delaying available input.
 * A sustained overload still reports an overrun to the reader. */
#define CAPTURE_FRAMES (2 * AILO_SPEECH_SAMPLE_RATE)

struct audio_capture_state {
  ailo_audio_capture shell;
  struct pw_thread_loop *loop;
  struct pw_stream *stream;
  /* Keep allocation and ASR off the PipeWire callback. Only this fixed queue
   * crosses the threads, guarded by the PipeWire thread loop lock. */
  float pcm[CAPTURE_FRAMES];
  size_t read_at;
  size_t queued;
  uint64_t epoch_ms;
  int epoch_sampled;
  const char *failure;
  int running;
};

static void capture_fail(struct audio_capture_state *capture,
                         const char *error) {
  if (!capture->failure)
    capture->failure = error;
  pw_thread_loop_signal(capture->loop, false);
}

static void capture_state(void *user, enum pw_stream_state previous,
                          enum pw_stream_state state, const char *error) {
  struct audio_capture_state *capture = user;
  (void)error;
  if (state == PW_STREAM_STATE_ERROR ||
      (state == PW_STREAM_STATE_UNCONNECTED &&
       previous != PW_STREAM_STATE_UNCONNECTED))
    capture_fail(capture, "PipeWire input disconnected");
}

static void capture_format(void *user, uint32_t id,
                           const struct spa_pod *param) {
  struct audio_capture_state *capture = user;
  struct spa_audio_info_raw format = {0};
  if (id == SPA_PARAM_Format && param &&
      (spa_format_audio_raw_parse(param, &format) < 0 ||
       format.format != SPA_AUDIO_FORMAT_F32 ||
       format.rate != AILO_SPEECH_SAMPLE_RATE || format.channels != 1))
    capture_fail(capture,
                 "PipeWire input could not negotiate mono 16 kHz float PCM");
}

static uint64_t capture_epoch_ms(struct pw_stream *stream, uint64_t cycle_ns,
                                 double delay) {
  /* Sample the clock offset with the first buffer. A wall clock adjustment
   * while PCM waits for the caller must not change its capture timestamp. */
  for (unsigned attempt = 0; attempt < 3; ++attempt) {
    struct timespec now;
    const uint64_t before_ns = pw_stream_get_nsec(stream);
    if (clock_gettime(CLOCK_REALTIME, &now) != 0)
      return 0;
    const uint64_t after_ns = pw_stream_get_nsec(stream);
    const uint64_t real_ns =
        (uint64_t)now.tv_sec * SPA_NSEC_PER_SEC + now.tv_nsec;
    const uint64_t epoch = ailo_audio_frame_epoch_ms(
        real_ns, before_ns, after_ns, cycle_ns ? cycle_ns : before_ns, delay);
    if (epoch)
      return epoch;
  }
  return 0;
}

static void capture_buffer(struct audio_capture_state *capture,
                           const struct pw_buffer *packet) {
  const struct spa_buffer *buffer = packet->buffer;
  if (!buffer || buffer->n_datas != 1 || !buffer->datas ||
      !buffer->datas[0].chunk) {
    capture_fail(capture, "PipeWire delivered an invalid PCM buffer");
    return;
  }
  const struct spa_data *data = buffer->datas;
  const struct spa_chunk *chunk = data->chunk;
  /* SPA offsets wrap within the mapped block. Empty chunks represent
   * silence and can have no sample storage. */
  const uint32_t offset = data->maxsize ? chunk->offset % data->maxsize : 0;
  const uint32_t bytes = chunk->size;
  const size_t count = bytes / sizeof(float);
  const int silence = (chunk->flags & SPA_CHUNK_FLAG_EMPTY) != 0;
  if ((chunk->flags & SPA_CHUNK_FLAG_CORRUPTED) != 0 ||
      (bytes && !silence && (!data->data || bytes > data->maxsize - offset)) ||
      bytes % sizeof(float) != 0 ||
      (chunk->stride != 0 && chunk->stride != (int32_t)sizeof(float))) {
    capture_fail(capture, "PipeWire delivered an invalid PCM buffer");
    return;
  }
  if (count > CAPTURE_FRAMES - capture->queued) {
    capture_fail(capture, "PipeWire capture overrun");
    return;
  }
  if (count == 0)
    return;
  if (!capture->epoch_sampled) {
    struct pw_time timing = {0};
    /* Each input buffer carries its own cycle time, even when dispatch is
     * late. Graph/device latency is in graph ticks, while the resampler
     * reports buffered frames at the negotiated capture rate. */
    pw_stream_get_time_n(capture->stream, &timing, sizeof(timing));
    const double delay = ailo_audio_capture_latency_ns(
        timing.delay, timing.rate.num, timing.rate.denom, timing.buffered);
    uint64_t cycle_ns = packet->time;
    if (!cycle_ns && timing.now > 0)
      cycle_ns = (uint64_t)timing.now;
    capture->epoch_ms = capture_epoch_ms(capture->stream, cycle_ns, delay);
    /* A failed clock sample affects timed callers only. Always queue PCM. */
    capture->epoch_sampled = 1;
  }
  const size_t write_at = (capture->read_at + capture->queued) % CAPTURE_FRAMES;
  const size_t first = SPA_MIN(count, CAPTURE_FRAMES - write_at);
  if (silence) {
    memset(capture->pcm + write_at, 0, first * sizeof(float));
    memset(capture->pcm, 0, (count - first) * sizeof(float));
  } else {
    const unsigned char *samples = (const unsigned char *)data->data + offset;
    memcpy(capture->pcm + write_at, samples, first * sizeof(float));
    memcpy(capture->pcm, samples + first * sizeof(float),
           (count - first) * sizeof(float));
  }
  capture->queued += count;
  pw_thread_loop_signal(capture->loop, false);
}

static void capture_process(void *user) {
  struct audio_capture_state *capture = user;
  struct pw_buffer *buffer = pw_stream_dequeue_buffer(capture->stream);
  if (!buffer)
    return;
  if (!capture->failure)
    capture_buffer(capture, buffer);
  pw_stream_queue_buffer(capture->stream, buffer);
}

static const struct pw_stream_events capture_events = {
    PW_VERSION_STREAM_EVENTS,
    .state_changed = capture_state,
    .param_changed = capture_format,
    .process = capture_process,
};

static ailo_status capture_open(ailo_audio_capture **out, int playback,
                                ailo_error *error) {
  ailo_error_clear(error);
  if (!out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Capture output is required");
  *out = NULL;
  struct audio_capture_state *capture = calloc(1, sizeof(*capture));
  if (!capture)
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Cannot allocate audio capture");

  capture->shell = (ailo_audio_capture){capture, ailo_audio_capture_read,
                                        ailo_audio_capture_close};
  pw_init(NULL, NULL);
  capture->loop = pw_thread_loop_new("ailo-audio", NULL);
  if (!capture->loop)
    goto unavailable;
  struct pw_properties *props = pw_properties_new(
      PW_KEY_CONFIG_NAME, "ailo-capture.conf", PW_KEY_NODE_NAME,
      playback ? "ailo-playback-mix" : "ailo-default-input", PW_KEY_MEDIA_TYPE,
      "Audio", PW_KEY_MEDIA_CATEGORY, "Capture", PW_KEY_MEDIA_ROLE,
      playback ? "Music" : "Communication", PW_KEY_STREAM_CAPTURE_SINK,
      playback ? "true" : "false", NULL);
  if (!props)
    goto unavailable;
  capture->stream = pw_stream_new_simple(pw_thread_loop_get_loop(capture->loop),
                                         playback ? "ailo playback mix"
                                                  : "ailo default input",
                                         props, &capture_events, capture);
  if (!capture->stream)
    goto unavailable;

  unsigned char format_buffer[512];
  struct spa_pod_builder builder =
      SPA_POD_BUILDER_INIT(format_buffer, sizeof(format_buffer));
  const struct spa_pod *format = spa_format_audio_raw_build(
      &builder, SPA_PARAM_EnumFormat,
      &SPA_AUDIO_INFO_RAW_INIT(.format = SPA_AUDIO_FORMAT_F32,
                               .rate = AILO_SPEECH_SAMPLE_RATE, .channels = 1));
  /* Without RT_PROCESS, callbacks run on the thread loop and hold its lock.
   * The consumer can sleep or run inference without blocking buffer return. */
  if (pw_stream_connect(capture->stream, PW_DIRECTION_INPUT, PW_ID_ANY,
                        PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS,
                        &format, 1) < 0 ||
      pw_thread_loop_start(capture->loop) < 0)
    goto unavailable;
  capture->running = 1;
  *out = &capture->shell;
  return AILO_OK;

unavailable:
  ailo_audio_capture_close(&capture->shell);
  return ailo_error_set(
      error, AILO_IO_FAILED,
      playback ? "Could not open the default PipeWire sink monitor"
               : "Could not open the default PipeWire session input");
}

ailo_status ailo_audio_capture_open(ailo_audio_capture **out,
                                    ailo_error *error) {
  return capture_open(out, 0, error);
}

ailo_status ailo_audio_capture_open_playback(ailo_audio_capture **out,
                                             ailo_error *error) {
  return capture_open(out, 1, error);
}

ailo_status ailo_audio_capture_read(ailo_audio_capture *self, float *out,
                                    size_t capacity, size_t *frames,
                                    unsigned int timeout_ms,
                                    ailo_error *error) {
  ailo_error_clear(error);
  if (frames)
    *frames = 0;
  if (!self || !out || !capacity || !frames)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Capture read requires a handle and output buffer");

  struct audio_capture_state *capture = self->state;
  struct timespec deadline;
  if (pw_thread_loop_get_time(capture->loop, &deadline,
                              (int64_t)timeout_ms * 1000000) < 0)
    return ailo_error_set(error, AILO_IO_FAILED,
                          "Could not read the capture clock");
  pw_thread_loop_lock(capture->loop);
  while (capture->running && timeout_ms && !capture->failure &&
         !capture->queued) {
    const int result = pw_thread_loop_timed_wait_full(capture->loop, &deadline);
    if (result == -ETIMEDOUT)
      break;
    if (result < 0)
      capture_fail(capture, "Could not wait for PipeWire capture");
  }
  const char *failure = capture->failure;
  if (!failure) {
    const size_t count = SPA_MIN(capacity, capture->queued);
    const size_t first = SPA_MIN(count, CAPTURE_FRAMES - capture->read_at);
    memcpy(out, capture->pcm + capture->read_at, first * sizeof(float));
    memcpy(out + first, capture->pcm, (count - first) * sizeof(float));
    capture->queued -= count;
    capture->read_at = (capture->read_at + count) % CAPTURE_FRAMES;
    *frames = count;
  }
  pw_thread_loop_unlock(capture->loop);
  if (failure)
    return ailo_error_set(error, AILO_IO_FAILED, failure);

  /* Graph gain and resampling can overshoot full scale in PipeWire's F32
   * stream. Condition the copy outside the capture loop lock. */
  for (size_t i = 0; i < *frames; ++i) {
    const float sample = out[i];
    if (!isfinite(sample))
      out[i] = 0.0f;
    else if (sample > 1.0f)
      out[i] = 1.0f;
    else if (sample < -1.0f)
      out[i] = -1.0f;
  }
  return AILO_OK;
}

void ailo_audio_capture_stop(ailo_audio_capture *self) {
  if (self) {
    struct audio_capture_state *capture = self->state;
    if (capture->running) {
      pw_thread_loop_stop(capture->loop);
      capture->running = 0;
    }
  }
}

uint64_t ailo_audio_capture_epoch_ms(ailo_audio_capture *self) {
  struct audio_capture_state *capture = self->state;
  pw_thread_loop_lock(capture->loop);
  const uint64_t epoch = capture->epoch_ms;
  pw_thread_loop_unlock(capture->loop);
  return epoch;
}

void ailo_audio_capture_close(ailo_audio_capture *self) {
  if (self) {
    struct audio_capture_state *capture = self->state;
    ailo_audio_capture_stop(self);
    if (capture->stream)
      pw_stream_destroy(capture->stream);
    if (capture->loop)
      pw_thread_loop_destroy(capture->loop);
    pw_deinit();
    free(capture);
  }
}
