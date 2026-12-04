/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/audio_capture.h"
#include "ailo/model.h"
#include "ailo/speech_receiver.h"
#include "ailo_audio_capture_internal.h"
#include "ailo_error_internal.h"
#include "ailo_integer_bridge.hpp"
#include "ailo_model_defaults.hpp"
#include "ailo_speech_punctuation_internal.hpp"
#include "ailo_speech_text_internal.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace {
constexpr size_t chunk_frames = AILO_SPEECH_SAMPLE_RATE / 50;
constexpr size_t punctuation_lookahead_words = 3;
constexpr size_t punctuation_history_words = 8;
using path_ptr = std::unique_ptr<char, decltype(&ailo_string_free)>;

ailo_status acquire(const ailo_speech_receiver_config &config,
                    const ailo_artifact_source *source,
                    const ailo::model::model_pin *pin, bool gguf,
                    path_ptr &path, ailo_error *error) {
  ailo_artifact_source request{};
  if (source)
    request = *source;
  if (pin)
    request = ailo::model::with_default(request, *pin);
  request.offline = request.offline || config.offline;
  if (!request.cache_root || !*request.cache_root)
    request.cache_root = config.cache_root;
  if (!request.progress) {
    request.progress = config.progress;
    request.user_data = config.progress_user_data;
  }
  char *resolved = nullptr;
  const auto status = gguf ? ailo_model_acquire(&request, &resolved, error)
                           : ailo_artifact_acquire(&request, &resolved, error);
  path.reset(resolved);
  return status;
}

size_t previous_word_end(std::string_view text, size_t end) {
  if (!end)
    return 0;
  const auto last = text.find_last_not_of(' ', end - 1);
  if (last == std::string_view::npos)
    return 0;
  const auto space = text.rfind(' ', last);
  if (space == std::string_view::npos)
    return 0;
  const auto previous = text.find_last_not_of(' ', space);
  return previous == std::string_view::npos ? 0 : previous + 1;
}

size_t previous_text_boundary(std::string_view text, size_t end) {
  while (end && text[end - 1] == ' ')
    --end;
  for (size_t stop = end; stop;) {
    size_t start = stop - 1;
    while (start && (static_cast<unsigned char>(text[start]) & 0xc0) == 0x80)
      --start;
    const auto first = static_cast<unsigned char>(text[start]);
    if (first == ' ')
      break;
    if (ailo::speech::starts_unspaced(text.substr(start, stop - start)))
      return stop == end ? start : stop;
    stop = start;
  }
  return previous_word_end(text, end);
}

struct receiver_state {
  receiver_state(ailo_speech_turn_sink sink, ailo_speech_fragment_sink timed,
                 void *user)
      : sink(sink), timed(timed), user(user) {}
  static int turn(void *, ailo_speech_event, unsigned, unsigned, const char *,
                  size_t);
  ailo_status push(const float *, size_t, ailo_error *);
  ailo_status complete(ailo_status, ailo_error *);
  int emit(ailo_speech_event, unsigned, unsigned, const char *, size_t, size_t);

  std::unique_ptr<ailo_speech_stream, decltype(&ailo_speech_stream_close)>
      stream{nullptr, ailo_speech_stream_close};
  std::unique_ptr<ailo_speech_punctuation,
                  decltype(&ailo_speech_punctuation_close)>
      formatter{nullptr, ailo_speech_punctuation_close};
  std::unique_ptr<ailo_audio_capture, decltype(&ailo_audio_capture_close)>
      capture{nullptr, ailo_audio_capture_close};
  ailo_speech_turn_sink sink;
  ailo_speech_fragment_sink timed;
  void *user;
  uint64_t epoch = 0;
  std::atomic<bool> busy{false};
  bool ended = false;
  size_t committed_bytes = 0;
  unsigned last_speaker = 0, last_flags = 0;
  ailo_error callback_error{};
};

int receiver_state::emit(ailo_speech_event event, unsigned speaker,
                         unsigned flags, const char *text, size_t size,
                         size_t offset) {
  if (!timed)
    return sink(user, event, speaker, flags, text, size);
  const auto ms = ailo_speech_stream_sample_at(stream.get(), offset) /
                  (AILO_SPEECH_SAMPLE_RATE / 1000);
  const ailo_speech_fragment fragment{
      event,
      speaker,
      flags,
      text,
      size,
      {ailo::detail::from_unsigned(epoch + ms),
       epoch ? AILO_SPEECH_CLOCK_UNIX : AILO_SPEECH_CLOCK_AUDIO}};
  return timed(user, &fragment);
}

