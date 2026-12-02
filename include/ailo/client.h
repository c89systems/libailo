#ifndef AILO_CLIENT_H
#define AILO_CLIENT_H

#include "ailo/cache.h"
#include "ailo/media.h"
#include "ailo/model.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ailo_client ailo_client;
typedef struct ailo_continuation ailo_continuation;
struct pslog_logger;
struct ailo_compactor;
struct ailo_compaction_policy;
struct ailo_compaction_info;
struct ailo_auto_compaction_policy;
struct ailo_openai_config;
struct ailo_api_info;

typedef enum ailo_role {
  AILO_ROLE_USER = 0,
  AILO_ROLE_SYSTEM,
  AILO_ROLE_DEVELOPER,
  AILO_ROLE_ASSISTANT,
  AILO_ROLE_TOOL
} ailo_role;

typedef enum ailo_item_kind {
  AILO_ITEM_MESSAGE = 0,
  AILO_ITEM_FUNCTION_CALL,
  AILO_ITEM_FUNCTION_RESULT,
  AILO_ITEM_REASONING,
  AILO_ITEM_COMPACTION
} ailo_item_kind;

typedef enum ailo_content_kind {
  AILO_CONTENT_TEXT = 0,
  AILO_CONTENT_IMAGE,
  AILO_CONTENT_AUDIO,
  AILO_CONTENT_REFUSAL
} ailo_content_kind;

/** Borrowed bytes; text is UTF-8. The length excludes any terminating NUL. */
typedef struct ailo_content {
  ailo_content_kind kind;
  const void *data;
  size_t size;
  /** Image/audio only; NULL detects format and uses automatic detail. */
  const ailo_media_metadata *media;
} ailo_content;

/** Ordered conversation item. Function calls require call_id/name/arguments;
 * arguments is a JSON object. Results require call_id and text content.
 * Call/result roles may be zero (implied assistant/tool) or their explicit
 * role. Message name is an optional participant name. Item IDs and call IDs
 * are independent, unique identities. Fields unused by a kind are zero/NULL. */
typedef struct ailo_item {
  ailo_item_kind kind;
  ailo_role role;
  const char *id;
  const char *call_id;
  const char *name;
  const ailo_content *content;
  size_t content_count;
  const char *arguments;
  /** Preserve this item during semantic compaction. Instructions are always
   * protected. This flag does not change ordinary template rendering. */
  ailo_bool pinned;
  /** COMPACTION only: opaque authenticated libailo state, with a required id.
   * No role/content/function fields are used by that kind. Replay requires
   * compatible model/template identity, namespace and compactor keys. */
  const char *encrypted_content;
} ailo_item;

typedef enum ailo_gpu_split {
  AILO_GPU_SPLIT_LAYER = 0,
  AILO_GPU_SPLIT_NONE,
  AILO_GPU_SPLIT_ROW
} ailo_gpu_split;
/** Ordered identities returned by devices(), never enumeration indices.
 * Empty selection uses all eligible Vulkan devices. Optional weights require
 * an explicit list, matching counts, finite nonnegative values and a positive
 * sum. Layer rounding follows the pinned native backend. Positive participants
 * must receive a repeating or output layer; zero weights need not participate.
 * NONE selects one device; ROW is unsupported by the Vulkan receiver.
 * All arrays and strings are copied by the constructor. */
typedef struct ailo_gpu_config {
  const char *const *devices;
  size_t device_count;
  const double *weights;
  size_t weight_count;
  ailo_gpu_split split;
} ailo_gpu_config;

/** Optional matched encoder/projector. Zero limits select the documented
 * defaults. Strings/source options are copied; resolver user state remains
 * borrowed until client destruction. Encoder placement is independent of
 * language-model layer splitting. */
typedef struct ailo_multimodal_config {
  ailo_model_source projector;
  ailo_backend_policy backend;
  const char *device;
  size_t max_parts;
  size_t max_part_bytes;
  size_t max_total_bytes;
  size_t max_image_pixels;
  size_t max_decoded_bytes;
  unsigned int max_audio_seconds;
  long resolver_timeout_ms;
  ailo_media_resolver resolver;
  void *user_data;
} ailo_multimodal_config;

/** Constructor copies source strings/checksums and model_id/template strings.
 * Source callback user state stays borrowed until destroy. Zero selects eager
 * loading and automatic backend selection. An empty source selects the pinned
 * text model or the matched default bundle when multimodal is configured. */
