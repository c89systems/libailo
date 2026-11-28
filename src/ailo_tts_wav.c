/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/tts.h"
#include "ailo_error_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct tts_wav_state {
  ailo_tts_wav shell;
  FILE *file;
  ailo_u32 bytes;
  ailo_status failure;
};

static int wav_write(ailo_tts_wav *self, const float *pcm, size_t frames) {
  return ailo_tts_wav_write(self, pcm, frames);
}

static void put_word(unsigned char *out, ailo_u32 n) {
  out[0] = (unsigned char)n;
  out[1] = (unsigned char)(n >> 8);
}

static void put_dword(unsigned char *out, ailo_u32 n) {
  put_word(out, n);
  put_word(out + 2, n >> 16);
}

static int header(FILE *file, ailo_u32 bytes) {
  unsigned char data[44];
  memcpy(data, "RIFF", 4);
  put_dword(data + 4, 36U + bytes);
  memcpy(data + 8, "WAVEfmt ", 8);
  put_dword(data + 16, 16);
  put_word(data + 20, 1);
  put_word(data + 22, 1);
  put_dword(data + 24, AILO_TTS_SAMPLE_RATE);
  put_dword(data + 28, 2 * AILO_TTS_SAMPLE_RATE);
  put_word(data + 32, 2);
  put_word(data + 34, 16);
  memcpy(data + 36, "data", 4);
  put_dword(data + 40, bytes);
  return fwrite(data, 1, sizeof(data), file) == sizeof(data);
}

ailo_status ailo_tts_wav_open(const char *path, ailo_tts_wav **out,
                              ailo_error *error) {
  struct tts_wav_state *wav;

  if (out)
    *out = NULL;
  if (!path || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Missing WAV path");
  wav = calloc(1, sizeof(*wav));
  if (!wav)
    return ailo_error_set(error, AILO_NO_MEMORY, "Could not allocate WAV sink");
  wav->file = fopen(path, "wb");
  if (!wav->file || fseek(wav->file, 0, SEEK_SET) || !header(wav->file, 0)) {
    if (wav->file)
      fclose(wav->file);
    free(wav);
    return ailo_error_set(error, AILO_IO_FAILED,
                          "Could not open a seekable WAV output");
  }
  wav->shell.state = wav;
  wav->shell.write = wav_write;
  wav->shell.close = ailo_tts_wav_close;
  *out = &wav->shell;
  ailo_error_clear(error);
  return AILO_OK;
}

int ailo_tts_wav_write(void *user, const float *pcm, size_t frames) {
  ailo_tts_wav *self = user;
  struct tts_wav_state *wav = self ? self->state : NULL;
  unsigned char bytes[1024];
  size_t count, i;
  int value;
  float sample;

  if (!wav || (!pcm && frames) || wav->failure)
    return -1;
  if (frames > (0xffffffffU - 36U - wav->bytes) / 2) {
    wav->failure = AILO_OUT_OF_RANGE;
    return -1;
  }
  while (frames) {
    count = frames < sizeof(bytes) / 2 ? frames : sizeof(bytes) / 2;
    for (i = 0; i < count; ++i) {
      sample = pcm[i];
      if (sample >= 1.0f)
        value = 32767;
      else if (sample <= -1.0f)
        value = -32768;
      else if (sample == sample)
        value = (int)(sample * 32768.0f);
      else
        value = 0;
      put_word(bytes + 2 * i, (ailo_u32)value);
    }
    if (fwrite(bytes, 2, count, wav->file) != count) {
      wav->failure = AILO_IO_FAILED;
      return -1;
    }
    wav->bytes += (ailo_u32)(2 * count);
    pcm += count;
    frames -= count;
  }
  return 1;
}

ailo_status ailo_tts_wav_close(ailo_tts_wav *self, ailo_error *error) {
  struct tts_wav_state *wav;
  ailo_status status;
  if (!self)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Missing WAV sink");
  wav = self->state;
  status = wav->failure;
  if (fseek(wav->file, 0, SEEK_SET) || !header(wav->file, wav->bytes))
    status = AILO_IO_FAILED;
  if (fclose(wav->file))
    status = AILO_IO_FAILED;
  free(wav);
  if (status != AILO_OK)
    return ailo_error_set(error, status, "Could not finish WAV output");
  ailo_error_clear(error);
  return AILO_OK;
}
