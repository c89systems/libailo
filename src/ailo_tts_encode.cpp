/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo_error_internal.h"
#include "ailo_tts_encode_internal.hpp"
#include "ailo_tts_pcm_internal.h"

#include <FLAC/stream_encoder.h>
#include <glint/glint.h>
#include <opusenc.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>

namespace ailo::tts {
namespace {
constexpr audio_encoding encodings[] = {
    {audio_format::mp3, "mp3", "audio/mpeg"},
    {audio_format::opus, "opus", "audio/ogg"},
    {audio_format::aac, "aac", "audio/aac"},
    {audio_format::flac, "flac", "audio/flac"},
    {audio_format::wav, "wav", "audio/wav"},
    {audio_format::pcm, "pcm", "audio/pcm"},
};
constexpr size_t chunk_frames = 512;
constexpr size_t max_codec_frame = 1024;
constexpr int voice_kbps = 64;

struct encoder_problem {
  ailo_status status = AILO_OK;
  const char *message = nullptr;
};
} // namespace

struct audio_encoder {
  audio_encoder(audio_format format, ailo_output_sink sink, void *user)
      : format(format), sink(sink), user(user) {}

  bool set_up();
  bool start();
  bool write(const void *, size_t);
  bool push(const float *, size_t);
  bool glint_frame();
  bool glint_output(const unsigned char *, int);
  bool finish();
  bool fail(ailo_status status, const char *message) {
    if (failure.status == AILO_OK)
      failure = {status, message};
    return false;
  }

  static FLAC__StreamEncoderWriteStatus write_flac(const FLAC__StreamEncoder *,
                                                   const FLAC__byte[], size_t,
                                                   unsigned, unsigned, void *);
  static int write_opus(void *, const unsigned char *, opus_int32);
  static int close_opus(void *) { return 0; }

