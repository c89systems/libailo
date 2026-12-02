/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * PipeWire stream setup follows libailo's adaptation of PipeWire's
 * audio-capture.c example, copyright (c) 2022 Wim Taymans, MIT. */
#include "ailo/audio_playback.h"
#include "ailo_error_internal.h"

#include <errno.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <stdlib.h>
#include <string.h>

/* Queue enough PCM to synthesize the next sentence during playback.
 * The PipeWire callback can start playing as soon as frames arrive. */
#define PLAYBACK_FRAMES (4U * AILO_TTS_SAMPLE_RATE)
#define PLAYBACK_TIMEOUT_NS (8 * SPA_NSEC_PER_SEC)

struct audio_playback_state {
  ailo_audio_playback shell;
  struct pw_thread_loop *loop;
  struct pw_stream *stream;
  float pcm[PLAYBACK_FRAMES];
  size_t read_at, queued;
  int running, started, failed, sealed, flushing, drained;
};

static int playback_write(ailo_audio_playback *self, const float *pcm,
                          size_t frames) {
  return ailo_audio_playback_write(self, pcm, frames);
}

static void playback_state(void *user, enum pw_stream_state old_state,
                           enum pw_stream_state state, const char *message) {
  struct audio_playback_state *p = user;
  (void)message;
  if (state == PW_STREAM_STATE_STREAMING)
    p->started = 1;
  if (state == PW_STREAM_STATE_ERROR ||
      (state == PW_STREAM_STATE_UNCONNECTED &&
       old_state != PW_STREAM_STATE_UNCONNECTED))
    p->failed = 1;
  pw_thread_loop_signal(p->loop, false);
}

static void playback_format(void *user, uint32_t id,
                            const struct spa_pod *param) {
  struct audio_playback_state *p = user;
  struct spa_audio_info_raw format = {0};
  if (id != SPA_PARAM_Format || !param)
    return;
  if (spa_format_audio_raw_parse(param, &format) < 0 ||
      format.format != SPA_AUDIO_FORMAT_F32 ||
      format.rate != AILO_TTS_SAMPLE_RATE || format.channels != 1) {
    p->failed = 1;
    pw_thread_loop_signal(p->loop, false);
  }
}

static void playback_process(void *user) {
  struct audio_playback_state *p = user;
  struct pw_buffer *out = pw_stream_dequeue_buffer(p->stream);
  struct spa_data *d;
  size_t frames, count, first;
  float *target;

  if (!out)
    return;
  if (!out->buffer || out->buffer->n_datas != 1 || !out->buffer->datas ||
      !out->buffer->datas[0].chunk || !out->buffer->datas[0].data) {
    p->failed = 1;
    pw_thread_loop_signal(p->loop, false);
    pw_stream_queue_buffer(p->stream, out);
    return;
  }
  d = &out->buffer->datas[0];
  frames = d->maxsize / sizeof(float);
  if (out->requested && out->requested < frames)
    frames = out->requested;
  if (p->sealed && frames > p->queued)
    frames = p->queued;
  count = SPA_MIN(frames, p->queued);
  first = SPA_MIN(count, PLAYBACK_FRAMES - p->read_at);
  target = d->data;
  memcpy(target, p->pcm + p->read_at, first * sizeof(float));
  memcpy(target + first, p->pcm, (count - first) * sizeof(float));
  memset(target + count, 0, (frames - count) * sizeof(float));
  p->read_at = (p->read_at + count) % PLAYBACK_FRAMES;
  p->queued -= count;

  d->chunk->offset = 0;
  d->chunk->size = frames * sizeof(float);
  d->chunk->stride = sizeof(float);
  d->chunk->flags = 0;
  out->size = frames;
  pw_stream_queue_buffer(p->stream, out);
  if (count)
    pw_thread_loop_signal(p->loop, false);
}

static void playback_drained(void *user) {
  struct audio_playback_state *p = user;
  if (p->flushing)
    p->drained = 1;
  pw_thread_loop_signal(p->loop, false);
}

static const struct pw_stream_events playback_events = {
    PW_VERSION_STREAM_EVENTS,         .state_changed = playback_state,
    .param_changed = playback_format, .process = playback_process,
    .drained = playback_drained,
};

