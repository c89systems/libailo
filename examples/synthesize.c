/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/audio_playback.h"
#include "ailo/tts.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

typedef struct output {
  ailo_tts_wav *wav;
  ailo_audio_playback *playback;
} output;

enum input_event { INPUT_IGNORE, INPUT_TEXT, INPUT_TURN, INPUT_END };

typedef struct terminal_input {
  enum { KEY_TEXT, KEY_ESCAPE, KEY_CSI } state;
  int pasting, length;
  unsigned char parameters[3];
} terminal_input;

static volatile sig_atomic_t stop;

static void interrupt(int signal_number) {
  (void)signal_number;
  stop = 1;
}

static int failed(const char *message) {
  fprintf(stderr, "synthesize: %s\n", message);
  return 1;
}

static int progress(void *user, unsigned file, unsigned files,
                    ailo_u64 received, ailo_u64 total) {
  (void)user;
  (void)file;
  (void)files;
  (void)received;
  (void)total;
  return !stop;
}

static int samples(void *user, const float *pcm, size_t frames) {
  output *out = user;
  if (stop)
    return 0;
  return out->wav ? ailo_tts_wav_write(out->wav, pcm, frames)
                  : out->playback->write(out->playback, pcm, frames);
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

static enum input_event terminal_key(terminal_input *input,
                                     unsigned char byte) {
  if (byte == '\033') {
    input->state = KEY_ESCAPE;
    input->length = 0;
    return INPUT_IGNORE;
  }
  if (input->state == KEY_ESCAPE) {
    input->state = byte == '[' ? KEY_CSI : KEY_TEXT;
    if (input->state == KEY_CSI)
      return INPUT_IGNORE;
  }
  if (input->state == KEY_CSI) {
    if (byte >= '@' && byte <= '~') {
      /* Terminals mark a clipboard paste with CSI 200~ and CSI 201~. */
      if (byte == '~' && input->length == 3 && input->parameters[0] == '2' &&
          input->parameters[1] == '0' &&
          (input->parameters[2] == '0' || input->parameters[2] == '1'))
        input->pasting = input->parameters[2] == '0';
      input->state = KEY_TEXT;
    } else if (input->length < 3) {
      input->parameters[input->length++] = byte;
    } else {
      input->length = 4;
    }
    return INPUT_IGNORE;
  }
  if (byte == '\004' && !input->pasting)
    return INPUT_END;
  if (byte == '\n' || byte == '\r')
    return input->pasting ? INPUT_TEXT : INPUT_TURN;
  if ((byte < ' ' && byte != '\t') || byte == '\177')
    return INPUT_IGNORE;
  return INPUT_TEXT;
}

static void paste_mode(FILE *terminal, int enabled) {
  if (!terminal)
    return;
  fputs(enabled ? "\033[?2004h" : "\033[?2004l", terminal);
  fflush(terminal);
}

int main(int argc, char **argv) {
  ailo_tts_model_config config = {0};
  ailo_tts_model *model = NULL;
  ailo_tts_stream *stream = NULL;
  ailo_status status = AILO_OK;
  ailo_error error;
  struct sigaction action;
  struct termios saved;
  output out;
  char text[1024];
  ssize_t count;
  const int terminal = isatty(STDIN_FILENO);
  int typing = 0;
  FILE *controls = NULL;
  terminal_input input = {0};
  enum input_event event;
  int result = 1;
  const int prepare = argc == 2 && !strcmp(argv[1], "--prepare");
  const char *offline = getenv("TTS_OFFLINE");

  if (!prepare && argc != 3 && argc != 4) {
    fprintf(stderr,
            "Usage: %s {MODEL.tmod|--default} SPEAKER [OUT.wav]\n"
            "       %s --prepare\n",
            argv[0], argv[0]);
    return 2;
  }
  memset(&out, 0, sizeof(out));
  memset(&action, 0, sizeof(action));
  action.sa_handler = interrupt;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGINT, &action, NULL) || sigaction(SIGTERM, &action, NULL) ||
      sigaction(SIGHUP, &action, NULL)) {
    perror("synthesize: sigaction");
    return 1;
  }
  config.source.cache_root = getenv("TTS_CACHE_DIR");
  config.source.offline = offline && !strcmp(offline, "1");
  config.source.progress = progress;
  if (prepare) {
    char *path = NULL;
    status = ailo_tts_model_acquire(&config, &path, &error);
    if (status == AILO_OK)
      result = puts(path) == EOF;
    ailo_string_free(path);
    goto done;
  }
  if (strcmp(argv[1], "--default"))
    config.source.local_path = argv[1];
  config.speaker = argv[2];
  status = ailo_tts_model_open(&config, &model, &error);
  if (status != AILO_OK)
    goto done;
  status = argc == 4 ? ailo_tts_wav_open(argv[3], &out.wav, &error)
                     : ailo_audio_playback_open(&out.playback, &error);
  if (status != AILO_OK)
    goto done;
  if (terminal) {
    if (begin_typing(&saved)) {
      perror("synthesize: terminal");
      goto done;
    }
    typing = 1;
    if (isatty(STDOUT_FILENO))
      controls = stdout;
    else if (isatty(STDERR_FILENO))
      controls = stderr;
    paste_mode(controls, 1);
    fputs("Type to speak. Enter ends a turn. Ctrl+D exits.\n", stderr);
  }
  while (!stop) {
    count = read(STDIN_FILENO, text, terminal ? 1 : sizeof(text));
    if (count < 0 && errno == EINTR)
      continue;
    if (count < 0) {
      perror("synthesize: stdin");
      goto done;
    }
    event = count ? INPUT_TEXT : INPUT_END;
    if (count && terminal)
      event = terminal_key(&input, (unsigned char)text[0]);
    if (event == INPUT_IGNORE)
      continue;
    if (event == INPUT_TURN || event == INPUT_END) {
      if (stream) {
        status = ailo_tts_stream_finish(stream, &error);
        if (status != AILO_OK)
          goto done;
        ailo_tts_stream_close(stream);
        stream = NULL;
      }
      if (event == INPUT_END)
        break;
      continue;
    }
    /* Treat clipboard wraps as spaces so a sentence can span lines. */
    if (terminal && input.pasting && (text[0] == '\n' || text[0] == '\r'))
      text[0] = ' ';
    if (!stream) {
      status =
          ailo_tts_stream_open(model, NULL, samples, &out, &stream, &error);
      if (status != AILO_OK)
        goto done;
    }
    status = ailo_tts_stream_push(stream, text, (size_t)count, &error);
    if (status != AILO_OK)
      goto done;
  }
  if (!stop && out.playback)
    status = out.playback->drain(out.playback, &error);
  if (status != AILO_OK && !stop)
    goto done;
  result = 0;

done:
  if (stop && status == AILO_CANCELLED)
    result = 0;
  else if (status != AILO_OK && result)
    failed(error.message);
  paste_mode(controls, 0);
  if (typing && tcsetattr(STDIN_FILENO, TCSANOW, &saved)) {
    perror("synthesize: restore terminal");
    result = 1;
  }
  ailo_tts_stream_close(stream);
  if (out.playback)
    out.playback->close(out.playback);
  if (out.wav && ailo_tts_wav_close(out.wav, &error) != AILO_OK)
    result = failed(error.message);
  ailo_tts_model_close(model);
  return result;
}
