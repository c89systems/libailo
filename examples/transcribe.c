/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#define _POSIX_C_SOURCE 200809L
#include "ailo/audio_capture.h"
#include "ailo/speech.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define PREVIEW_CONTEXT_BYTES 256U
#define PREVIEW_INTERVAL_FRAMES (AILO_SPEECH_SAMPLE_RATE / 4)

static volatile sig_atomic_t stopping;
static const char usage[] = "Usage: ailo_transcribe_example MODEL.gguf "
                            "[--punctuation MODEL.mnn VOCAB.gguf] "
                            "[--vad MODEL.gguf] [--diarization MODEL.gguf] "
                            "[--mix] [--vulkan]\n";

struct display {
  ailo_speech_punctuation *formatter;
  FILE *output;
  ailo_error error;
  size_t preview_frames;
  int terminal;
  int shared_terminal;
  int preview;
  int context_clipped;
  int committed;
  int speaker_labels;
  char label[40];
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
  return fputs(display->shared_terminal ? "\033[K" : "\r\033[K", stderr) >= 0 &&
         fflush(stderr) == 0;
}

static const char *text_tail(const char *text, size_t *count, size_t limit) {
  const char *end, *start, *space;
  if (*count <= limit)
    return text;
  end = text + *count;
  start = end - limit;
  if (start[-1] != ' ') {
    space = memchr(start, ' ', limit);
    if (space && space + 1 < end)
      start = space + 1;
  }
  while (start < end && ((unsigned char)*start & 0xc0U) == 0x80U)
    ++start;
  *count = (size_t)(end - start);
  return start;
}