ailo_status ailo_audio_playback_open(ailo_audio_playback **out,
                                     ailo_error *error) {
  if (!out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Playback output is required");
  *out = NULL;
  struct audio_playback_state *p = calloc(1, sizeof(*p));
  if (!p)
    return ailo_error_set(error, AILO_NO_MEMORY, "Could not allocate playback");
  p->shell = (ailo_audio_playback){p, playback_write, ailo_audio_playback_drain,
                                   ailo_audio_playback_close};
  pw_init(NULL, NULL);
  p->loop = pw_thread_loop_new("ailo-tts", NULL);
  if (!p->loop)
    goto failed;
  struct pw_properties *props = pw_properties_new(
      PW_KEY_CONFIG_NAME, "ailo-capture.conf", PW_KEY_NODE_NAME,
      "ailo-tts-playback", PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY,
      "Playback", PW_KEY_MEDIA_ROLE, "Speech", NULL);
  if (!props)
    goto failed;
  p->stream =
      pw_stream_new_simple(pw_thread_loop_get_loop(p->loop),
                           "ailo speech output", props, &playback_events, p);
  if (!p->stream)
    goto failed;

  unsigned char format_buffer[512];
  struct spa_pod_builder builder =
      SPA_POD_BUILDER_INIT(format_buffer, sizeof(format_buffer));
  const struct spa_pod *format = spa_format_audio_raw_build(
      &builder, SPA_PARAM_EnumFormat,
      &SPA_AUDIO_INFO_RAW_INIT(.format = SPA_AUDIO_FORMAT_F32,
                               .rate = AILO_TTS_SAMPLE_RATE, .channels = 1));
  /* The process callback runs under the thread loop lock, like capture. */
  if (pw_stream_connect(p->stream, PW_DIRECTION_OUTPUT, PW_ID_ANY,
                        PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS,
                        &format, 1) < 0 ||
      pw_thread_loop_start(p->loop) < 0)
    goto failed;
  p->running = 1;
  *out = &p->shell;
  ailo_error_clear(error);
  return AILO_OK;
failed:
  ailo_audio_playback_close(&p->shell);
  return ailo_error_set(error, AILO_IO_FAILED,
                        "Could not open the default PipeWire audio output");
}

int ailo_audio_playback_write(void *user, const float *pcm, size_t frames) {
  ailo_audio_playback *self = user;
  struct audio_playback_state *p = self ? self->state : NULL;
  int ok;
  if (!p || (!pcm && frames))
    return -1;

  pw_thread_loop_lock(p->loop);
  while (!p->failed && !p->sealed && frames) {
    if (p->queued == PLAYBACK_FRAMES) {
      struct timespec deadline;
      int waited;
      /* Allow the device a full timeout to make room for more samples.
       * Signals that leave the queue full do not extend that wait. */
      if (pw_thread_loop_get_time(p->loop, &deadline, PLAYBACK_TIMEOUT_NS) < 0)
        goto done;
      do {
        waited = pw_thread_loop_timed_wait_full(p->loop, &deadline);
      } while (waited >= 0 && !p->failed && !p->sealed &&
               p->queued == PLAYBACK_FRAMES);
      if (waited < 0 && p->queued == PLAYBACK_FRAMES)
        goto done;
      continue;
    }
    const size_t at = (p->read_at + p->queued) % PLAYBACK_FRAMES;
    size_t count = SPA_MIN(frames, PLAYBACK_FRAMES - p->queued);
    count = SPA_MIN(count, PLAYBACK_FRAMES - at);
    memcpy(p->pcm + at, pcm, count * sizeof(float));
    p->queued += count;
    pcm += count;
    frames -= count;
  }
done:
  ok = !p->failed && !p->sealed && frames == 0;
  pw_thread_loop_unlock(p->loop);
  return ok ? 1 : -1;
}

ailo_status ailo_audio_playback_drain(ailo_audio_playback *self,
                                      ailo_error *error) {
  struct timespec deadline;
  if (!self)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Missing playback");
  struct audio_playback_state *p = self->state;
  if (pw_thread_loop_get_time(p->loop, &deadline, PLAYBACK_TIMEOUT_NS) < 0)
    return ailo_error_set(error, AILO_IO_FAILED,
                          "Could not read playback clock");
  pw_thread_loop_lock(p->loop);
  p->sealed = 1;
  while (!p->failed && p->queued)
    if (pw_thread_loop_timed_wait_full(p->loop, &deadline) < 0)
      break;
  if (!p->failed && !p->queued && !p->flushing) {
    if (!p->started)
      p->drained = 1;
    else {
      p->flushing = 1;
      if (pw_stream_flush(p->stream, true) < 0)
        p->failed = 1;
    }
  }
  while (!p->failed && p->flushing && !p->drained)
    if (pw_thread_loop_timed_wait_full(p->loop, &deadline) < 0)
      break;
  const int ok = !p->failed && p->drained;
  pw_thread_loop_unlock(p->loop);
  if (!ok)
    return ailo_error_set(error, AILO_IO_FAILED,
                          "PipeWire playback could not drain");
  ailo_error_clear(error);
  return AILO_OK;
}

void ailo_audio_playback_close(ailo_audio_playback *self) {
  if (!self)
    return;
  struct audio_playback_state *p = self->state;
  if (p->running)
    pw_thread_loop_stop(p->loop);
  if (p->stream)
    pw_stream_destroy(p->stream);
  if (p->loop)
    pw_thread_loop_destroy(p->loop);
  pw_deinit();
  free(p);
}