struct formatted_turn {
  receiver_state &receiver;
  ailo_speech_event event;
  unsigned speaker, flags;
  size_t offset;
  static int render(void *opaque, const void *text, size_t size) {
    auto &self = *static_cast<formatted_turn *>(opaque);
    return self.receiver.emit(self.event, self.speaker, self.flags,
                              static_cast<const char *>(text), size,
                              self.offset);
  }
};

int receiver_state::turn(void *opaque, ailo_speech_event event,
                         unsigned speaker, unsigned flags, const char *text,
                         size_t size) {
  auto &self = *static_cast<receiver_state *>(opaque);
  const std::string_view input{text, size};
  // The formatter needs space-aligned words. Preserve live recognizer
  // output when a turn contains a script it cannot segment.
  const bool format = self.formatter && !ailo::speech::has_unspaced(input);
  size_t end = size;
  const auto pending_metadata = [&] {
    if (!self.committed_bytes ||
        (speaker == self.last_speaker && flags == self.last_flags))
      return 1;
    self.last_speaker = speaker;
    self.last_flags = flags;
    return self.emit(AILO_SPEECH_DELTA, speaker, flags, "", 0,
                     self.committed_bytes);
  };
  if (event == AILO_SPEECH_INTERIM) {
    // Raw ASR snapshots extend within each turn, but the last word can
    // still gain subword tokens. Hold extra words for punctuation context.
    const size_t hold = format ? punctuation_lookahead_words : 1;
    for (size_t word = 0; word < hold; ++word)
      end = format ? previous_word_end(input, end)
                   : previous_text_boundary(input, end);
    if (end <= self.committed_bytes)
      return pending_metadata();
    // Batch subsequent punctuation calls when only one more word is ready.
    if (format && self.committed_bytes &&
        previous_word_end(input, end) <= self.committed_bytes)
      return pending_metadata();
    event = AILO_SPEECH_DELTA;
  }
  if (end < self.committed_bytes) {
    ailo_error_set(&self.callback_error, AILO_MODEL_FAILED,
                   "Speech turn ended before its committed text");
    return -1;
  }

  const auto previous = self.committed_bytes;
  const auto begin = input.find_first_not_of(' ', previous);
  const bool emitted = begin < end;
  if (emitted)
    end = input.find_last_not_of(' ', end - 1) + 1;
  // Keep the offset at the last emitted byte. A space before a held
  // ideograph still separates the next fragment from this one.
  self.committed_bytes = event == AILO_SPEECH_FINAL ? 0
                         : emitted                  ? end
                                                    : previous;
  self.last_speaker = speaker;
  self.last_flags = flags;
  if (!emitted)
    return self.emit(event, speaker, flags, "", 0, previous);
  if (!format) {
    if (previous && begin == previous)
      flags |= AILO_SPEECH_TURN_CONTIGUOUS;
    return self.emit(event, speaker, flags, text + begin, end - begin, begin);
  }

  // Reuse nearby committed words for classification without rendering them.
  size_t context = begin;
  for (size_t word = 0; word < punctuation_history_words; ++word)
    context = previous_word_end(input, context);
  formatted_turn delivery{self, event, speaker, flags, begin};
  const auto status = ailo::speech::punctuate(
      self.formatter.get(), input.substr(context), begin - context,
      end - context, formatted_turn::render, &delivery, &self.callback_error);
  return status == AILO_OK ? 1 : status == AILO_CANCELLED ? 0 : -1;
}

ailo_status receiver_state::complete(ailo_status status, ailo_error *error) {
  if (status == AILO_OK)
    return status;
  ended = true;
  capture.reset();
  if (callback_error.status != AILO_OK)
    return ailo_error_set(error, callback_error.status, callback_error.message);
  return status;
}

ailo_status receiver_state::push(const float *pcm, size_t frames,
                                 ailo_error *error) {
  ailo_error_clear(&callback_error);
  if (timed && capture && !epoch && frames) {
    epoch = ailo_audio_capture_epoch_ms(capture.get());
    if (!epoch)
      return complete(
          ailo_error_set(error, AILO_IO_FAILED,
                         "Could not correlate the PipeWire and wall clocks"),
          error);
  }
  return complete(ailo_speech_stream_push(stream.get(), pcm, frames, error),
                  error);
}

