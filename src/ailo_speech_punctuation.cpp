/* Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT. */
#include "ailo/speech.h"
#include "ailo_backend_internal.hpp"
#include "ailo_error_internal.h"
#include "ailo_speech_punctuation_internal.hpp"
#include "llama.h"
#include "unicode-data.h"
#include "unicode.h"

#include <MNN/Interpreter.hpp>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr size_t window_tokens = 256;
constexpr size_t context_tokens = 32;
constexpr int labels = 18;
// Horizon Labs label IDs group three casing choices under each mark.
constexpr char marks[] = {'\0', '.', ',', '?', '-', ':'};

void require(bool valid, const char *reason) {
  if (!valid)
    throw std::runtime_error(reason);
}

struct backend_lifetime {
  backend_lifetime() { ailo::detail::backend_acquire(); }
  ~backend_lifetime() { ailo::detail::backend_release(); }
};

struct word {
  size_t text_begin, text_end;
  size_t token_begin, token_end;
};

uint32_t uppercase(uint32_t code) {
  const auto &table = unicode_map_uppercase;
  const auto entry = std::lower_bound(
      table.begin(), table.end(), code,
      [](const auto &pair, uint32_t key) { return pair.first < key; });
  return entry != table.end() && entry->first == code ? entry->second : code;
}

std::string lower(const std::string &text) {
  std::string result;
  for (size_t at = 0; at < text.size();)
    result +=
        unicode_cpt_to_utf8(unicode_tolower(unicode_cpt_from_utf8(text, at)));
  return result;
}
} // namespace

struct speech_punctuation_state {
  ailo_speech_punctuation shell{this, ailo_speech_punctuation_apply,
                                ailo_speech_punctuation_close};
  speech_punctuation_state(const char *model_path, const char *vocab_path);

  std::string format(const std::string &, size_t, size_t);
  const float *classify(const llama_token *, size_t);

  backend_lifetime backend;
  std::unique_ptr<llama_model, decltype(&llama_model_free)> tokenizer{
      nullptr, llama_model_free};
  const llama_vocab *vocab = nullptr;
  std::unique_ptr<MNN::Interpreter> model;
  MNN::Session *session = nullptr;
  MNN::Tensor *ids = nullptr, *mask = nullptr;
  size_t shape = 0;
};

speech_punctuation_state::speech_punctuation_state(const char *model_path,
                                                   const char *vocab_path) {
  auto params = llama_model_default_params();
  params.vocab_only = true;
  params.n_gpu_layers = 0;
  tokenizer.reset(llama_model_load_from_file(vocab_path, params));
  require(bool(tokenizer), "Could not load punctuation vocabulary");
  vocab = llama_model_get_vocab(tokenizer.get());
  require(vocab && llama_vocab_n_tokens(vocab) == 256000 &&
              llama_vocab_bos(vocab) == 2 && llama_vocab_eos(vocab) == 1,
          "Expected the Horizon Labs punctuation vocabulary");

  model.reset(MNN::Interpreter::createFromFile(model_path));
  require(bool(model), "Could not load punctuation model");
  model->setSessionMode(MNN::Interpreter::Session_Resize_Defer);
  MNN::ScheduleConfig schedule;
  schedule.type = MNN_FORWARD_CPU;
  schedule.numThread = 2;
  session = model->createSession(schedule);
  require(session != nullptr, "Could not open the punctuation CPU session");
  const auto &inputs = model->getSessionInputAll(session);
  require(inputs.size() == 2 && inputs.count("input_ids") &&
              inputs.count("attention_mask"),
          "Expected punctuation inputs input_ids and attention_mask");
  ids = inputs.at("input_ids");
  mask = inputs.at("attention_mask");
  require(ids && mask && ids->getType() == halide_type_of<int32_t>() &&
              mask->getType() == halide_type_of<int32_t>(),
          "Expected integer punctuation inputs");
}

const float *speech_punctuation_state::classify(const llama_token *tokens,
                                                size_t count) {
  const size_t length = count + 2;
  if (shape != length) {
    const std::vector<int> dims{1, static_cast<int>(length)};
    model->resizeTensor(ids, dims);
    model->resizeTensor(mask, dims);
    model->resizeSession(session);
    int resize = -1;
    require(model->getSessionInfo(session, MNN::Interpreter::RESIZE_STATUS,
                                  &resize) &&
                resize == 0,
            "Could not resize punctuation inputs");
    shape = length;
  }
  auto *input = ids->host<int32_t>();
  auto *attention = mask->host<int32_t>();
  require(input && attention, "Could not access punctuation input tensors");
  // MNN may reuse input storage for intermediate values. Refill both inputs
  // on every inference, including when the next window has the same shape.
  input[0] = llama_vocab_bos(vocab);
  std::copy_n(tokens, count, input + 1);
  input[length - 1] = llama_vocab_eos(vocab);
  std::fill_n(attention, length, 1);
  require(model->runSession(session) == MNN::NO_ERROR,
          "Punctuation inference failed");
  const auto &outputs = model->getSessionOutputAll(session);
  require(outputs.size() == 1 && outputs.count("logits"),
          "Expected one punctuation logits tensor");
  const auto *logits = outputs.at("logits");
  require(logits && logits->getType() == halide_type_of<float>() &&
              logits->getDimensionType() == MNN::Tensor::CAFFE &&
              logits->shape() == std::vector<int>({1, int(length), labels}) &&
              logits->host<float>(),
          "Expected punctuation logits shaped [1,tokens,18]");
  return logits->host<float>();
}

