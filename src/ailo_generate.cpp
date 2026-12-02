#include "ailo_auto_compaction_internal.hpp"
#include "ailo_cache_internal.hpp"
#include "ailo_client_internal.hpp"
#include "ailo_compaction_internal.hpp"
#include "ailo_conversation_internal.hpp"
#include "ailo_media_internal.hpp"
#include "ailo_reasoning_internal.hpp"
#include "ailo_sampling_internal.hpp"
#include "ailo_schema_internal.hpp"
#include "ailo_text_stream_internal.hpp"
#include "ailo_tools_internal.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <openssl/rand.h>

namespace ailo {
namespace client {
namespace {

struct emitter {
  state &self;
  ailo_event_sink sink;
  void *user;
  ailo_run_info &info;
  uint64_t sequence = 0;
  unsigned candidate = 0;
  std::string run_id{}, item_id{}, call_id{}, name{};
  ailo_item_kind item_kind = AILO_ITEM_MESSAGE;
  unsigned item_index = 0;
  bool item_active = false;
  emitter(state &value, ailo_event_sink callback, void *context,
          ailo_run_info &run)
      : self(value), sink(callback), user(context), info(run) {
    unsigned char nonce[16];
    if (RAND_bytes(nonce, sizeof(nonce)) != 1)
      throw failure(AILO_INTERNAL_ERROR,
                    "Cannot create an inference run identity");
    static const char hex[] = "0123456789abcdef";
    run_id = "run_";
    for (unsigned char ch : nonce) {
      run_id += hex[ch >> 4];
      run_id += hex[ch & 15];
    }
    std::memcpy(info.id, run_id.c_str(), run_id.size() + 1);
  }
  void send(ailo_event_kind kind, const char *data = nullptr, size_t size = 0,
            ailo_finish_reason finish = AILO_FINISH_NONE,
            const ailo_token_info *token = nullptr,
            const compaction_change *change = nullptr,
            uint64_t origin = no_offset) {
    if (self.is_cancelled())
      throw failure(AILO_CANCELLED, "Generation cancelled");
    ailo_event event{};
    event.kind = kind;
    event.sequence = detail::from_unsigned(sequence++);
    event.candidate = candidate;
    event.model_id = self.id.c_str();
    event.data = data;
    event.size = size;
    event.finish_reason = finish;
    event.usage = info.usage;
    event.token = token;
    event.run_id = run_id.c_str();
    event.item_id = item_active ? item_id.c_str() : nullptr;
    event.item_kind = item_kind;
    event.item_index = item_index;
    event.call_id = item_active && item_kind == AILO_ITEM_FUNCTION_CALL
                        ? call_id.c_str()
                        : nullptr;
    event.name = event.call_id ? name.c_str() : nullptr;
    if (origin != no_offset) {
      event.raw_offset = detail::from_unsigned(origin);
      event.raw_offset_valid = 1;
    }
    if (change) {
      event.compaction = &change->info;
      event.compacted_items = change->items.data();
      event.compacted_item_count = change->items.size();
    }
    int accepted;
    try {
      accepted = sink(user, &event);
    } catch (const std::bad_alloc &) {
      throw;
    } catch (...) {
      throw failure(AILO_INTERNAL_ERROR, "The event sink raised an exception");
    }
    if (accepted < 0)
      throw failure(AILO_SINK_FAILED, "The event sink failed");
    if (!accepted || self.is_cancelled())
      throw failure(AILO_CANCELLED, "Generation cancelled by the event sink");
  }
  void begin_message() {
    begin_item(AILO_ITEM_MESSAGE);
    send(AILO_EVENT_CONTENT_BEGIN);
  }
  void begin_item(ailo_item_kind kind) {
    item_kind = kind;
    const auto suffix = run_id.substr(4) + "_" + std::to_string(candidate) +
                        "_" + std::to_string(item_index);
    item_id = (kind == AILO_ITEM_MESSAGE     ? "msg_"
               : kind == AILO_ITEM_REASONING ? "rs_"
                                             : "fc_") +
              suffix;
    call_id = "call_" + suffix;
    name.clear();
    item_active = true;
    send(AILO_EVENT_ITEM_BEGIN);
  }
  void end_message(ailo_finish_reason finish) {
    send(AILO_EVENT_CONTENT_END, nullptr, 0, finish);
    send(AILO_EVENT_ITEM_END, nullptr, 0, finish);
    item_active = false;
    ++item_index;
  }
  void tool(const tool_output_event &event, uint64_t origin) {
    if (event.kind == tool_output_kind::text) {
      if (!item_active)
        begin_message();
      send(AILO_EVENT_TEXT_DELTA, event.data, event.size, AILO_FINISH_NONE,
           nullptr, nullptr, origin);
    } else if (event.kind == tool_output_kind::begin) {
      if (item_active)
        end_message(AILO_FINISH_NONE);
      begin_item(AILO_ITEM_FUNCTION_CALL);
    } else if (event.kind == tool_output_kind::name) {
      name.append(event.data, event.size);
      send(AILO_EVENT_FUNCTION_NAME_DELTA, event.data, event.size);
    } else if (event.kind == tool_output_kind::arguments) {
      send(AILO_EVENT_FUNCTION_ARGUMENTS_DELTA, event.data, event.size,
           AILO_FINISH_NONE, nullptr, nullptr, origin);
    } else {
      send(AILO_EVENT_ITEM_END, nullptr, 0, AILO_FINISH_TOOL_CALLS);
      item_active = false;
      ++item_index;
    }
  }
};

void evaluate(state &self, const llama_token *tokens, size_t size,
              size_t position, bool prompt = false) {
  const size_t batch_size = llama_n_batch(self.context.get());
  for (size_t offset = 0; offset < size;) {
    if (self.is_cancelled())
      throw failure(AILO_CANCELLED, "Generation cancelled");
    const auto n = static_cast<int32_t>(std::min(batch_size, size - offset));
    std::unique_ptr<llama_batch_ext, decltype(&llama_batch_ext_free)> batch(
        llama_batch_ext_init(self.context.get()), llama_batch_ext_free);
    if (!batch)
      throw std::bad_alloc();
    for (int32_t i = 0; i < n; ++i) {
      const auto index = llama_batch_ext_add_token(
          batch.get(), 0, tokens[offset + static_cast<size_t>(i)]);
      if (index < 0)
        throw failure(AILO_MODEL_FAILED,
                      "Cannot construct native text evaluation batch");
      const llama_pos pos =
          static_cast<llama_pos>(position + offset + static_cast<size_t>(i));
      llama_batch_ext_set_pos(batch.get(), index, &pos);
      llama_batch_ext_set_output_logits(batch.get(), index, i == n - 1);
    }
    if (llama_process(self.context.get(), LLAMA_PROCESS_TYPE_DECODE,
                      batch.get()))
      throw failure(self.is_cancelled() ? AILO_CANCELLED : AILO_MODEL_FAILED,
                    "Native token evaluation failed");
    if (prompt && self.cache)
      self.cache->evaluated_tokens.fetch_add(static_cast<size_t>(n));
    offset += static_cast<size_t>(n);
  }
}
struct prompt_evaluation {
  std::unique_ptr<media_prompt> media;
  std::vector<llama_token> tokens;
  size_t positions = 0, count = 0;
  prompt_evaluation(state &self, const conversation &input,
                    const std::string &prompt) {
    if (!input.media.empty()) {
      media = std::make_unique<media_prompt>(self, input, prompt);
      tokens = media->text_tokens;
      positions = media->positions;
      count = media->tokens;
    } else {
      count = positions = prompt_token_count(self, prompt);
      tokens.resize(count);
      if (llama_tokenize(llama_model_get_vocab(self.model.get()), prompt.data(),
                         static_cast<int32_t>(prompt.size()), tokens.data(),
                         static_cast<int32_t>(count), true,
                         true) != static_cast<int32_t>(count))
        throw failure(AILO_MODEL_FAILED, "Prompt tokenization failed");
    }
  }
  size_t capacity(size_t unfinished = 0) const {
    return prompt_context_usage(count, positions, unfinished);
  }
  size_t prefill(state &self, const std::string &partition, std::string &key) {
    self.active_media_key = media ? media->identity : "";
    self.active_media_positions = positions;
    self.active_media_tokens = count;
    const size_t reused =
        self.cache ? self.cache->restore(self, tokens, partition) : 0;
    const size_t checkpoint = tokens.size() - 1;
    if (media) {
      if (!reused)
        media->evaluate_prefix();
    } else if (reused < checkpoint)
      evaluate(self, tokens.data() + reused, checkpoint - reused, reused, true);
    if (self.cache)
      key = self.cache->capture(self, tokens, checkpoint, partition);
    evaluate(self, tokens.data() + checkpoint, 1, positions - 1, true);
    return media && reused ? count - 1 : reused;
  }
};
} // namespace

void generate(state &self, const ailo_request &request, ailo_event_sink sink,
              void *user, ailo_run_info &info,
              continuation_transaction *history, const compaction_task *task) {
  const size_t limit = request.max_tokens ? request.max_tokens : 128;
  const unsigned candidates = request.candidates ? request.candidates : 1;
  const double top_p = request.top_p ? request.top_p : 1.0;
  validate_sampling(request);
  if (candidates > 16 || limit > static_cast<size_t>(INT32_MAX) ||
      !std::isfinite(request.temperature) || request.temperature < 0 ||
      request.temperature > 2 || !std::isfinite(top_p) || top_p <= 0 ||
      top_p > 1 || !std::isfinite(request.frequency_penalty) ||
      std::abs(request.frequency_penalty) > 2 ||
      !std::isfinite(request.presence_penalty) ||
      std::abs(request.presence_penalty) > 2 || request.stop_count > 4 ||
      (request.stop_count && !request.stop))
    throw failure(AILO_INVALID_ARGUMENT,
                  "Invalid sampling limits or stop array");
  std::vector<std::string> stops;
  for (size_t i = 0; i < request.stop_count; ++i) {
    if (!request.stop[i])
      throw failure(AILO_INVALID_ARGUMENT, "Stop string is missing");
    const size_t size = strnlen(request.stop[i], 4097);
    if (!size || size > 4096)
      throw failure(AILO_INVALID_ARGUMENT,
                    "Stop strings must contain 1 to 4096 bytes");
    require_utf8(request.stop[i], size);
    stops.emplace_back(request.stop[i], size);
  }
  const auto answer_grammar = output_grammar(request);
  const auto compose_grammar = [&](const tool_plan &tools,
                                   const reasoning_plan &reasoning,
                                   const ailo_request &input) {
    auto active =
        tools.definitions.empty() ? answer_grammar : tool_grammar(tools, input);
    return reasoning.active ? reasoning_grammar(reasoning.format, active)
                            : active;
  };
  const auto partition = self.generation_partition(request.prompt_cache_key);
  if (request.auto_compaction && !history)
    throw failure(AILO_INVALID_ARGUMENT,
                  "Automatic compaction requires an explicit continuation");
  std::unique_ptr<automatic_compaction> automatic;
  if (request.auto_compaction)
    automatic = std::make_unique<automatic_compaction>(
        self, *history, *request.auto_compaction, task);
  const bool allow_unanswered_reasoning =
      task && task->allow_unanswered_reasoning;
  auto tools = prepare_tools(request);
  auto input = prepare_replay(self, request, false, allow_unanswered_reasoning);
  auto reasoning = render_prompt(self, input, tools, request);
  auto grammar = compose_grammar(tools, reasoning, request);
  const auto *vocab = llama_model_get_vocab(self.model.get());
  auto prepared =
      std::make_unique<prompt_evaluation>(self, input, reasoning.prompt);
  std::unique_ptr<compaction_change> preflight;
  if (automatic && prepared->capacity() >= automatic->policy.trigger_tokens) {
    // Validate the final-answer grammar and sampler before summary work can
    // start the streaming response.
    sampling validate(vocab, request, 0, llama_n_ctx(self.context.get()),
                      grammar, reasoning.active ? "reasoning-root" : "root");
    prepared.reset();
    preflight = std::make_unique<compaction_change>(automatic->propose(0));
    automatic->adopt(*preflight);
    tools = prepare_tools(request);
    input = prepare_replay(self, request, false, allow_unanswered_reasoning);
    reasoning = render_prompt(self, input, tools, request);
    grammar = compose_grammar(tools, reasoning, request);
    prepared =
        std::make_unique<prompt_evaluation>(self, input, reasoning.prompt);
  }
  const char *grammar_root = reasoning.active ? "reasoning-root" : "root";
  const auto count = prepared->count;
  if (prepared->capacity(
          automatic ? automatic->policy.compaction.output_reserve_tokens
                    : limit) > llama_n_ctx(self.context.get()))
    throw failure(AILO_CONTEXT_LIMIT,
                  "Prompt plus output budget exceeds the loaded context");
  identify_cache(self);
  info.usage.prompt_tokens =
      detail::from_unsigned(static_cast<uint64_t>(count));
  info.actual_backend = self.actual;
  // Validate model-specific token IDs before emitting events or evaluating.
  sampling first_sampler(vocab, request, 0, llama_n_ctx(self.context.get()),
                         grammar, grammar_root);
  auto account = [&](const compaction_change &change) {
    auto add = [](ailo_u64 &target, ailo_u64 amount) {
      target = detail::from_unsigned(detail::to_native(target) +
                                     detail::to_native(amount));
    };
    add(info.usage.compaction_prompt_tokens, change.info.summary_prompt_tokens);
    add(info.usage.compaction_completion_tokens,
        change.info.summary_completion_tokens);
    add(info.usage.context_replay_tokens,
        detail::from_unsigned(change.info.replayed_tokens));
    info.usage.compaction_passes += change.info.summary_passes;
  };
  if (preflight)
    account(*preflight);
  emitter output{self, sink, user, info};
  output.send(AILO_EVENT_RUN_BEGIN);
  if (preflight) {
    output.send(AILO_EVENT_COMPACTION, nullptr, 0, AILO_FINISH_NONE, nullptr,
                preflight.get());
    preflight.reset();
  }
  struct reset {
    state &self;
    ~reset() {
      llama_memory_clear(llama_get_memory(self.context.get()), true);
      self.active_media_key.clear();
      self.active_media_positions = self.active_media_tokens = 0;
    }
  } reset_context{self};
  uint64_t generated = 0;
  uint64_t reasoned = 0;
  size_t output_bytes = 0;
  std::string checkpoint_key;
  const size_t output_limit =
      request.max_output_bytes ? request.max_output_bytes : 16 * 1024 * 1024;
  for (unsigned candidate = 0; candidate < candidates; ++candidate) {
    output.candidate = candidate;
    output.item_index = 0;
    llama_memory_clear(llama_get_memory(self.context.get()), true);
    output.send(AILO_EVENT_CHOICE_BEGIN);
    if (reasoning.active) {
      output.begin_item(AILO_ITEM_REASONING);
      output.send(AILO_EVENT_CONTENT_BEGIN);
    } else if (tools.definitions.empty())
      output.begin_message();
    {
      struct prefill_timing {
        cache_state *cache;
        std::chrono::steady_clock::time_point start =
            std::chrono::steady_clock::now();
        ~prefill_timing() {
          if (cache)
            cache->prefill_microseconds.fetch_add(elapsed_us(start));
        }
      } timing{self.cache.get()};
      const size_t reused = prepared->prefill(self, partition, checkpoint_key);
      if (!candidate)
        info.usage.cached_tokens = detail::from_unsigned(reused);
    }
    std::unique_ptr<sampling> additional;
    if (candidate)
      additional = std::make_unique<sampling>(vocab, request, candidate,
                                              llama_n_ctx(self.context.get()),
                                              grammar, grammar_root);
    sampling &sampler = candidate ? *additional : first_sampler;
    for (llama_token token : prepared->tokens)
      sampler.accept(token);
    std::unique_ptr<json_validation> validation;
    if (request.output_format != AILO_OUTPUT_TEXT)
      validation = std::make_unique<json_validation>(output_limit);
    bool validated_text = false;
    std::unique_ptr<tool_output_stream> tool_output;
    if (!tools.definitions.empty())
      tool_output = std::make_unique<tool_output_stream>(
          tools,
          validation ? tool_output_mode::structured
                     : tool_output_mode::interleaved,
          output_limit, [&](const tool_output_event &event) {
            if (validation && event.kind == tool_output_kind::text) {
              validation->push(event.data, event.size);
              validated_text = true;
            }
            output.tool(event, tool_output->output_offset());
          });
    auto answer_sink = [&](const char *data, size_t size, uint64_t origin) {
      if (tool_output) {
        tool_output->push(data, size, origin);
        return;
      }
      if (validation) {
        validation->push(data, size);
        validated_text = true;
      }
      output.send(AILO_EVENT_TEXT_DELTA, data, size, AILO_FINISH_NONE, nullptr,
                  nullptr, origin);
    };
    std::unique_ptr<reasoning_stream> reasoning_output;
    if (reasoning.active)
      reasoning_output = std::make_unique<reasoning_stream>(
          reasoning.format,
          [&](reasoning_output_kind kind, const char *data, size_t size) {
            if (kind == reasoning_output_kind::reasoning)
              output.send(AILO_EVENT_REASONING_DELTA, data, size,
                          AILO_FINISH_NONE, nullptr, nullptr,
                          reasoning_output->output_offset());
            else if (kind == reasoning_output_kind::end) {
              output.end_message(AILO_FINISH_NONE);
              if (tools.definitions.empty())
                output.begin_message();
            } else
              answer_sink(data, size, reasoning_output->output_offset());
          });
    auto visible_output = [&](const char *data, size_t size, uint64_t origin) {
      if (reasoning_output)
        reasoning_output->push(data, size, origin);
      else
        answer_sink(data, size, origin);
    };
    std::unique_ptr<audio_text_stream> audio_output;
    if (prepared->media && self.media->asr_output && !reasoning.active &&
        tools.definitions.empty() && request.output_format == AILO_OUTPUT_TEXT)
      audio_output = std::make_unique<audio_text_stream>(visible_output);
    text_stream carry(stops, [&](const char *data, size_t size) {
      if (audio_output)
        audio_output->push(data, size, carry.output_offset());
      else
        visible_output(data, size, carry.output_offset());
    });
    ailo_finish_reason finish = AILO_FINISH_LENGTH;
    size_t position = prepared->positions;
    std::vector<llama_token> unfinished;
    if (automatic)
      unfinished.reserve(llama_n_ctx(self.context.get()));
    auto rebuild = [&]() {
      // Prefill already consumed this preparation. Release decoded media
      // before compaction tokenizes the same input again.
      prepared.reset();
      auto change = automatic->propose(unfinished.size());
      auto refreshed = request;
      refreshed.items = change.items.data();
      refreshed.item_count = change.items.size();
      auto refreshed_tools = prepare_tools(refreshed);
      const auto refreshed_input =
          prepare_replay(self, refreshed, false, allow_unanswered_reasoning);
      const auto refreshed_reasoning =
          render_prompt(self, refreshed_input, refreshed_tools, refreshed);
      auto refreshed_grammar =
          compose_grammar(refreshed_tools, refreshed_reasoning, refreshed);
      if (refreshed_grammar != grammar ||
          refreshed_reasoning.active != reasoning.active ||
          refreshed_reasoning.format.open != reasoning.format.open ||
          refreshed_reasoning.format.close != reasoning.format.close ||
          refreshed_reasoning.format.prompt_open !=
              reasoning.format.prompt_open)
        throw failure(
            AILO_UNSUPPORTED,
            "Compaction changes the active output framing or grammar");
      const auto &new_prompt = refreshed_reasoning.prompt;
      auto next = std::make_unique<prompt_evaluation>(self, refreshed_input,
                                                      new_prompt);
      if (next->capacity(unfinished.size()) >= automatic->policy.trigger_tokens)
        throw failure(AILO_CONTEXT_LIMIT,
                      "Compaction cannot fit the protected unfinished output "
                      "below its trigger");
      auto replacement = self.new_context();
      if (!replacement)
        throw failure(self.is_cancelled() ? AILO_CANCELLED : AILO_MODEL_FAILED,
                      "Cannot rebuild the compacted context");
      auto previous = std::move(self.context);
      self.context = std::move(replacement);
      try {
        std::string new_checkpoint;
        const size_t reused = next->prefill(self, partition, new_checkpoint);
        if (!unfinished.empty())
          evaluate(self, unfinished.data(), unfinished.size(), next->positions);
        change.info.reused_tokens = reused;
        change.info.replayed_tokens = next->count - reused + unfinished.size();
        account(change);
        output.send(AILO_EVENT_COMPACTION, nullptr, 0, AILO_FINISH_NONE,
                    nullptr, &change);
        automatic->adopt(change);
        position = next->positions + unfinished.size();
        prepared = std::move(next);
        checkpoint_key = std::move(new_checkpoint);
      } catch (...) {
        self.context = std::move(previous);
        throw;
      }
    };
    uint64_t byte_offset = 0;
    size_t candidate_reasoned = 0;
    for (size_t i = 0; i < limit; ++i) {
      if (self.is_cancelled())
        throw failure(AILO_CANCELLED, "Generation cancelled");
      ailo_token_info token_info{};
      const llama_token token = sampler.sample(self.context.get(), token_info);
      ++generated;
      if (reasoning_output && reasoning_output->in_reasoning()) {
        ++candidate_reasoned;
        ++reasoned;
        info.usage.reasoning_tokens = detail::from_unsigned(reasoned);
      }
      info.usage.completion_tokens = detail::from_unsigned(generated);
      const bool eog = llama_vocab_is_eog(vocab, token);
      const std::string piece =
          eog ? "" : token_piece(vocab, token, !grammar.empty());
      if (piece.size() > output_limit - output_bytes)
        throw failure(AILO_OUT_OF_RANGE,
                      "Generated output exceeds its byte budget");
      output_bytes += piece.size();
      if (request.logprobs) {
        token_info.index = detail::from_unsigned(i);
        token_info.byte_offset = detail::from_unsigned(byte_offset);
        output.send(AILO_EVENT_TOKEN, nullptr, 0, AILO_FINISH_NONE,
                    &token_info);
      }
      byte_offset += piece.size();
      if (eog) {
        finish = AILO_FINISH_STOP;
        break;
      }
      if (carry.push(piece)) {
        if (validation ||
            (reasoning_output && reasoning_output->in_reasoning()) ||
            (tool_output && !tool_output->between_calls()))
          throw failure(AILO_MODEL_FAILED,
                        "A stop sequence interrupted constrained output");
        finish = AILO_FINISH_STOP;
        break;
      }
      if (request.logprobs) {
        const uint64_t settled = std::min(
            {byte_offset, carry.pending_offset(),
             audio_output ? audio_output->pending_offset() : no_offset,
             reasoning_output ? reasoning_output->pending_offset() : no_offset,
             tool_output ? tool_output->pending_offset() : no_offset});
        output.send(AILO_EVENT_OUTPUT_PROGRESS, nullptr, 0, AILO_FINISH_NONE,
                    nullptr, nullptr, settled);
      }
      if (request.max_reasoning_tokens &&
          candidate_reasoned >= request.max_reasoning_tokens &&
          reasoning_output && reasoning_output->in_reasoning())
        break;
      if (i + 1 < limit) {
        if (automatic) {
          if (unfinished.size() >= llama_n_ctx(self.context.get()))
            throw failure(
                AILO_CONTEXT_LIMIT,
                "Unfinished output exceeds the bounded native token window");
          unfinished.push_back(token);
        }
        if (automatic && prepared->capacity(unfinished.size()) >=
                             automatic->policy.trigger_tokens)
          rebuild();
        else {
          if (position >= llama_n_ctx(self.context.get()))
            throw failure(AILO_CONTEXT_LIMIT, "Protected context is full");
          evaluate(self, &token, 1, position++);
        }
      }
    }
    // Length exhaustion can leave the final UTF-8 scalar split across tokens.
    (void)carry.push({}, finish == AILO_FINISH_LENGTH
                             ? text_boundary::truncated
                             : text_boundary::complete);
    if (audio_output)
      audio_output->finish(finish == AILO_FINISH_LENGTH);
    if (reasoning_output)
      reasoning_output->finish(finish == AILO_FINISH_LENGTH);
    if (tool_output) {
      tool_output->finish(finish == AILO_FINISH_LENGTH);
      if (finish == AILO_FINISH_STOP && tool_output->count())
        finish = AILO_FINISH_TOOL_CALLS;
    }
    if (validation && validated_text && finish == AILO_FINISH_STOP)
      validation->finish();
    if (request.logprobs)
      output.send(AILO_EVENT_OUTPUT_PROGRESS, nullptr, 0, AILO_FINISH_NONE,
                  nullptr, nullptr, byte_offset);
    if (output.item_active) {
      if (output.item_kind == AILO_ITEM_MESSAGE ||
          output.item_kind == AILO_ITEM_REASONING)
        output.end_message(finish);
      else {
        output.send(AILO_EVENT_ITEM_END, nullptr, 0, finish);
        output.item_active = false;
      }
    }
    output.send(AILO_EVENT_CHOICE_END, nullptr, 0, finish);
    info.finish_reason = finish;
    ++info.completed_candidates;
  }
  output.send(AILO_EVENT_USAGE, nullptr, 0, info.finish_reason);
  output.send(AILO_EVENT_RUN_END, nullptr, 0, info.finish_reason);
  self.last_checkpoint = std::move(checkpoint_key);
  self.last_checkpoint_partition = partition;
}
} // namespace client
} // namespace ailo