typedef struct ailo_client_config {
  ailo_model_source source;
  const char *model_id;
  const char *chat_template;
  ailo_backend_policy backend;
  ailo_bool lazy;
  /** Zero selects all eligible GPU layers; positive values bound offload. */
  int gpu_layers;
  /** Zero selects min(trained context, 4096). */
  ailo_u32 context_tokens;
  /** Zero selects min(context_tokens, 512). */
  ailo_u32 batch_tokens;
  /** Zero selects two CPU threads. */
  int threads;
  /** NULL creates a private default cache. An explicit owner is retained. */
  ailo_cache *cache;
  /** Disable the private default cache; cannot accompany an explicit owner. */
  ailo_bool disable_prompt_cache;
  /** NULL selects a private ephemeral compaction key owner. An explicit owner
   * is retained independently of its receiver shell. No files are written. */
  struct ailo_compactor *compactor;
  /** Copied API/repository configuration; callback user resources are borrowed
   * until destroy. NULL selects the built-in encrypted Pouch repository.
   * Responses store by default. Set ailo_openai_config.zero_data_retention to
   * disable Chat and Responses storage or send store=false in a request. */
  const struct ailo_openai_config *openai;
  /** NULL uses default layer splitting/automatic selection. Explicit placement
   * is never silently retried on CPU. Cannot accompany backend=CPU. */
  const ailo_gpu_config *gpu;
  /** Optional UTF-8 JSON object, at most 1 MiB. Copied and validated at
   * construction. Name/license/source-lineage claims supplement missing GGUF
   * facts; conflicts are recorded, never used to replace loaded facts. */
  const char *model_metadata;
  const ailo_multimodal_config *multimodal;
} ailo_client_config;

typedef struct ailo_logit_bias {
  ailo_i32 token_id;
  double bias;
} ailo_logit_bias;

typedef enum ailo_output_format {
  AILO_OUTPUT_TEXT = 0,
  AILO_OUTPUT_JSON_OBJECT,
  AILO_OUTPUT_JSON_SCHEMA
} ailo_output_format;

typedef struct ailo_function_tool {
  const char *name;
  const char *description;
  /** JSON-object parameter schema. NULL selects an unconstrained object. */
  const char *parameters;
  /** Constrain arguments with the published schema subset. */
  ailo_bool strict;
} ailo_function_tool;

typedef enum ailo_tool_choice {
  AILO_TOOLS_AUTO = 0,
  AILO_TOOLS_NONE,
  AILO_TOOLS_REQUIRED,
  AILO_TOOLS_NAMED
} ailo_tool_choice;

typedef enum ailo_reasoning_mode {
  AILO_REASONING_AUTO = 0,
  AILO_REASONING_DISABLED,
  AILO_REASONING_ENABLED
} ailo_reasoning_mode;

/** Keep borrowed request data unchanged throughout the synchronous call.
 * Zero max_tokens/candidates selects 128/1.
 * Zero temperature is greedy; top_p zero selects 1.0. The default factory uses
 * temperature 0.8/top_p 0.95 and seed 4294967295 for a random sampler seed.
 * Stops are UTF-8 strings; maximum four, maximum 4096 bytes each. */
typedef struct ailo_request {
  const ailo_item *items;
  size_t item_count;
  size_t max_tokens;
  unsigned int candidates;
  double temperature;
  double top_p;
  ailo_u32 seed;
  double frequency_penalty;
  double presence_penalty;
  const char *const *stop;
  size_t stop_count;
  /** Unique vocabulary token IDs, finite biases in [-100, 100]; at most 4096.
   */
  const ailo_logit_bias *logit_bias;
  size_t logit_bias_count;
  /** Emit sampled-token probability events, including stop/EOG tokens.
   * Probabilities normalize logits after bias, penalties and grammar, before
   * top-p and temperature. They describe model uncertainty even in greedy mode.
   */
  ailo_bool logprobs;
  /** Zero to twenty alternatives; nonzero requires logprobs. A grammar may
   * permit fewer alternatives. */
  unsigned int top_logprobs;
  /** Total non-EOG sampled bytes across all candidates; zero selects 16 MiB.
   * Includes bytes withheld by stop/UTF-8 handling. No output is collected. */
  size_t max_output_bytes;
  ailo_output_format output_format;
  /** Required only for JSON_SCHEMA: a UTF-8 JSON schema, at most 64 KiB.
   * Unsupported constraints fail before events/evaluation. */
  const char *json_schema;
  /** At most 128 unique functions; definitions total at most 4 MiB. */
  const ailo_function_tool *tools;
  size_t tool_count;
  ailo_tool_choice tool_choice;
  /** Required only for NAMED. */
  const char *tool_name;
  /** Optional callable subset; definitions remain in the rendered prompt. */
  const char *const *allowed_tools;
  size_t allowed_tool_count;
  /** Factory default true. False allows at most one call per candidate. */
  ailo_bool parallel_tool_calls;
  /** Per candidate, zero selects 128 (one when parallel calls are disabled). */
  size_t max_tool_calls;
  /** Optional application partition within the explicit/private owner. UTF-8,
   * at most 256 bytes. Never bypasses token/model/configuration identity. */
  const char *prompt_cache_key;
  /** Optional owned canonical input history. Generation reads it plus items,
   * and appends only the supplied items after a successful final sink event.
   * Generated output is never collected here; append it explicitly. */
  ailo_continuation *continuation;
  /** AUTO separates an initial reasoning block where template probes qualify
   * its format. Explicit controls fail when the model/template cannot honor
   * them. Effort is forwarded to template controls, never to temperature. */
  ailo_reasoning_mode reasoning;
  const char *reasoning_effort;
  /** Per-candidate hard reasoning-token cap; zero uses only max_tokens.
   * Exhaustion while reasoning is open ends LENGTH, without inventing an
   * answer or a forced summary. Reasoning counts toward max_tokens. */
  size_t max_reasoning_tokens;
  /** NULL disables automatic compaction. Requires an explicit continuation.
   * Policy remains borrowed throughout generation. See ailo/compaction.h. */
  const struct ailo_auto_compaction_policy *auto_compaction;
} ailo_request;