template <class Work>
ailo_status run(ailo_speech_receiver *receiver, ailo_error *error, Work work) {
  ailo_error_clear(error);
  if (!receiver || !receiver->state)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "A speech receiver is required");
  auto &state = *static_cast<receiver_state *>(receiver->state);
  if (state.busy.exchange(true))
    return ailo_error_set(error, AILO_BUSY, "Speech receiver is busy");
  struct release_busy {
    std::atomic<bool> &busy;
    ~release_busy() { busy.store(false); }
  } release{state.busy};
  if (state.ended)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech receiver ended");
  return work(state);
}
} // namespace

ailo_speech_receiver_config ailo_speech_receiver_default_config(void) {
  ailo_speech_receiver_config config{};
  config.enable_vad = 1;
  return config;
}

static ailo_status receiver_new(const ailo_speech_receiver_config *config,
                                ailo_speech_turn_sink sink,
                                ailo_speech_fragment_sink timed, void *user,
                                ailo_speech_receiver **out, ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!config || !out || (!sink && !timed) ||
      config->input < AILO_SPEECH_INPUT_PCM ||
      config->input > AILO_SPEECH_INPUT_PLAYBACK ||
      config->backend < AILO_BACKEND_AUTO ||
      config->backend > AILO_BACKEND_VULKAN || config->threads < 0 ||
      config->threads > 256 || config->diarization_threads < 0 ||
      config->diarization_threads > 256)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Invalid speech receiver options");
  if (config->enable_punctuation &&
      (!config->punctuation_model || !config->punctuation_vocabulary))
    return ailo_error_set(
        error, AILO_INVALID_ARGUMENT,
        "Punctuation requires MNN model and GGUF vocabulary sources");
  try {
    path_ptr asr(nullptr, ailo_string_free), vad(nullptr, ailo_string_free),
        diarization(nullptr, ailo_string_free),
        punctuation(nullptr, ailo_string_free),
        vocab(nullptr, ailo_string_free);
    auto status = acquire(*config, config->recognizer,
                          &ailo::model::recognizer_default, true, asr, error);
    if (status == AILO_OK && config->enable_vad)
      status = acquire(*config, config->vad, &ailo::model::vad_default, true,
                       vad, error);
    if (status == AILO_OK && config->enable_diarization)
      status =
          acquire(*config, config->diarization,
                  &ailo::model::diarization_default, true, diarization, error);
    if (status == AILO_OK && config->enable_punctuation) {
      status = acquire(*config, config->punctuation_model, nullptr, false,
                       punctuation, error);
      if (status == AILO_OK)
        status = acquire(*config, config->punctuation_vocabulary, nullptr, true,
                         vocab, error);
    }
    if (status != AILO_OK)
      return status;

    ailo_speech_model_config model_config{};
    model_config.source.local_path = asr.get();
    model_config.backend = config->backend;
    model_config.threads = config->threads;
    ailo_speech_model *model = nullptr;
    status = ailo_speech_model_open(&model_config, &model, error);
    if (status != AILO_OK)
      return status;
    const std::unique_ptr<ailo_speech_model, decltype(&ailo_speech_model_close)>
        owner(model, ailo_speech_model_close);
    auto state = std::make_unique<receiver_state>(sink, timed, user);
    if (punctuation) {
      ailo_speech_punctuation *formatter = nullptr;
      status = ailo_speech_punctuation_open(punctuation.get(), vocab.get(),
                                            &formatter, error);
      if (status != AILO_OK)
        return status;
      state->formatter.reset(formatter);
    }
    ailo_speech_stream *stream = nullptr;
    const ailo_speech_turn_config turns{config->language, vad.get(),
                                        diarization.get(),
                                        config->diarization_threads};
    status = ailo_speech_stream_open_turns(model, &turns, receiver_state::turn,
                                           state.get(), &stream, error);
    if (status != AILO_OK)
      return status;
    state->stream.reset(stream);
    if (timed)
      ailo_speech_stream_enable_timing(stream);
    if (config->input != AILO_SPEECH_INPUT_PCM) {
      ailo_audio_capture *capture = nullptr;
      status = config->input == AILO_SPEECH_INPUT_PLAYBACK
                   ? ailo_audio_capture_open_playback(&capture, error)
                   : ailo_audio_capture_open(&capture, error);
      if (status != AILO_OK)
        return status;
      state->capture.reset(capture);
    }
    *out = new ailo_speech_receiver{
        state.get(), ailo_speech_receiver_push, ailo_speech_receiver_poll,
        ailo_speech_receiver_finish, ailo_speech_receiver_destroy};
    state.release();
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech receiver allocation failed");
  } catch (...) {
    return ailo_error_set(error, AILO_INTERNAL_ERROR,
                          "Speech receiver setup failed");
  }
}

