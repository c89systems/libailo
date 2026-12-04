/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/speech_receiver.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static const char usage[] = "Usage: ailo_transcribe_example MODEL.gguf "
                            "[--language LOCALE|auto] "
                            "[--punctuation MODEL.mnn VOCAB.gguf] "
                            "[--vad MODEL.gguf] [--diarization MODEL.gguf] "
                            "[--mix] [--vulkan]\n";

struct display {
  FILE *output;
  int committed, speaker_labels, open_turn;
  unsigned speaker, flags;
};

static void stop(int signal_number) {
  (void)signal_number;
  stopping = 1;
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

static int print_label(FILE *output, unsigned speaker, unsigned flags) {
  const int overlap = flags & AILO_SPEECH_TURN_OVERLAP;
  if (speaker)
    return fprintf(output, "[Person %u%s] ", speaker,
                   overlap ? ", overlap" : "");
  return fputs(overlap ? "[Overlap] " : "[Unknown speaker] ", output);
}

static int print_event(void *user, ailo_speech_event event, unsigned speaker,
                       unsigned flags, const char *text, size_t count) {
  struct display *display = user;
  FILE *output = display->output;
  if (count) {
    const unsigned attribution = flags & AILO_SPEECH_TURN_OVERLAP;
    const int label = display->speaker_labels &&
                      (!display->open_turn || display->speaker != speaker ||
                       display->flags != attribution);
    if ((display->committed &&
         (label || !(flags & AILO_SPEECH_TURN_CONTIGUOUS)) &&
         fputc(' ', output) == EOF) ||
        (label && print_label(output, speaker, attribution) < 0) ||
        fwrite(text, 1, count, output) != count || fflush(output) != 0)
      return -1;
    display->committed = 1;
    display->open_turn = 1;
    display->speaker = speaker;
    display->flags = attribution;
  }
  if (event == AILO_SPEECH_FINAL)
    display->open_turn = 0;
  return 1;
}

int main(int argc, char **argv) {
  ailo_speech_receiver_config config = {0};
  ailo_artifact_source model = {0}, punctuation = {0}, vocabulary = {0};
  ailo_artifact_source vad = {0}, diarization = {0};
  ailo_speech_receiver *receiver = NULL;
  struct sigaction action;
  struct display display = {0};
  ailo_status status;
  ailo_error error;
  int i;
  if (argc == 2 && strcmp(argv[1], "--help") == 0) {
    fputs(usage, stdout);
    puts("Transcribe from PipeWire. The language defaults to en-US. Use "
         "--language auto with a multilingual model. --mix listens to desktop "
         "playback. Ctrl+C stops.");
    return 0;
  }
  if (argc < 2) {
    fputs(usage, stderr);
    return 2;
  }
  config.backend = AILO_BACKEND_CPU;
  config.input = AILO_SPEECH_INPUT_MICROPHONE;
  model.local_path = argv[1];
  config.recognizer = &model;
  for (i = 2; i < argc; ++i) {
    if (strcmp(argv[i], "--vulkan") == 0 && config.backend == AILO_BACKEND_CPU)
      config.backend = AILO_BACKEND_VULKAN;
    else if (strcmp(argv[i], "--language") == 0 && !config.language &&
             argc - i > 1 && argv[i + 1][0] && argv[i + 1][0] != '-')
      config.language = argv[++i];
    else if (strcmp(argv[i], "--punctuation") == 0 &&
             !config.enable_punctuation && argc - i > 2) {
      punctuation.local_path = argv[++i];
      vocabulary.local_path = argv[++i];
      config.enable_punctuation = 1;
      config.punctuation_model = &punctuation;
      config.punctuation_vocabulary = &vocabulary;
    } else if (strcmp(argv[i], "--vad") == 0 && !config.enable_vad &&
               argc - i > 1) {
      vad.local_path = argv[++i];
      config.enable_vad = 1;
      config.vad = &vad;
    } else if (strcmp(argv[i], "--diarization") == 0 &&
               !config.enable_diarization && argc - i > 1) {
      diarization.local_path = argv[++i];
      config.enable_diarization = 1;
      config.diarization = &diarization;
    } else if (strcmp(argv[i], "--mix") == 0 &&
               config.input == AILO_SPEECH_INPUT_MICROPHONE) {
      config.input = AILO_SPEECH_INPUT_PLAYBACK;
    } else {
      fputs(usage, stderr);
      return 2;
    }
  }
  if (!config.language)
    config.language = "en-US";
  display.speaker_labels = config.enable_diarization;
  memset(&action, 0, sizeof(action));
  action.sa_handler = stop;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGINT, &action, NULL) != 0) {
    perror("sigaction");
    return 1;
  }
  display.output = config.enable_punctuation ? transcript_output() : stdout;
  if (!display.output) {
    perror("ailo_transcribe_example: transcript output");
    return 1;
  }
  status = ailo_speech_receiver_new(&config, print_event, &display, &receiver,
                                    &error);
  if (config.enable_punctuation)
    fflush(stdout);
  while (status == AILO_OK && !stopping)
    status = receiver->poll(receiver, 50, &error);
  if (status == AILO_OK)
    status = receiver->finish(receiver, &error);
  ailo_speech_receiver_destroy(receiver);
  if (config.enable_punctuation && fclose(display.output) != 0 &&
      status == AILO_OK) {
    perror("ailo_transcribe_example: transcript output");
    return 1;
  }
  if (status != AILO_OK)
    fprintf(stderr, "ailo_transcribe_example: %s\n", error.message);
  return status == AILO_OK ? 0 : 1;
}