typedef enum ailo_finish_reason {
  AILO_FINISH_NONE = 0,
  AILO_FINISH_STOP,
  AILO_FINISH_LENGTH,
  AILO_FINISH_TOOL_CALLS
} ailo_finish_reason;

typedef enum ailo_event_kind {
  AILO_EVENT_RUN_BEGIN = 0,
  AILO_EVENT_CHOICE_BEGIN,
  AILO_EVENT_TEXT_DELTA,
  AILO_EVENT_CHOICE_END,
  AILO_EVENT_RUN_END,
  AILO_EVENT_TOKEN,
  AILO_EVENT_ITEM_BEGIN,
  AILO_EVENT_CONTENT_BEGIN,
  AILO_EVENT_CONTENT_END,
  AILO_EVENT_ITEM_END,
  AILO_EVENT_USAGE,
  AILO_EVENT_FUNCTION_NAME_DELTA,
  AILO_EVENT_FUNCTION_ARGUMENTS_DELTA,
  AILO_EVENT_REASONING_DELTA,
  AILO_EVENT_COMPACTION,
  /** logprobs only: raw bytes before raw_offset are fully classified.
   * All their source-mapped deltas have already been delivered. */
  AILO_EVENT_OUTPUT_PROGRESS
} ailo_event_kind;

/** A token piece is arbitrary bytes, possibly incomplete UTF-8 or empty.
 * It is separate from the UTF-8 text-delta path. All pointers are borrowed. */
typedef struct ailo_token_probability {
  ailo_i32 token_id;
  const void *data;
  size_t size;
  double logprob;
} ailo_token_probability;

typedef struct ailo_token_info {
  ailo_token_probability chosen;
  const ailo_token_probability *top;
  size_t top_count;
  /** Per-candidate sampled token index and byte offset before stop filtering.
   */
  ailo_u64 index;
  ailo_u64 byte_offset;
  ailo_bool end_of_generation;
} ailo_token_info;

typedef struct ailo_usage {
  ailo_u64 prompt_tokens;
  ailo_u64 completion_tokens;
  ailo_u64 cached_tokens;
  /** Sampled tokens beginning in the qualified reasoning phase, including
   * delimiter tokens. A token crossing into answer text is counted once. */
  ailo_u64 reasoning_tokens;
  /** Separate summary/rebuild work; not ordinary sampled reply tokens. */
  ailo_u64 compaction_prompt_tokens;
  ailo_u64 compaction_completion_tokens;
  ailo_u64 context_replay_tokens;
  unsigned int compaction_passes;
} ailo_usage;

/** Payload and model_id are borrowed only during the callback. Text deltas are
 * safe UTF-8 and emitted as soon as possible, with only bounded stop/UTF-8
 * carry. Sequence numbers are monotonic within a run. No complete answer is
 * retained. */
