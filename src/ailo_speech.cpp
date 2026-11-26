/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
 * Encoder window scheduling derived from parakeet.cpp v0.6.1
 * (Copyright (c) 2026 the parakeet.cpp authors, MIT). */
#include "ailo/speech.h"
#include "ailo_error_internal.h"
#include "ailo_gpu_internal.hpp"
#include "backend.hpp"
#include "ggml_graph.hpp"
#include "mel.hpp"
#include "model_loader.hpp"
#include "streaming.hpp"
#include "tokenizer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct Model {
  Model(int threads, ggml_backend_dev_t device) : backend(threads, device) {}

  std::mutex compute;
  pk::Backend backend;
  // Its device buffers must be released before the backend.
  pk::ModelLoader loader;
};

bool has_chunk_schedule(const pk::ParakeetConfig &config) {
  const auto &stream = config.streaming;
  return stream.present && stream.chunk_size.size() == 2 &&
         stream.shift_size == stream.chunk_size &&
         stream.pre_encode_cache_size.size() == 2 && stream.chunk_size[0] > 0 &&
         stream.chunk_size[0] <= 4096 && stream.chunk_size[1] > 0 &&
         stream.chunk_size[1] <= 4096 && stream.pre_encode_cache_size[0] == 0 &&
         stream.pre_encode_cache_size[1] >= 0 &&
         stream.pre_encode_cache_size[1] <= 4096;
}
} // namespace

struct ailo_speech_model {
  std::shared_ptr<Model> model;
  ailo_backend_policy placement;
};

struct ailo_speech_stream {
  ailo_speech_stream(std::shared_ptr<Model> source, const char *language,
                     ailo_output_sink output, void *user)
      : model(std::move(source)),
        recognizer(model->loader, language ? language : "", false),
        frontend(model->loader), sink(output), sink_user(user),
        channels(frontend.n_mels()) {}

  void append(const std::vector<float> &frames, int columns);
  ailo_status decode(bool finishing, ailo_error *);
  ailo_status process(const float *, size_t, bool finishing, ailo_error *);

  std::shared_ptr<Model> model;
  pk::StreamingSession recognizer;
  pk::StreamingMel frontend;
  ailo_output_sink sink;
  void *sink_user;
  const int channels;
  // Feature-major window. Only the overlap and pending encoder chunk survive
  // an operation. Neither the utterance nor its transcript is accumulated.
  std::vector<float> mel;
  int width = 0;
  int overlap = 0;
  bool first_chunk = true;
  bool first_text = true;
  bool ended = false;
};

void ailo_speech_stream::append(const std::vector<float> &frames, int columns) {
  if (columns == 0)
    return;
  std::vector<float> next(static_cast<size_t>(channels) * (width + columns));
  for (int channel = 0; channel < channels; ++channel) {
    const size_t old_row = static_cast<size_t>(channel) * width;
    const size_t new_row = static_cast<size_t>(channel) * (width + columns);
    std::copy_n(mel.begin() + old_row, width, next.begin() + new_row);
    std::copy_n(frames.begin() + static_cast<size_t>(channel) * columns,
                columns, next.begin() + new_row + width);
  }
  mel.swap(next);
  width += columns;
}

ailo_status ailo_speech_stream::decode(bool finishing, ailo_error *error) {
  const auto &pieces = model->loader.config().tokenizer_pieces;
  while (width > overlap) {
    const int chunk =
        first_chunk ? recognizer.chunk_size_first() : recognizer.chunk_size();
    const int pending = width - overlap;
    // A chunk at the current audio boundary may be the final one. Wait for
    // one further mel frame so finish can keep its encoder tail exactly once.
    if (!finishing && pending <= chunk)
      break;
    const int used = overlap + std::min(pending, chunk);
    std::vector<float> window(static_cast<size_t>(channels) * used);
    for (int channel = 0; channel < channels; ++channel)
      std::copy_n(mel.begin() + static_cast<size_t>(channel) * width, used,
                  window.begin() + static_cast<size_t>(channel) * used);

    std::vector<int32_t> ids;
    {
      std::lock_guard<std::mutex> lock(model->compute);
      const pk::BackendScope route(model->backend);
      ids = recognizer.feed_mel_chunk(window, used, finishing && used == width);
    }

    overlap = std::min(used, recognizer.pre_encode_cache_size());
    const int removed = used - overlap;
    const int remaining = width - removed;
    for (int channel = 0; channel < channels; ++channel)
      std::memmove(mel.data() + static_cast<size_t>(channel) * remaining,
                   mel.data() + static_cast<size_t>(channel) * width + removed,
                   sizeof(float) * remaining);
    mel.resize(static_cast<size_t>(remaining) * channels);
    width = remaining;
    first_chunk = false;

    const auto text = pk::detokenize(
        pieces, pk::strip_special_tokens(pieces, ids), first_text);
    if (!text.empty()) {
      first_text = false;
      const int taken = sink(sink_user, text.data(), text.size());
      if (taken == 0)
        return ailo_error_set(error, AILO_CANCELLED, "Speech sink cancelled");
      if (taken < 0)
        return ailo_error_set(error, AILO_SINK_FAILED, "Speech sink failed");
    }
  }
  return AILO_OK;
}

