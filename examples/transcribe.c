/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/audio_capture.h"
#include "ailo/speech.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static const char usage[] = "Usage: ailo_transcribe_example MODEL.gguf "
                            "[--punctuation MODEL.mnn VOCAB.gguf] [--vulkan]\n";

struct display {
  ailo_speech_punctuation *formatter;
  FILE *output;
  ailo_error error;
  int terminal;
  int preview;
};

static void stop(int signal_number) {
  (void)signal_number;
  stopping = 1;
}

static int print_text(void *user, const void *bytes, size_t count) {
  FILE *output = user;
  return fwrite(bytes, 1, count, output) == count && fflush(output) == 0 ? 1
                                                                         : -1;
}

static int clear_preview(struct display *display) {
  if (!display->preview)
    return 1;
  display->preview = 0;
  return fputs("\r\033[K", stderr) >= 0 && fflush(stderr) == 0;
}

static FILE *transcript_output(void) {
  const int fd = fcntl(STDOUT_FILENO, F_DUPFD_CLOEXEC, 0);
  FILE *output;
  int saved;
  if (fd < 0)
    return NULL;
  output = fdopen(fd, "w");
  if (!output) {
    saved = errno;
    close(fd);
    errno = saved;
    return NULL;
  }
  /* MNN writes startup diagnostics through stdout. Only this example
   * redirects them so callers can pipe the transcript independently. */
  if (dup2(STDERR_FILENO, STDOUT_FILENO) < 0) {
    saved = errno;
    fclose(output);
    errno = saved;
    return NULL;
  }
  return output;
}

static int print_event(void *user, ailo_speech_event event, const char *text,
                       size_t count) {
  struct display *display = user;
  if (event == AILO_SPEECH_INTERIM) {
    if (!display->terminal)
      return 1;
    if (!clear_preview(display))
      return -1;
    display->preview = 1;
    return print_text(stderr, text, count);
  }
  if (!clear_preview(display) ||
      ailo_speech_punctuation_apply(display->formatter, text, count, print_text,
                                    display->output,
                                    &display->error) != AILO_OK)
    return -1;
  return print_text(display->output, "\n", 1);
}

int main(int argc, char **argv) {
  ailo_speech_model_config config = {0};
  ailo_speech_model *model = NULL;
  ailo_speech_stream *stream = NULL;
  ailo_audio_capture *capture = NULL;
  struct sigaction action;
  struct display display = {0};
  ailo_status status;
  ailo_error error;
  const char *punctuation = NULL, *vocab = NULL;
  float pcm[320];
  size_t frames;
  int i;
  if (argc == 2 && strcmp(argv[1], "--help") == 0) {
    fputs(usage, stdout);
    puts("Transcribe English from the default PipeWire input. Ctrl+C stops.");
    return 0;
  }
  if (argc < 2) {
    fputs(usage, stderr);
    return 2;
  }
  config.backend = AILO_BACKEND_CPU;
  for (i = 2; i < argc; ++i) {
    if (strcmp(argv[i], "--vulkan") == 0 && config.backend == AILO_BACKEND_CPU)
      config.backend = AILO_BACKEND_VULKAN;
    else if (strcmp(argv[i], "--punctuation") == 0 && !punctuation &&
             argc - i > 2) {
      punctuation = argv[++i];
      vocab = argv[++i];
    } else {
      fputs(usage, stderr);
      return 2;
    }
  }
  memset(&action, 0, sizeof(action));
  action.sa_handler = stop;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGINT, &action, NULL) != 0) {
    perror("sigaction");
    return 1;
  }
  config.local_path = argv[1];
  display.output = punctuation ? transcript_output() : stdout;
  if (!display.output) {
    perror("ailo_transcribe_example: transcript output");
    return 1;
  }
  display.terminal = isatty(STDERR_FILENO);
  status = ailo_speech_model_open(&config, &model, &error);
  if (status == AILO_OK && !stopping && punctuation)
    status = ailo_speech_punctuation_open(punctuation, vocab,
                                          &display.formatter, &error);
  if (punctuation)
    fflush(stdout);
  if (status == AILO_OK && !stopping)
    status = display.formatter
                 ? ailo_speech_stream_open_events(model, "en-US", print_event,
                                                  &display, &stream, &error)
                 : ailo_speech_stream_open(model, "en-US", print_text, stdout,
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
    if (status == AILO_OK && !display.formatter)
      putchar('\n');
  }
  clear_preview(&display);
  ailo_speech_stream_close(stream);
  ailo_speech_punctuation_close(display.formatter);
  ailo_speech_model_close(model);
  if (punctuation && fclose(display.output) != 0 && status == AILO_OK) {
    perror("ailo_transcribe_example: transcript output");
    return 1;
  }
  if (status != AILO_OK)
    fprintf(stderr, "ailo_transcribe_example: %s\n",
            status == AILO_SINK_FAILED && display.error.status != AILO_OK
                ? display.error.message
                : error.message);
  return status == AILO_OK ? 0 : 1;
}