typedef struct ailo_event {
  ailo_event_kind kind;
  ailo_u64 sequence;
  unsigned int candidate;
  const char *model_id;
  const void *data;
  size_t size;
  ailo_finish_reason finish_reason;
  ailo_usage usage;
  /** Non-NULL only for AILO_EVENT_TOKEN, delivered before its text delta and
   * before evaluating the next token. Adapters exclude suppressed stop/EOG
   * tokens from user-visible content logprobs using byte offsets/text deltas.
   */
  const ailo_token_info *token;
  const char *run_id;
  /** Non-NULL only while an item is active, including its begin/end events.
   * IDs are stable within this run, unique across runs, and borrowed. */
  const char *item_id;
  ailo_item_kind item_kind;
  unsigned int item_index;
  unsigned int content_index;
  /** Stable receiver-owned identity for a function-call item. Name is the
   * bounded prefix known at this event; final at ITEM_END. */
  const char *call_id;
  const char *name;
  /** COMPACTION control event only. Borrowed canonical INPUT window and work
   * metadata; output item lifecycle/IDs stay unchanged. Copy only if needed
   * beyond this callback. No generated reply is collected into this window. */
  const struct ailo_compaction_info *compaction;
  const ailo_item *compacted_items;
  size_t compacted_item_count;
  /** Source coordinate within this candidate's sampled output bytes, matching
   * token.byte_offset. Valid on text/reasoning/argument deltas and progress;
   * framing and suppressed stop bytes still occupy raw coordinates. A delta
   * covers [raw_offset, raw_offset + size). Progress is an exclusive watermark.
   * Coordinates survive context rebuilds; they reset for each candidate. */
  ailo_u64 raw_offset;
  ailo_bool raw_offset_valid;
} ailo_event;

/** Return zero to cancel; a negative value reports sink failure. The consumer
 * accepts the whole event before returning. Reentry into the client is busy. */
typedef int (*ailo_event_sink)(void *user_data, const ailo_event *event);

typedef struct ailo_run_info {
  ailo_usage usage;
  unsigned int completed_candidates;
  ailo_finish_reason finish_reason;
  ailo_backend_policy actual_backend;
  /** Owned run identity, empty for preflight failures. */
  char id[37];
} ailo_run_info;

/** Allocated receiver shell. Do not copy or modify its state/method pointers.
 * Operations are synchronous and serialized; overlap/reentry returns busy.
 * cancel is safe from a callback or another thread while a call is active.
 * Callers must join all operations before destroy; concurrent destruction is
 * invalid. Destroying NULL and freeing a NULL string are accepted. */
