/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/audio_capture.h"
#include "ailo/speech.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>

static volatile sig_atomic_t stopping;

static void stop(int signal_number) {
  (void)signal_number;
  stopping = 1;
}

static int print_text(void *user, const void *bytes, size_t count) {
  FILE *output = user;
  return fwrite(bytes, 1, count, output) == count && fflush(output) == 0 ? 1
                                                                         : -1;
}

int main(int argc, char **argv) {
  ailo_speech_model_config config = {0};
  ailo_speech_model *model = NULL;
  ailo_speech_stream *stream = NULL;
  ailo_audio_capture *capture = NULL;
  struct sigaction action;
  ailo_status status;
  ailo_error error;
  float pcm[320];
  size_t frames;
  if (argc == 2 && strcmp(argv[1], "--help") == 0) {
    puts("Usage: ailo_transcribe_example MODEL.gguf [--vulkan]");
    puts("Transcribe English from the default PipeWire input. Ctrl+C stops.");
    return 0;
  }
  if (argc < 2 || argc > 3 || (argc == 3 && strcmp(argv[2], "--vulkan") != 0)) {
    fputs("Usage: ailo_transcribe_example MODEL.gguf [--vulkan]\n", stderr);
    return 2;
  }
  memset(&action, 0, sizeof(action));
  action.sa_handler = stop;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGINT, &action, NULL) != 0) {
    perror("sigaction");
    return 1;
  }
  config.local_path = argv[1];
  config.backend = argc == 3 ? AILO_BACKEND_VULKAN : AILO_BACKEND_CPU;
  status = ailo_speech_model_open(&config, &model, &error);
  if (status == AILO_OK && !stopping)
    status = ailo_speech_stream_open(model, "en-US", print_text, stdout,
                                     &stream, &error);
  if (status == AILO_OK && !stopping)
    status = ailo_audio_capture_open(&capture, &error);
  while (status == AILO_OK && !stopping) {
    status = ailo_audio_capture_read(capture, pcm, sizeof(pcm) / sizeof(pcm[0]),
                                     &frames, 50, &error);
    /* Flush audio already read if SIGINT arrived during the read. */
    if (status == AILO_OK && frames)
      status = ailo_speech_stream_push(stream, pcm, frames, &error);
  }
  ailo_audio_capture_close(capture);
  if (stream && status == AILO_OK) {
    status = ailo_speech_stream_finish(stream, &error);
    if (status == AILO_OK)
      putchar('\n');
  }
  ailo_speech_stream_close(stream);
  ailo_speech_model_close(model);
  if (status != AILO_OK)
    fprintf(stderr, "ailo_transcribe_example: %s\n", error.message);
  return status == AILO_OK ? 0 : 1;
}