static int print_preview(void *user, const void *bytes, size_t count) {
  struct display *display = user;
  struct winsize size;
  const char *text = bytes;
  size_t columns = 80;
  size_t label_size = strlen(display->label);
  int clipped, written;
  if (ioctl(STDERR_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col)
    columns = size.ws_col;
  if (label_size >= columns - 1)
    label_size = 0;
  columns -= label_size;
  /* A preview must fit on one row. The UTF-8 byte limit is conservative
   * for wide characters and leaves the terminal's last column unused. */
  clipped = display->context_clipped || count >= columns;
  if (clipped && columns > 5)
    columns -= 4;
  else
    clipped = 0;
  text = text_tail(text, &count, columns - 1);
  if (display->shared_terminal) {
    /* A space advances a pending wrap before the preview saves the cursor.
     * Confine the preview to this row so clearing it preserves the transcript.
     */
    if (!display->preview && display->committed && fputc(' ', stderr) == EOF)
      return -1;
    if (fputs("\0337\033[?7l\033[K", stderr) < 0)
      return -1;
  } else if (fputs("\r\033[K", stderr) < 0) {
    return -1;
  }
  written = fwrite(display->label, 1, label_size, stderr) == label_size &&
            (!clipped || fputs("... ", stderr) >= 0) &&
            fwrite(text, 1, count, stderr) == count;
  if (display->shared_terminal && fputs("\033[?7h\0338", stderr) < 0)
    return -1;
  display->preview = 1;
  return written && fflush(stderr) == 0 ? 1 : -1;
}

static int transcript_shares_terminal(void) {
  struct stat output, diagnostics;
  return isatty(STDOUT_FILENO) && fstat(STDOUT_FILENO, &output) == 0 &&
         fstat(STDERR_FILENO, &diagnostics) == 0 &&
         output.st_rdev == diagnostics.st_rdev;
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

static int print_utterance(void *user, const void *bytes, size_t count) {
  struct display *display = user;
  if ((display->committed && fputc(' ', display->output) == EOF) ||
      fputs(display->label, display->output) < 0 ||
      print_text(display->output, bytes, count) < 0)
    return -1;
  display->committed = 1;
  return 1;
}

static int print_event(void *user, ailo_speech_event event, unsigned speaker,
                       unsigned flags, const char *text, size_t count) {
  struct display *display = user;
  if (display->speaker_labels) {
    if (speaker)
      snprintf(display->label, sizeof(display->label), "[Person %u%s] ",
               speaker, flags & AILO_SPEECH_TURN_OVERLAP ? ", overlap" : "");
    else
      strcpy(display->label, flags & AILO_SPEECH_TURN_OVERLAP
                                 ? "[Overlap] "
                                 : "[Unknown speaker] ");
  }
  if (event == AILO_SPEECH_INTERIM) {
    const char *context;
    if (!display->terminal ||
        (display->preview && display->preview_frames < PREVIEW_INTERVAL_FRAMES))
      return 1;
    /* Bound the formatting work per update even during uninterrupted
     * speech. The final still uses the full utterance. */
    context = text_tail(text, &count, PREVIEW_CONTEXT_BYTES);
    display->context_clipped = context != text;
    display->preview_frames = 0;
    if (!display->formatter)
      return print_preview(display, context, count);
    return ailo_speech_punctuation_apply(display->formatter, context, count,
                                         print_preview, display,
                                         &display->error) == AILO_OK
               ? 1
               : -1;
  }
  if (!clear_preview(display))
    return -1;
  if (!display->formatter)
    return print_utterance(display, text, count);
  return ailo_speech_punctuation_apply(display->formatter, text, count,
                                       print_utterance, display,
                                       &display->error) == AILO_OK
             ? 1
             : -1;
}

int main(int argc, char **argv) {
  ailo_speech_model_config config = {0};
  ailo_speech_turn_config turns = {0};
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
  int i, playback = 0, use_events;
  if (argc == 2 && strcmp(argv[1], "--help") == 0) {
    fputs(usage, stdout);
    puts("Transcribe English from PipeWire. --mix listens to desktop playback. "
         "Ctrl+C stops.");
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
    } else if (strcmp(argv[i], "--vad") == 0 && !turns.vad_path &&
               argc - i > 1) {
      turns.vad_path = argv[++i];
    } else if (strcmp(argv[i], "--diarization") == 0 &&
               !turns.diarization_path && argc - i > 1) {
      turns.diarization_path = argv[++i];
    } else if (strcmp(argv[i], "--mix") == 0 && !playback) {
      playback = 1;
    } else {
      fputs(usage, stderr);
      return 2;
    }
  }
  turns.language = "en-US";
  use_events = punctuation || turns.vad_path || turns.diarization_path;
  display.speaker_labels = turns.diarization_path != NULL;
  memset(&action, 0, sizeof(action));
  action.sa_handler = stop;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGINT, &action, NULL) != 0) {
    perror("sigaction");
    return 1;
  }
  config.local_path = argv[1];
  display.terminal = isatty(STDERR_FILENO);
  display.shared_terminal = display.terminal && transcript_shares_terminal();
  display.output = use_events ? transcript_output() : stdout;
  if (!display.output) {
    perror("ailo_transcribe_example: transcript output");
    return 1;
  }
  status = ailo_speech_model_open(&config, &model, &error);
  if (status == AILO_OK && !stopping && punctuation)
    status = ailo_speech_punctuation_open(punctuation, vocab,
                                          &display.formatter, &error);
  if (use_events)
    fflush(stdout);
  if (status == AILO_OK && !stopping) {
    if (use_events)
      status = ailo_speech_stream_open_turns(model, &turns, print_event,
                                             &display, &stream, &error);
    else
      status = ailo_speech_stream_open(model, "en-US", print_text, stdout,
                                       &stream, &error);
  }
  if (status == AILO_OK && !stopping)
    status = playback ? ailo_audio_capture_open_playback(&capture, &error)
                      : ailo_audio_capture_open(&capture, &error);
  while (status == AILO_OK && !stopping) {
    status = ailo_audio_capture_read(capture, pcm, sizeof(pcm) / sizeof(pcm[0]),
                                     &frames, 50, &error);
    /* Flush audio already read if SIGINT arrived during the read. */
    if (status == AILO_OK && frames) {
      /* Rate-limit by audio time so catching up after a stall does not
       * spend every recognizer update on terminal formatting. */
      if (display.preview_frames < PREVIEW_INTERVAL_FRAMES)
        display.preview_frames += frames;
      status = ailo_speech_stream_push(stream, pcm, frames, &error);
    }
  }
  ailo_audio_capture_close(capture);
  if (stream && status == AILO_OK)
    status = ailo_speech_stream_finish(stream, &error);
  clear_preview(&display);
  ailo_speech_stream_close(stream);
  ailo_speech_punctuation_close(display.formatter);
  ailo_speech_model_close(model);
  if (use_events && fclose(display.output) != 0 && status == AILO_OK) {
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
