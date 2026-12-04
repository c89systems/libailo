/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/transcription.h"
#include "ailo_error_internal.h"
#include <opus.h>

#include <array>
#include <atomic>
#include <memory>

namespace {
struct transcription_state {
  transcription_state(ailo_transcription_sink sink, void *user, bool diarize)
      : sink(sink), user(user), diarize(diarize) {}

  static int turn(void *, const ailo_speech_fragment *);

  std::unique_ptr<OpusDecoder, decltype(&opus_decoder_destroy)> decoder{
      nullptr, opus_decoder_destroy};
  std::unique_ptr<ailo_speech_receiver, decltype(&ailo_speech_receiver_destroy)>
      receiver{nullptr, ailo_speech_receiver_destroy};
  ailo_transcription_sink sink;
  void *user;
  const bool diarize;
  std::atomic<bool> busy{false};
  bool ended = false;
  bool turn_open = false;
  ailo_u64 turn_id{0, 1};
  unsigned last_speaker = 0;
  unsigned last_flags = 0;
};

int transcription_state::turn(void *opaque,
                              const ailo_speech_fragment *fragment) {
  auto &self = *static_cast<transcription_state *>(opaque);
  const auto [kind, speaker, flags, text, size, timestamp] = *fragment;
  if (!size && !self.turn_open)
    return 1;
  const auto attribution = flags & AILO_SPEECH_TURN_OVERLAP;
  if (self.diarize && (!self.turn_open || speaker != self.last_speaker ||
                       attribution != self.last_flags)) {
    const ailo_transcription_event event{AILO_TRANSCRIPTION_DIARIZATION,
                                         self.turn_id,
                                         nullptr,
                                         0,
                                         speaker,
                                         attribution,
                                         timestamp};
    const int accepted = self.sink(self.user, &event);
    if (accepted <= 0)
      return accepted;
    self.last_speaker = speaker;
    self.last_flags = attribution;
  }
  if (size) {
    const ailo_transcription_event event{AILO_TRANSCRIPTION_TEXT,
                                         self.turn_id,
                                         text,
                                         size,
                                         0,
                                         flags & AILO_SPEECH_TURN_CONTIGUOUS,
                                         timestamp};
    const int accepted = self.sink(self.user, &event);
    if (accepted <= 0)
      return accepted;
    self.turn_open = true;
  }
  if (kind == AILO_SPEECH_FINAL) {
    const ailo_transcription_event event{
        AILO_TRANSCRIPTION_TURN_END, self.turn_id, nullptr, 0, 0, 0, timestamp};
    self.turn_open = false;
    if (++self.turn_id.lo == 0)
      ++self.turn_id.hi;
    return self.sink(self.user, &event);
  }
  return 1;
}

template <class Work>
ailo_status run(ailo_transcription *session, ailo_error *error, Work work) {
  ailo_error_clear(error);
  if (!session || !session->state)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "A transcription session is required");
  auto &state = *static_cast<transcription_state *>(session->state);
  if (state.busy.exchange(true))
    return ailo_error_set(error, AILO_BUSY, "Transcription session is busy");
  struct release_busy {
    std::atomic<bool> &busy;
    ~release_busy() { busy.store(false); }
  } release{state.busy};
  if (state.ended)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Transcription session ended");
  return work(state);
}
} // namespace

ailo_status ailo_transcription_new(const ailo_speech_receiver_config *config,
                                   ailo_transcription_sink sink, void *user,
                                   ailo_transcription **out,
                                   ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!config || config->input != AILO_SPEECH_INPUT_PCM || !sink || !out)
    return ailo_error_set(
        error, AILO_INVALID_ARGUMENT,
        "Transcription requires a PCM receiver and event sink");
  try {
    auto state = std::make_unique<transcription_state>(
        sink, user, config->enable_diarization != 0);
    int result = OPUS_OK;
    state->decoder.reset(
        opus_decoder_create(AILO_SPEECH_SAMPLE_RATE, 1, &result));
    if (!state->decoder)
      return ailo_error_set(error,
                            result == OPUS_ALLOC_FAIL ? AILO_NO_MEMORY
                                                      : AILO_INTERNAL_ERROR,
                            opus_strerror(result));
    ailo_speech_receiver *receiver = nullptr;
    const auto status = ailo_speech_receiver_new_timed(
        config, transcription_state::turn, state.get(), &receiver, error);
    if (status != AILO_OK)
      return status;
    state->receiver.reset(receiver);
    *out = new ailo_transcription{state.get(), ailo_transcription_push,
                                  ailo_transcription_finish,
                                  ailo_transcription_destroy};
    state.release();
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Transcription session allocation failed");
  }
}

ailo_status ailo_transcription_push(ailo_transcription *session,
                                    const void *packet, size_t size,
                                    ailo_error *error) {
  return run(session, error, [&](transcription_state &state) {
    const auto *bytes = static_cast<const unsigned char *>(packet);
    if (!bytes || size == 0 || size > AILO_TRANSCRIPTION_MAX_PACKET_BYTES ||
        opus_packet_get_nb_channels(bytes) != 1 ||
        opus_packet_get_nb_samples(bytes, static_cast<opus_int32>(size),
                                   AILO_SPEECH_SAMPLE_RATE) !=
            static_cast<int>(AILO_TRANSCRIPTION_FRAME_SAMPLES))
      return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                            "Expected a 20 ms mono Opus packet");
    // The integer decoder saturates reconstructed peaks. The speech
    // receiver requires finite normalized PCM even for untrusted packets.
    std::array<opus_int16, AILO_TRANSCRIPTION_FRAME_SAMPLES> samples;
    const int frames =
        opus_decode(state.decoder.get(), bytes, static_cast<opus_int32>(size),
                    samples.data(), samples.size(), 0);
    if (frames != static_cast<int>(AILO_TRANSCRIPTION_FRAME_SAMPLES))
      return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                            "Invalid Opus packet framing");
    std::array<float, AILO_TRANSCRIPTION_FRAME_SAMPLES> pcm;
    for (size_t i = 0; i < pcm.size(); ++i)
      pcm[i] = samples[i] * (1.0f / 32768.0f);
    const auto status = ailo_speech_receiver_push(
        state.receiver.get(), pcm.data(), pcm.size(), error);
    state.ended = status != AILO_OK;
    return status;
  });
}

ailo_status ailo_transcription_finish(ailo_transcription *session,
                                      ailo_error *error) {
  return run(session, error, [&](transcription_state &state) {
    state.ended = true;
    return ailo_speech_receiver_finish(state.receiver.get(), error);
  });
}

void ailo_transcription_destroy(ailo_transcription *session) {
  if (session) {
    delete static_cast<transcription_state *>(session->state);
    delete session;
  }
}