struct ailo_client {
  void *state;
  ailo_status (*generate)(ailo_client *, const ailo_request *, ailo_event_sink,
                          void *, ailo_run_info *, ailo_error *);
  ailo_status (*compact)(ailo_client *, const ailo_request *,
                         const struct ailo_compaction_policy *,
                         ailo_continuation **, struct ailo_compaction_info *,
                         ailo_error *);
  ailo_status (*model_card)(ailo_client *, char **, ailo_error *);
  ailo_status (*capabilities)(ailo_client *, char **, ailo_error *);
  ailo_status (*devices)(ailo_client *, char **, ailo_error *);
  ailo_status (*cache_stats)(ailo_client *, ailo_cache_stats *, ailo_error *);
  ailo_status (*cache_clear)(ailo_client *, ailo_error *);
  /** Export the last successful prompt checkpoint to a named cache slot.
   * Import validates into disposable state and seeds reuse; it does not resume
   * generation or change conversation history. Slots are quota/TTL evictable.
   */
  ailo_status (*snapshot_export)(ailo_client *, const char *, ailo_error *);
  ailo_status (*snapshot_import)(ailo_client *, const char *, const char *,
                                 ailo_error *);
  void (*cancel)(ailo_client *);
  void (*destroy)(ailo_client *);
  ailo_status (*chat_completions)(ailo_client *, const void *, size_t,
                                  ailo_output_sink, void *,
                                  struct ailo_api_info *, ailo_error *);
  ailo_status (*chat_retrieve)(ailo_client *, const char *, ailo_bool,
                               ailo_output_sink, void *, struct ailo_api_info *,
                               ailo_error *);
  ailo_status (*chat_delete)(ailo_client *, const char *, ailo_output_sink,
                             void *, struct ailo_api_info *, ailo_error *);
  ailo_status (*responses)(ailo_client *, const void *, size_t,
                           ailo_output_sink, void *, struct ailo_api_info *,
                           ailo_error *);
  ailo_status (*response_retrieve)(ailo_client *, const char *,
                                   ailo_output_sink, void *,
                                   struct ailo_api_info *, ailo_error *);
  ailo_status (*response_delete)(ailo_client *, const char *, ailo_output_sink,
                                 void *, struct ailo_api_info *, ailo_error *);
  ailo_status (*response_compact)(ailo_client *, const void *, size_t,
                                  ailo_output_sink, void *,
                                  struct ailo_api_info *, ailo_error *);
  ailo_status (*conversation_create)(ailo_client *, const void *, size_t,
                                     ailo_output_sink, void *,
                                     struct ailo_api_info *, ailo_error *);
  ailo_status (*conversation_retrieve)(ailo_client *, const char *,
                                       ailo_output_sink, void *,
                                       struct ailo_api_info *, ailo_error *);
  ailo_status (*conversation_update)(ailo_client *, const char *, const void *,
                                     size_t, ailo_output_sink, void *,
                                     struct ailo_api_info *, ailo_error *);
  ailo_status (*conversation_delete)(ailo_client *, const char *,
                                     ailo_output_sink, void *,
                                     struct ailo_api_info *, ailo_error *);
  ailo_status (*conversation_items_create)(ailo_client *, const char *,
                                           const void *, size_t,
                                           ailo_output_sink, void *,
                                           struct ailo_api_info *,
                                           ailo_error *);
  ailo_status (*conversation_item_retrieve)(ailo_client *, const char *,
                                            const char *, const void *, size_t,
                                            ailo_output_sink, void *,
                                            struct ailo_api_info *,
                                            ailo_error *);
  ailo_status (*conversation_item_delete)(ailo_client *, const char *,
                                          const char *, ailo_output_sink,
                                          void *, struct ailo_api_info *,
                                          ailo_error *);
  ailo_status (*conversation_items_list)(ailo_client *, const char *,
                                         const void *, size_t, ailo_output_sink,
                                         void *, struct ailo_api_info *,
                                         ailo_error *);
  ailo_status (*chat_list)(ailo_client *, const void *, size_t,
                           ailo_output_sink, void *, struct ailo_api_info *,
                           ailo_error *);
  ailo_status (*chat_update)(ailo_client *, const char *, const void *, size_t,
                             ailo_output_sink, void *, struct ailo_api_info *,
                             ailo_error *);
  ailo_status (*chat_messages_list)(ailo_client *, const char *, const void *,
                                    size_t, ailo_output_sink, void *,
                                    struct ailo_api_info *, ailo_error *);
  ailo_status (*response_input_items_list)(ailo_client *, const char *,
                                           const void *, size_t,
                                           ailo_output_sink, void *,
                                           struct ailo_api_info *,
                                           ailo_error *);
  ailo_status (*handle)(ailo_client *, const char *, const char *, const void *,
                        size_t, ailo_output_sink, void *,
                        struct ailo_api_info *, ailo_error *);
};

ailo_client_config ailo_client_default_config(void);
ailo_request ailo_request_default(void);
/** Output is NULL on failure. Lazy construction validates/copies the source
 * but performs no acquisition, model load or inference. */
ailo_status ailo_client_new(const ailo_client_config *config,
                            ailo_client **output, ailo_error *error);
/** Derives an owned child from logger; NULL selects the ordinary constructor.
 * Logger output/palette/user resources follow libpslog's borrowed lifetimes
 * and must support native worker threads. Destroying the parent logger is
 * allowed; keep its borrowed resources live until this client is destroyed.
 * Native callbacks must not throw or longjmp. No process-global hook is
 * replaced.
 */
ailo_status ailo_client_new_with_logger(const ailo_client_config *config,
                                        struct pslog_logger *logger,
                                        ailo_client **output,
                                        ailo_error *error);
ailo_status ailo_client_generate(ailo_client *client,
                                 const ailo_request *request,
                                 ailo_event_sink sink, void *user_data,
                                 ailo_run_info *output, ailo_error *error);
ailo_status ailo_client_cache_stats(ailo_client *, ailo_cache_stats *,
                                    ailo_error *);
ailo_status ailo_client_cache_clear(ailo_client *, ailo_error *);
ailo_status ailo_client_snapshot_export(ailo_client *, const char *,
                                        ailo_error *);
ailo_status ailo_client_snapshot_import(ailo_client *, const char *,
                                        const char *, ailo_error *);
/** Owned JSON outputs; release with ailo_string_free. model_card forces a
 * configured lazy load; devices and capabilities never download model files. */
ailo_status ailo_client_model_card(ailo_client *client, char **output,
                                   ailo_error *error);
ailo_status ailo_client_capabilities(ailo_client *client, char **output,
                                     ailo_error *error);
ailo_status ailo_client_devices(ailo_client *client, char **output,
                                ailo_error *error);
void ailo_client_cancel(ailo_client *client);
void ailo_client_destroy(ailo_client *client);

#ifdef __cplusplus
}
#endif
#endif
