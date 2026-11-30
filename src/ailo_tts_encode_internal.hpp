/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#ifndef AILO_TTS_ENCODE_INTERNAL_HPP
#define AILO_TTS_ENCODE_INTERNAL_HPP
#include "ailo/tts.h"

#include <string_view>

namespace ailo::tts {
enum class audio_format { mp3, opus, aac, flac, wav, pcm };

struct audio_encoding {
  audio_format format;
  const char *name;
  const char *content_type;
};
const audio_encoding *find_encoding(std::string_view);

struct audio_encoder;
ailo_status encoder_open(audio_format, ailo_output_sink, void *,
                         audio_encoder **, ailo_error *);
int encoder_push(void *, const float *, size_t);
ailo_status encoder_finish(audio_encoder *, ailo_error *);
/* Check this to recover a codec error reported through the PCM sink. */
ailo_status encoder_error(const audio_encoder *, ailo_error *);
void encoder_close(audio_encoder *);
} // namespace ailo::tts
#endif
