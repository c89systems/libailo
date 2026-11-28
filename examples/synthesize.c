/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/audio_playback.h"
#include "ailo/tts.h"
#include "vox.h"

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

static int play_ready(vox_session *session, output *out, vox_status end) {
  float pcm[1024];
  size_t frames;
  vox_status status;
  int written;

  while (!stop) {
    status =
        vox_session_pull(session, pcm, sizeof(pcm) / sizeof(*pcm), &frames);
    if (stop || status == end)
      break;
    if (status < 0)
      return failed(vox_last_error());
    if (status != VOX_OK || !frames)
      return failed("Unexpected Kokoro stream status");
    written = out->wav ? ailo_tts_wav_write(out->wav, pcm, frames)
                       : ailo_audio_playback_write(out->playback, pcm, frames);
    if (written <= 0)
      return failed("Could not write synthesized audio");
  }
  return 0;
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
  vox_engine_opts config;
  vox_gen_params params;
  vox_engine *model = NULL;
  vox_voice *voice = NULL;
  vox_session *session = NULL;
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

  if (argc != 3 && argc != 4) {
    fprintf(stderr, "Usage: %s MODEL.tmod SPEAKER [OUT.wav]\n", argv[0]);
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
  vox_engine_opts_default(&config);
  config.device = "cpu";
  config.n_threads = 4;
  vox_gen_params_default(&params);
  params.language = "en";
  /* Kokoro needs a complete segment for prosody. Let Vox commit sentences
   * without a timer that could interrupt a pause mid-word. */
  params.extra_json =
      "{\"markup\":\"off\",\"stream\":{\"commit\":\"sentence\",\"idle_ms\":0}}";
  if (vox_engine_open(argv[1], &config, &model) != VOX_OK ||
      vox_voice_from_speaker(model, argv[2], NULL, &voice) != VOX_OK) {
    failed(vox_last_error());
    goto done;
  }
  if (vox_engine_sample_rate(model) != AILO_TTS_SAMPLE_RATE) {
    failed("Kokoro playback needs a 24 kHz model");
    goto done;
  }
  if ((argc == 4
           ? ailo_tts_wav_open(argv[3], &out.wav, &error)
           : ailo_audio_playback_open(&out.playback, &error)) != AILO_OK) {
    failed(error.message);
    goto done;
  }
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
    count = read(STDIN_FILENO, text, terminal ? 1 : sizeof(text) - 1);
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
      if (session) {
        if (vox_session_end_text(session) != VOX_OK) {
          failed(vox_last_error());
          goto done;
        }
        if (play_ready(session, &out, VOX_DONE))
          goto done;
        vox_session_free(session);
        session = NULL;
      }
      if (event == INPUT_END)
        break;
      continue;
    }
    /* Treat clipboard wraps as spaces so a sentence can span lines. */
    if (terminal && input.pasting && (text[0] == '\n' || text[0] == '\r'))
      text[0] = ' ';
    if (memchr(text, 0, (size_t)count)) {
      failed("Input must be UTF-8 text without NUL bytes");
      goto done;
    }
    text[count] = '\0';
    if ((!session &&
         vox_session_create(model, voice, &params, &session) != VOX_OK) ||
        vox_session_feed_text(session, text) != VOX_OK) {
      failed(vox_last_error());
      goto done;
    }
    if (play_ready(session, &out, VOX_AGAIN))
      goto done;
  }
  if (!stop && out.playback &&
      ailo_audio_playback_drain(out.playback, &error) != AILO_OK && !stop) {
    failed(error.message);
    goto done;
  }
  result = 0;

done:
  paste_mode(controls, 0);
  if (typing && tcsetattr(STDIN_FILENO, TCSANOW, &saved)) {
    perror("synthesize: restore terminal");
    result = 1;
  }
  vox_session_free(session);
  ailo_audio_playback_close(out.playback);
  if (out.wav && ailo_tts_wav_close(out.wav, &error) != AILO_OK)
    result = failed(error.message);
  vox_voice_free(voice);
  vox_engine_close(model);
  return result;
}