ailo_status ailo_speech_receiver_new(const ailo_speech_receiver_config *config,
                                     ailo_speech_turn_sink sink, void *user,
                                     ailo_speech_receiver **out,
                                     ailo_error *error) {
  return receiver_new(config, sink, nullptr, user, out, error);
}

ailo_status
ailo_speech_receiver_new_timed(const ailo_speech_receiver_config *config,
                               ailo_speech_fragment_sink sink, void *user,
                               ailo_speech_receiver **out, ailo_error *error) {
  return receiver_new(config, nullptr, sink, user, out, error);
}

ailo_status ailo_speech_receiver_push(ailo_speech_receiver *receiver,
                                      const float *pcm, size_t frames,
                                      ailo_error *error) {
  return run(receiver, error, [&](receiver_state &state) {
    if (state.capture || (!pcm && frames))
      return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                            "Push requires a PCM receiver and valid samples");
    return state.push(pcm, frames, error);
  });
}

ailo_status ailo_speech_receiver_poll(ailo_speech_receiver *receiver,
                                      unsigned timeout_ms, ailo_error *error) {
  return run(receiver, error, [&](receiver_state &state) {
    if (!state.capture)
      return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                            "Poll requires a PipeWire receiver");
    std::array<float, chunk_frames> pcm;
    size_t frames = 0;
    ailo_error_clear(&state.callback_error);
    const auto status =
        state.capture->read(state.capture.get(), pcm.data(), pcm.size(),
                            &frames, timeout_ms, error);
    if (status != AILO_OK)
      return state.complete(status, error);
    return frames ? state.push(pcm.data(), frames, error) : AILO_OK;
  });
}

ailo_status ailo_speech_receiver_finish(ailo_speech_receiver *receiver,
                                        ailo_error *error) {
  return run(receiver, error, [&](receiver_state &state) {
    if (state.capture) {
      ailo_audio_capture_stop(state.capture.get());
      std::array<float, chunk_frames> pcm;
      size_t frames = 0;
      for (;;) {
        const auto read = state.capture->read(state.capture.get(), pcm.data(),
                                              pcm.size(), &frames, 0, error);
        if (read != AILO_OK)
          return state.complete(read, error);
        if (!frames)
          break;
        const auto pushed = state.push(pcm.data(), frames, error);
        if (pushed != AILO_OK)
          return pushed;
      }
      state.capture.reset();
    }
    state.ended = true;
    ailo_error_clear(&state.callback_error);
    return state.complete(ailo_speech_stream_finish(state.stream.get(), error),
                          error);
  });
}

void ailo_speech_receiver_destroy(ailo_speech_receiver *receiver) {
  if (receiver) {
    delete static_cast<receiver_state *>(receiver->state);
    delete receiver;
  }
}

ailo_status
ailo_speech_transcribe_file(const ailo_speech_receiver_config *config,
                            const char *path, ailo_speech_fragment_sink sink,
                            void *user, ailo_error *error) {
  if (!config || config->input != AILO_SPEECH_INPUT_PCM || !path || !*path)
    return ailo_error_set(
        error, AILO_INVALID_ARGUMENT,
        "File transcription requires a path and PCM configuration");
  ailo_speech_receiver *raw = nullptr;
  auto status = ailo_speech_receiver_new_timed(config, sink, user, &raw, error);
  if (status != AILO_OK)
    return status;
  const std::unique_ptr<ailo_speech_receiver,
                        decltype(&ailo_speech_receiver_destroy)>
      receiver(raw, ailo_speech_receiver_destroy);
  status = ailo::client::decode_audio_file(
      path,
      [&](const float *pcm, size_t frames) {
        return receiver->push(receiver.get(), pcm, frames, error);
      },
      error);
  return status == AILO_OK ? receiver->finish(receiver.get(), error) : status;
}
