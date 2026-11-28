/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/audio_playback.h"
#include "ailo/tts.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

typedef struct output {
  ailo_tts_wav *wav;
  ailo_audio_playback *playback;
} output;

static volatile sig_atomic_t stop;

static void interrupt(int signal_number) {
  (void)signal_number;
  stop = 1;
}

static int samples(void *user, const float *pcm, size_t frames) {
  output *out = user;
  if (stop)
    return 0;
  if (out->wav)
    return ailo_tts_wav_write(out->wav, pcm, frames);
  return ailo_audio_playback_write(out->playback, pcm, frames);
}

static int begin_typing(struct termios *saved) {
  struct termios input;
  if (tcgetattr(STDIN_FILENO, saved))
    return -1;
  input = *saved;
  /* Read keystrokes immediately while retaining echo and signals. */
  input.c_lflag &= (tcflag_t)~ICANON;
  input.c_cc[VMIN] = 1;
  input.c_cc[VTIME] = 0;
  return tcsetattr(STDIN_FILENO, TCSANOW, &input);
}

int main(int argc, char **argv) {
  ailo_tts_model_config config;
  ailo_tts_model *model = NULL;
  ailo_tts_stream *stream = NULL;
  ailo_error error;
  struct sigaction action;
  struct termios saved;
  output out;
  ailo_status status, close_status;
  char text[1024];
  ssize_t count;
  const int terminal = isatty(STDIN_FILENO);
  int eof, end_turn;
  int result = 1;

  if (argc != 4 && argc != 5) {
    fprintf(stderr, "Usage: %s MODEL.gguf VOCAB.gguf VOICE.gguf [OUT.wav]\n",
            argv[0]);
    return 2;
  }
  memset(&config, 0, sizeof(config));
  memset(&out, 0, sizeof(out));
  memset(&action, 0, sizeof(action));
  action.sa_handler = interrupt;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGINT, &action, NULL) || sigaction(SIGTERM, &action, NULL) ||
      sigaction(SIGHUP, &action, NULL)) {
    perror("synthesize: sigaction");
    return 1;
  }
  if (terminal) {
    if (begin_typing(&saved)) {
      perror("synthesize: terminal");
      return 1;
    }
    fputs("Type to speak. Enter ends a turn. Ctrl+D exits.\n", stderr);
  }
  config.model_path = argv[1];
  config.vocab_path = argv[2];
  config.voice_path = argv[3];
  status = ailo_tts_model_open(&config, &model, &error);
  if (status != AILO_OK)
    goto done;
  status = argc == 5 ? ailo_tts_wav_open(argv[4], &out.wav, &error)
                     : ailo_audio_playback_open(&out.playback, &error);
  if (status != AILO_OK)
    goto done;
  while (!stop) {
    count = read(STDIN_FILENO, text, terminal ? 1 : sizeof(text));
    if (count < 0 && errno == EINTR)
      continue;
    if (count < 0) {
      perror("synthesize: stdin");
      goto done;
    }
    eof = !count || (terminal && text[0] == '\004');
    end_turn = eof || (terminal && (text[0] == '\n' || text[0] == '\r'));
    if (end_turn) {
      if (stream) {
        status = ailo_tts_stream_finish(stream, &error);
        ailo_tts_stream_close(stream);
        stream = NULL;
      }
      if (eof || status != AILO_OK)
        break;
      continue;
    }
    if (terminal && (((unsigned char)text[0] < ' ' && text[0] != '\t') ||
                     text[0] == '\177'))
      continue;
    if (!stream) {
      status = ailo_tts_stream_open(model, samples, &out, &stream, &error);
      if (status != AILO_OK)
        break;
    }
    status = ailo_tts_stream_push(stream, text, (size_t)count, &error);
    if (status != AILO_OK)
      break;
  }
  if (!stop && status == AILO_OK && out.playback)
    status = ailo_audio_playback_drain(out.playback, &error);
  result = status != AILO_OK && !(stop && status == AILO_CANCELLED);

done:
  if (terminal && tcsetattr(STDIN_FILENO, TCSANOW, &saved)) {
    perror("synthesize: restore terminal");
    result = 1;
  }
  if (status != AILO_OK && !(stop && status == AILO_CANCELLED))
    fprintf(stderr, "synthesize: %s\n", error.message);
  ailo_tts_stream_close(stream);
  ailo_audio_playback_close(out.playback);
  if (out.wav) {
    close_status = ailo_tts_wav_close(out.wav, &error);
    if (close_status != AILO_OK) {
      fprintf(stderr, "synthesize: %s\n", error.message);
      result = 1;
    }
  }
  ailo_tts_model_close(model);
  return result;
}