  audio_format format;
  ailo_output_sink sink;
  void *user;
  encoder_problem failure;
  bool started = false;
  bool ended = false;
  size_t pending_frames = 0;
  size_t codec_frame = 0;
  std::unique_ptr<glint_context, decltype(&glint_destroy)> mp3{nullptr,
                                                               glint_destroy};
  std::unique_ptr<glint_aac_context, decltype(&glint_aac_destroy)> aac{
      nullptr, glint_aac_destroy};
  std::unique_ptr<FLAC__StreamEncoder, decltype(&FLAC__stream_encoder_delete)>
      flac{nullptr, FLAC__stream_encoder_delete};
  std::unique_ptr<OggOpusEnc, decltype(&ope_encoder_destroy)> opus{
      nullptr, ope_encoder_destroy};
  std::array<ailo_i16, max_codec_frame> pending;
};

const audio_encoding *find_encoding(std::string_view name) {
  for (const auto &encoding : encodings)
    if (name == encoding.name)
      return &encoding;
  return nullptr;
}

bool audio_encoder::set_up() {
  switch (format) {
  case audio_format::mp3: {
    glint_config config{};
    config.sample_rate = AILO_TTS_SAMPLE_RATE;
    config.num_channels = 1;
    config.mode = GLINT_MONO;
    config.bitrate = voice_kbps;
    config.quality = GLINT_QUALITY_NORMAL;
    mp3.reset(glint_create(&config));
    if (mp3)
      codec_frame = glint_samples_per_frame(mp3.get());
    break;
  }
  case audio_format::aac: {
    glint_aac_config config{};
    config.sample_rate = AILO_TTS_SAMPLE_RATE;
    config.num_channels = 1;
    config.bitrate = voice_kbps;
    config.quality = GLINT_QUALITY_NORMAL;
    aac.reset(glint_aac_create(&config));
    if (aac)
      codec_frame = glint_aac_samples_per_frame(aac.get());
    break;
  }
  case audio_format::flac:
    flac.reset(FLAC__stream_encoder_new());
    if (!flac)
      return fail(AILO_NO_MEMORY, "FLAC encoder allocation failed");
    if (!FLAC__stream_encoder_set_channels(flac.get(), 1) ||
        !FLAC__stream_encoder_set_bits_per_sample(flac.get(), 16) ||
        !FLAC__stream_encoder_set_sample_rate(flac.get(),
                                              AILO_TTS_SAMPLE_RATE) ||
        !FLAC__stream_encoder_set_compression_level(flac.get(), 3) ||
        !FLAC__stream_encoder_set_blocksize(flac.get(), 1024))
      return fail(AILO_INTERNAL_ERROR, "FLAC encoder configuration failed");
    return true;
  case audio_format::opus: {
    static const OpusEncCallbacks callbacks{write_opus, close_opus};
    static std::atomic<unsigned> next_serial{1};
    const std::unique_ptr<OggOpusComments, decltype(&ope_comments_destroy)>
        comments(ope_comments_create(), ope_comments_destroy);
    if (!comments)
      return fail(AILO_NO_MEMORY, "Opus comment allocation failed");
    int result = OPE_OK;
    opus.reset(ope_encoder_create_callbacks(
        &callbacks, this, comments.get(), AILO_TTS_SAMPLE_RATE, 1, 0, &result));
    if (!opus)
      return fail(result == OPE_ALLOC_FAIL ? AILO_NO_MEMORY
                                           : AILO_INTERNAL_ERROR,
                  ope_strerror(result));
    // Both delays use 48 kHz samples. Cap the Ogg muxing delay at 20 ms.
    // Set the serial explicitly so libopusenc never uses the process' rand().
    const auto serial = static_cast<int>(
        next_serial.fetch_add(1, std::memory_order_relaxed) & INT_MAX);
    if ((result = ope_encoder_ctl(opus.get(), OPE_SET_SERIALNO(serial))) ||
        (result = ope_encoder_ctl(opus.get(), OPE_SET_DECISION_DELAY(0))) ||
        (result = ope_encoder_ctl(opus.get(), OPE_SET_MUXING_DELAY(960))) ||
        (result = ope_encoder_ctl(opus.get(), OPE_SET_COMMENT_PADDING(0))) ||
        (result = ope_encoder_ctl(opus.get(), OPUS_SET_BITRATE(32000))))
      return fail(AILO_INTERNAL_ERROR, ope_strerror(result));
    return true;
  }
  case audio_format::wav:
  case audio_format::pcm:
    return true;
  }
  if (codec_frame == 0 || codec_frame > pending.size())
    return fail(AILO_INTERNAL_ERROR, "Audio frame encoder setup failed");
  return true;
}

bool audio_encoder::write(const void *data, size_t size) {
  if (failure.status != AILO_OK)
    return false;
  if (!size)
    return true;
  const int accepted = sink(user, data, size);
  if (accepted > 0)
    return true;
  return accepted == 0 ? fail(AILO_CANCELLED, "Audio output cancelled")
                       : fail(AILO_SINK_FAILED, "Audio output sink failed");
}

FLAC__StreamEncoderWriteStatus
audio_encoder::write_flac(const FLAC__StreamEncoder *, const FLAC__byte data[],
                          size_t size, unsigned, unsigned, void *user) {
  return static_cast<audio_encoder *>(user)->write(data, size)
             ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK
             : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
}

int audio_encoder::write_opus(void *user, const unsigned char *data,
                              opus_int32 size) {
  return static_cast<audio_encoder *>(user)->write(data, size) ? 0 : 1;
}

bool audio_encoder::start() {
  if (started)
    return true;
  started = true;
  if (format == audio_format::wav) {
    // RIFF sizes are unknown on a nonseekable stream. The file sink
    // backfills exact sizes when the application gives it a seekable file.
    unsigned char header[AILO_TTS_WAV_HEADER_BYTES];
    ailo_tts_wav_header(header, UINT_MAX);
    return write(header, sizeof(header));
  }
  if (flac && FLAC__stream_encoder_init_stream(flac.get(), write_flac, nullptr,
                                               nullptr, nullptr, this) !=
                  FLAC__STREAM_ENCODER_INIT_STATUS_OK)
    return fail(AILO_INTERNAL_ERROR, "Could not start FLAC output");
  return true;
}

bool audio_encoder::glint_output(const unsigned char *data, int size) {
  if (size < 0 || (!data && size))
    return fail(AILO_INTERNAL_ERROR, "Audio frame encoding failed");
  return write(data, static_cast<size_t>(size));
}

bool audio_encoder::glint_frame() {
  const ailo_i16 *channels[] = {pending.data()};
  int size = 0;
  const auto *data = mp3 ? glint_encode(mp3.get(), channels, &size)
                         : glint_aac_encode(aac.get(), channels, &size);
  pending_frames = 0;
  return glint_output(data, size);
}

bool audio_encoder::push(const float *pcm, size_t frames) {
  if (!frames)
    return true;
  if (!start())
    return false;
  while (frames) {
    size_t count = std::min(frames, chunk_frames);
    switch (format) {
    case audio_format::mp3:
    case audio_format::aac:
      count = std::min(frames, codec_frame - pending_frames);
      std::transform(pcm, pcm + count, pending.data() + pending_frames,
                     ailo_tts_pcm16);
      pending_frames += count;
      if (pending_frames == codec_frame && !glint_frame())
        return false;
      break;
    case audio_format::flac: {
      std::array<FLAC__int32, chunk_frames> samples;
      std::transform(pcm, pcm + count, samples.data(), ailo_tts_pcm16);
      if (!FLAC__stream_encoder_process_interleaved(flac.get(), samples.data(),
                                                    count))
        return fail(AILO_INTERNAL_ERROR, "FLAC audio encoding failed");
      break;
    }
    case audio_format::opus: {
      std::transform(pcm, pcm + count, pending.data(), ailo_tts_pcm16);
      const auto result = ope_encoder_write(opus.get(), pending.data(), count);
      if (result != OPE_OK)
        return fail(AILO_INTERNAL_ERROR, ope_strerror(result));
      break;
    }
    case audio_format::wav:
    case audio_format::pcm: {
      std::array<unsigned char, 2 * chunk_frames> bytes;
      for (size_t i = 0; i < count; ++i)
        ailo_tts_pcm16_store(bytes.data() + 2 * i, ailo_tts_pcm16(pcm[i]));
      if (!write(bytes.data(), 2 * count))
        return false;
      break;
    }
    }
    pcm += count;
    frames -= count;
  }
  return true;
}

bool audio_encoder::finish() {
  if (!start())
    return false;
  if (mp3 || aac) {
    if (pending_frames) {
      std::fill(pending.data() + pending_frames, pending.data() + codec_frame,
                0);
      if (!glint_frame())
        return false;
    }
    int size = 0;
    const auto *data =
        mp3 ? glint_flush(mp3.get(), &size) : glint_aac_flush(aac.get(), &size);
    return glint_output(data, size);
  }
  if (flac && !FLAC__stream_encoder_finish(flac.get()))
    return fail(AILO_INTERNAL_ERROR, "Could not finish FLAC output");
  if (opus) {
    const int result = ope_encoder_drain(opus.get());
    if (result != OPE_OK)
      return fail(AILO_INTERNAL_ERROR, ope_strerror(result));
  }
  return true;
}

ailo_status encoder_open(audio_format format, ailo_output_sink sink, void *user,
                         audio_encoder **out, ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!sink || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Missing audio sink");
  try {
    auto encoder = std::make_unique<audio_encoder>(format, sink, user);
    if (!encoder->set_up())
      return encoder_error(encoder.get(), error);
    *out = encoder.release();
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Audio encoder allocation failed");
  }
}

int encoder_push(void *opaque, const float *pcm, size_t frames) {
  auto &encoder = *static_cast<audio_encoder *>(opaque);
  if (encoder.ended || encoder.failure.status != AILO_OK)
    return -1;
  if (!pcm && frames)
    encoder.fail(AILO_INVALID_ARGUMENT, "Missing audio samples");
  else {
    try {
      if (encoder.push(pcm, frames))
        return 1;
    } catch (const std::bad_alloc &) {
      encoder.fail(AILO_NO_MEMORY, "Audio encoder allocation failed");
    }
  }
  return encoder.failure.status == AILO_CANCELLED ? 0 : -1;
}

ailo_status encoder_finish(audio_encoder *encoder, ailo_error *error) {
  if (encoder->ended)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Audio encoder ended");
  encoder->ended = true;
  if (encoder->failure.status == AILO_OK) {
    try {
      encoder->finish();
    } catch (const std::bad_alloc &) {
      encoder->fail(AILO_NO_MEMORY, "Audio encoder allocation failed");
    }
  }
  return encoder_error(encoder, error);
}

ailo_status encoder_error(const audio_encoder *encoder, ailo_error *error) {
  if (encoder->failure.status != AILO_OK)
    return ailo_error_set(error, encoder->failure.status,
                          encoder->failure.message);
  ailo_error_clear(error);
  return AILO_OK;
}

void encoder_close(audio_encoder *encoder) { delete encoder; }
} // namespace ailo::tts
