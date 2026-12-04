/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_TRANSCRIPTION_H
#define AILO_TRANSCRIPTION_H
#include "ailo/speech_receiver.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AILO_TRANSCRIPTION_FRAME_SAMPLES 320U
#define AILO_TRANSCRIPTION_MAX_PACKET_BYTES 1275U

typedef enum ailo_transcription_event_kind {
  AILO_TRANSCRIPTION_TEXT,
  AILO_TRANSCRIPTION_DIARIZATION,
  AILO_TRANSCRIPTION_TURN_END
} ailo_transcription_event_kind;

typedef struct ailo_transcription_event {
  ailo_transcription_event_kind kind;
  ailo_u64 turn_id;
  const char *text;
  size_t text_size;
  unsigned speaker;
  unsigned flags;
  ailo_speech_timestamp timestamp;
} ailo_transcription_event;

/* Events and UTF-8 bytes are borrowed during the call. Append TEXT with a
 * space between fragments unless AILO_SPEECH_TURN_CONTIGUOUS is set.
 * DIARIZATION, when enabled, describes the
 * current turn and uses the speaker and overlap fields from speech.h.
 * TURN_END closes the current turn. Turn IDs start at 1 per session.
 * Return positive to accept, zero to cancel, or negative on failure. */
typedef int (*ailo_transcription_sink)(void *,
                                       const ailo_transcription_event *);

typedef struct ailo_transcription ailo_transcription;
/* One live Opus stream. Operations run on the caller's thread and may
 * invoke the sink before returning. Overlapping calls return AILO_BUSY.
 * Join calls before destroy. Treat the owned shell as read-only. */
struct ailo_transcription {
  void *state;
  ailo_status (*push)(ailo_transcription *, const void *, size_t, ailo_error *);
  ailo_status (*finish)(ailo_transcription *, ailo_error *);
  void (*destroy)(ailo_transcription *);
};

/* Open a recognizer using the speech receiver's cache and configuration.
 * Use AILO_SPEECH_INPUT_PCM. Config and sources are borrowed during new,
 * and the sink and its user state remain valid until destroy. */
ailo_status ailo_transcription_new(const ailo_speech_receiver_config *,
                                   ailo_transcription_sink, void *,
                                   ailo_transcription **, ailo_error *);
/* Submit one complete raw mono Opus packet carrying 20 ms of audio.
 * A malformed packet is rejected without ending the stream. A recognizer
 * error or sink rejection ends the session. */
ailo_status ailo_transcription_push(ailo_transcription *, const void *, size_t,
                                    ailo_error *);
/* Flush pending text and end the session. Destroy alone discards it. */
ailo_status ailo_transcription_finish(ailo_transcription *, ailo_error *);
void ailo_transcription_destroy(ailo_transcription *);

#ifdef __cplusplus
}
#endif
#endif