ailo_status ailo_speech_stream::process(const float *pcm, size_t frames,
                                        bool finishing, ailo_error *error) {
  if (ended)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT, "Speech stream ended");
  try {
    while (frames > 0) {
      // Limit frontend scratch independently of the caller's push size.
      const auto count = std::min<size_t>(frames, AILO_SPEECH_SAMPLE_RATE / 50);
      if (!std::all_of(pcm, pcm + count, [](float value) {
            return std::isfinite(value) && value >= -1.0f && value <= 1.0f;
          })) {
        ended = true;
        return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                              "Speech samples must be finite in [-1, 1]");
      }
      int columns = 0;
      const auto features =
          frontend.feed(pcm, static_cast<int>(count), columns);
      append(features, columns);
      const auto status = decode(false, error);
      if (status != AILO_OK) {
        ended = true;
        return status;
      }
      pcm += count;
      frames -= count;
    }
    if (finishing) {
      ended = true;
      int columns = 0;
      const auto tail = frontend.finalize(columns);
      append(tail, columns);
      return decode(true, error);
    }
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    ended = true;
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech stream allocation failed");
  } catch (const std::exception &exception) {
    ended = true;
    return ailo_error_set(error, AILO_MODEL_FAILED, exception.what());
  }
}

ailo_status ailo_speech_model_open(const ailo_speech_model_config *config,
                                   ailo_speech_model **out, ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!out || !config || !config->local_path || !config->local_path[0] ||
      config->backend < AILO_BACKEND_AUTO ||
      config->backend > AILO_BACKEND_VULKAN || config->threads < 0 ||
      config->threads > 256)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Invalid speech model path or configuration");
  try {
    ggml_backend_dev_t device = nullptr;
    if (config->backend == AILO_BACKEND_VULKAN) {
      for (const auto &candidate : ailo::client::gpu_devices())
        if (candidate.eligible) {
          device = candidate.device;
          break;
        }
      if (!device)
        return ailo_error_set(error, AILO_UNSUPPORTED,
                              "No eligible Vulkan speech device");
    }
    auto model =
        std::make_shared<Model>(config->threads ? config->threads : 2, device);
    if (!model->backend.handle())
      return ailo_error_set(
          error, AILO_MODEL_FAILED,
          "Could not initialize the requested speech backend");
    if (!model->loader.load(config->local_path))
      return ailo_error_set(error, AILO_MODEL_FAILED,
                            "Could not load the Parakeet GGUF");
    const auto &metadata = model->loader.config();
    if (metadata.arch != "rnnt" || !has_chunk_schedule(metadata) ||
        metadata.sample_rate != AILO_SPEECH_SAMPLE_RATE ||
        metadata.normalize != "NA")
      return ailo_error_set(
          error, AILO_UNSUPPORTED,
          "Expected a cache-aware 16 kHz streaming RNN-T GGUF");
    if (!model->loader.realize_weights(model->backend.handle()))
      return ailo_error_set(error, AILO_MODEL_FAILED,
                            "Could not place Parakeet model weights");
    *out = new ailo_speech_model{std::move(model), device ? AILO_BACKEND_VULKAN
                                                          : AILO_BACKEND_CPU};
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech model allocation failed");
  } catch (const std::exception &exception) {
    return ailo_error_set(error, AILO_MODEL_FAILED, exception.what());
  }
}

ailo_backend_policy ailo_speech_model_backend(const ailo_speech_model *model) {
  return model ? model->placement : AILO_BACKEND_AUTO;
}

void ailo_speech_model_close(ailo_speech_model *model) { delete model; }

ailo_status ailo_speech_stream_open(ailo_speech_model *model,
                                    const char *language, ailo_output_sink sink,
                                    void *user, ailo_speech_stream **out,
                                    ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!model || !sink || !out)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech stream requires a model and a sink");
  try {
    auto &state = *model->model;
    const auto &prompt = state.loader.config().prompt;
    if (language && *language && prompt.present &&
        prompt.lang_to_index(language) < 0)
      return ailo_error_set(
          error, AILO_INVALID_ARGUMENT,
          "Speech model does not support the requested locale");
    std::lock_guard<std::mutex> lock(state.compute);
    const pk::BackendScope route(state.backend);
    *out = new ailo_speech_stream(model->model, language, sink, user);
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Speech stream allocation failed");
  } catch (const std::exception &exception) {
    return ailo_error_set(error, AILO_MODEL_FAILED, exception.what());
  }
}

ailo_status ailo_speech_stream_push(ailo_speech_stream *stream,
                                    const float *pcm, size_t frames,
                                    ailo_error *error) {
  ailo_error_clear(error);
  if (!stream || (!pcm && frames > 0))
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech push requires a stream and valid PCM");
  return stream->process(pcm, frames, false, error);
}
ailo_status ailo_speech_stream_finish(ailo_speech_stream *stream,
                                      ailo_error *error) {
  ailo_error_clear(error);
  if (!stream)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Speech finish requires a stream");
  return stream->process(nullptr, 0, true, error);
}
void ailo_speech_stream_close(ailo_speech_stream *stream) { delete stream; }