std::string speech_punctuation_state::format(const std::string &text,
                                             size_t begin, size_t end) {
  std::vector<llama_token> tokens;
  std::vector<word> words;
  size_t word_end = 0;
  for (size_t at = text.find_first_not_of(' '); at != std::string::npos;
       at = text.find_first_not_of(' ', word_end)) {
    word_end = std::min(text.find(' ', at), text.size());
    const auto normalized = lower(text.substr(at, word_end - at));
    const auto size = static_cast<int32_t>(normalized.size());
    const int32_t needed = -llama_tokenize(vocab, normalized.data(), size,
                                           nullptr, 0, false, false);
    require(needed > 0, "Could not tokenize punctuation input");
    const size_t before = tokens.size();
    tokens.resize(before + needed);
    require(llama_tokenize(vocab, normalized.data(), size,
                           tokens.data() + before, needed, false,
                           false) == needed,
            "Could not tokenize punctuation input");
    words.push_back({at, word_end, before, tokens.size()});
  }

  const auto before = [&](size_t at) {
    return static_cast<size_t>(
        std::lower_bound(words.begin(), words.end(), at,
                         [](const word &entry, size_t offset) {
                           return entry.text_begin < offset;
                         }) -
        words.begin());
  };
  const size_t stop = before(end);
  std::string output;
  size_t text_at = begin;
  for (size_t first = before(begin); first < stop;) {
    // Bound attention memory for long utterances. Use nearby context on both
    // sides and render each word once, using its final subword's label.
    constexpr size_t body = window_tokens - 2 - 2 * context_tokens;
    const size_t start = std::max(
        words[first].token_begin,
        words[first].token_end > body ? words[first].token_end - body : 0);
    size_t last = first + 1;
    while (last < stop && words[last].token_end - start <= body)
      ++last;
    const size_t left = start > context_tokens ? start - context_tokens : 0;
    const size_t right =
        std::min(tokens.size(), words[last - 1].token_end + context_tokens);
    const float *logits = classify(tokens.data() + left, right - left);
    for (; first < last; ++first) {
      const auto &word = words[first];
      // The initial BOS offsets the row, cancelling the exclusive token end.
      const float *row = logits + (word.token_end - left) * labels;
      require(std::all_of(row, row + labels,
                          [](float val) { return std::isfinite(val); }),
              "Punctuation model returned non-finite logits");
      const int label =
          static_cast<int>(std::max_element(row, row + labels) - row);
      output.append(text, text_at, word.text_begin - text_at);
      size_t at = word.text_begin;
      const int casing = label % 3;
      while (casing != 0 && at < word.text_end) {
        output +=
            unicode_cpt_to_utf8(uppercase(unicode_cpt_from_utf8(text, at)));
        if (casing == 1)
          break;
      }
      output.append(text, at, word.text_end - at);
      const char mark = marks[label / 3];
      if (mark != '\0')
        output += mark;
      text_at = word.text_end;
    }
  }
  output.append(text, text_at, end - text_at);
  return output;
}

ailo_status ailo_speech_punctuation_open(const char *model_path,
                                         const char *vocab_path,
                                         ailo_speech_punctuation **out,
                                         ailo_error *error) {
  ailo_error_clear(error);
  if (out)
    *out = nullptr;
  if (!out || !model_path || !*model_path || !vocab_path || !*vocab_path)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Punctuation requires model and vocabulary paths");
  try {
    auto *state = new speech_punctuation_state(model_path, vocab_path);
    *out = &state->shell;
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Punctuation allocation failed");
  } catch (const std::exception &exception) {
    return ailo_error_set(error, AILO_MODEL_FAILED, exception.what());
  }
}

ailo_status ailo_speech_punctuation_apply(ailo_speech_punctuation *punctuation,
                                          const char *text, size_t length,
                                          ailo_output_sink sink, void *user,
                                          ailo_error *error) {
  ailo_error_clear(error);
  if (!punctuation || !text || !sink ||
      length > AILO_SPEECH_UTTERANCE_MAX_BYTES ||
      std::find(text, text + length, '\0') != text + length)
    return ailo_error_set(error, AILO_INVALID_ARGUMENT,
                          "Punctuation requires at most 4096 bytes of text");
  return ailo::speech::punctuate(punctuation, {text, length}, 0, length, sink,
                                 user, error);
}

ailo_status ailo::speech::punctuate(ailo_speech_punctuation *punctuation,
                                    std::string_view input, size_t begin,
                                    size_t end, ailo_output_sink sink,
                                    void *user, ailo_error *error) {
  if (begin == end)
    return AILO_OK;
  try {
    auto &state = *static_cast<speech_punctuation_state *>(punctuation->state);
    const auto result = state.format(std::string(input), begin, end);
    const int accepted = sink(user, result.data(), result.size());
    if (accepted == 0)
      return ailo_error_set(error, AILO_CANCELLED,
                            "Punctuation sink cancelled");
    if (accepted < 0)
      return ailo_error_set(error, AILO_SINK_FAILED, "Punctuation sink failed");
    return AILO_OK;
  } catch (const std::bad_alloc &) {
    return ailo_error_set(error, AILO_NO_MEMORY,
                          "Punctuation allocation failed");
  } catch (const std::exception &exception) {
    return ailo_error_set(error, AILO_MODEL_FAILED, exception.what());
  }
}

void ailo_speech_punctuation_close(ailo_speech_punctuation *punctuation) {
  if (punctuation)
    delete static_cast<speech_punctuation_state *>(punctuation->state);
}
