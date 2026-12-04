/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/remote_transcription.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t stopping;
static const char usage[] =
    "Usage: ailo_remote_transcribe_example [--mix] [--diarization]\n"
    "Set AILO_SERVER_URL to the full wss:// endpoint and AILO_API_KEY to "
    "its Bearer token. AILO_CA_FILE can select a TLS trust file. "
    "AILO_REMOTE_TIMEOUT_MS overrides startup and I/O timeouts.\n";

static void stop(int unused) {
  (void)unused;
  stopping = 1;
}

struct display {
  int labels, wrote, new_speaker;
  unsigned speaker, flags;
};

static int print(void *user, const ailo_transcription_event *event) {
  struct display *out = user;
  if (event->kind == AILO_TRANSCRIPTION_DIARIZATION) {
    out->speaker = event->speaker;
    out->flags = event->flags;
    out->new_speaker = 1;
  } else if (event->kind == AILO_TRANSCRIPTION_TURN_END) {
    out->new_speaker = 0;
  } else {
    if (out->wrote &&
        ((out->labels && out->new_speaker) ||
         !(event->flags & AILO_SPEECH_TURN_CONTIGUOUS)) &&
        fputc(' ', stdout) == EOF)
      return -1;
    if (out->labels && out->new_speaker) {
      const int overlap = out->flags & AILO_SPEECH_TURN_OVERLAP;
      if (out->speaker ? printf("[Person %u%s] ", out->speaker,
                                overlap ? ", overlap" : "") < 0
                       : fputs(overlap ? "[Overlap] " : "[Unknown speaker] ",
                               stdout) == EOF)
        return -1;
    }
    out->new_speaker = 0;
    out->wrote = 1;
    if (fwrite(event->text, 1, event->text_size, stdout) != event->text_size ||
        fflush(stdout) == EOF)
      return -1;
  }
  return 1;
}

int main(int argc, char **argv) {
  ailo_remote_transcription_config config = {0};
  ailo_remote_transcription *client = NULL;
  struct sigaction action = {0};
  struct display out = {0};
  ailo_error error;
  ailo_status status;
  const char *limit = getenv("AILO_REMOTE_TIMEOUT_MS");
  int i;
  config.url = getenv("AILO_SERVER_URL");
  config.bearer_token = getenv("AILO_API_KEY");
  config.ca_file = getenv("AILO_CA_FILE");
  config.input = AILO_SPEECH_INPUT_MICROPHONE;
  for (i = 1; i < argc; ++i) {
    if (!strcmp(argv[i], "--help")) {
      fputs(usage, stdout);
      return 0;
    }
    if (!strcmp(argv[i], "--mix"))
      config.input = AILO_SPEECH_INPUT_PLAYBACK;
    else if (!strcmp(argv[i], "--diarization"))
      out.labels = 1;
    else {
      fputs(usage, stderr);
      return 2;
    }
  }
  if (!config.url || !config.bearer_token) {
    fputs(usage, stderr);
    return 2;
  }
  if (limit && *limit) {
    char *end;
    unsigned long value;
    errno = 0;
    value = strtoul(limit, &end, 10);
    if (*limit < '0' || *limit > '9' || *end || errno || value > 3600000UL) {
      fputs("AILO_REMOTE_TIMEOUT_MS must be from 0 to 3600000\n", stderr);
      return 2;
    }
    config.timeout_ms = (unsigned)value;
  }
  action.sa_handler = stop;
  if (sigemptyset(&action.sa_mask) < 0 ||
      sigaction(SIGINT, &action, NULL) < 0 ||
      sigaction(SIGTERM, &action, NULL) < 0) {
    perror("remote dictation signal setup");
    return 1;
  }
  status = ailo_remote_transcription_new(&config, print, &out, &client, &error);
  while (status == AILO_OK && !stopping)
    status = client->poll(client, 50, &error);
  if (status == AILO_OK)
    status = client->finish(client, &error);
  if (client)
    client->destroy(client);
  if (status != AILO_OK)
    fprintf(stderr, "remote dictation: %s\n", error.message);
  return status == AILO_OK ? 0 : 1;
}
