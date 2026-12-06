#ifndef AILO_OPENAI_H
#define AILO_OPENAI_H
#include "ailo/client.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef enum ailo_record_protocol {
  AILO_RECORD_CHAT = 0,
  AILO_RECORD_RESPONSE,
  AILO_RECORD_CONVERSATION
} ailo_record_protocol;
typedef enum ailo_record_section {
  AILO_RECORD_OUTPUT = 0,
  AILO_RECORD_INPUT,
  AILO_RECORD_METADATA,
  AILO_RECORD_CONVERSATION_STATE,
  AILO_RECORD_CONVERSATION_ITEMS,
  AILO_RECORD_CHAT_MESSAGES,
  AILO_RECORD_RESPONSE_INPUT_ITEMS
} ailo_record_section;
/** Borrowed reservation arguments. The repository scopes every operation to
 * namespace_id and enforces authorization and the promised retention/quota.
 * expires_at=0 means retain until deletion, never a KV-cache eviction policy.
 */
typedef struct ailo_record_metadata {
  const char *namespace_id;
  const char *id;
  ailo_record_protocol protocol;
  ailo_u64 created_at;
  ailo_u64 expires_at;
  size_t max_bytes;
} ailo_record_metadata;
typedef enum ailo_conversation_action {
  AILO_CONVERSATION_CREATE = 0,
  AILO_CONVERSATION_UPDATE,
  AILO_CONVERSATION_DELETE,
  AILO_CONVERSATION_APPEND,
  AILO_CONVERSATION_DELETE_ITEM
} ailo_conversation_action;
/** Optimistic atomic mutation. revision=0 creates; other actions compare the
 * exact prior revision and hold the conversation until commit/abort. BUSY
 * rejects a conflicting writer before inference. response is optional and is
 * published in the SAME transaction. The provider owns conversation lifetime;
 * default Pouch expires after 90 days without a newly committed append. Reads,
 * metadata updates, empty appends and failed/aborted writes do not renew it.
 * input_ids are new explicit input IDs to admit before inference. */
typedef struct ailo_conversation_change {
  const char *namespace_id;
  const char *id;
  ailo_conversation_action action;
  ailo_u64 revision;
  size_t max_bytes;
  const ailo_record_metadata *response;
  const char *item_id;
  const char *const *input_ids;
  size_t input_count;
} ailo_conversation_change;
/** Query OUTPUT is an array of original wire items, ordered and scoped to this
 * namespace/conversation. Return at most limit+1 rows. Reconstruction also
 * uses a finite limit; zero requests the complete ascending history.
 * Deleting a conversation retains its item rows; queries may read those rows.
 * Reject expired parents before returning a handle. Admitted read/close handles
 * remain stable across expiry and cleanup. Preserve stored
 * field order: item type precedes encrypted_content for streaming projection.
 */
typedef struct ailo_conversation_query {
  const char *namespace_id;
  const char *id;
  const char *item_id;
  const char *after;
  size_t limit;
  ailo_bool descending;
  /** Internal context reconstruction selects stored canonical item views.
   * Generated compaction controls and unfinished calls have no canonical item.
   */
  ailo_bool canonical;
} ailo_conversation_query;
typedef struct ailo_record_filter {
  const char *key;
  size_t key_size;
  const char *value;
  size_t value_size;
} ailo_record_filter;
/** Stable cursor query. id=NULL selects stored Chat completions (OUTPUT);
 * otherwise section selects the parent's message/input-item array. Return an
 * OUTPUT array of at most limit+1 rows, with stable IDs, sorted by creation
 * time and a stable tie-breaker. Filter metadata pairs with AND semantics.
 * Apply namespace/authorization and exclude records expired at now. Preserve
 * stored item field order: type precedes encrypted_content. */
typedef struct ailo_record_query {
  const char *namespace_id;
  ailo_record_protocol protocol;
  ailo_record_section section;
  const char *id;
  const char *after;
  const char *model;
  const ailo_record_filter *metadata;
  size_t metadata_count;
  size_t limit;
  ailo_bool descending;
  ailo_u64 now;
} ailo_record_query;
/** Exclusive metadata edit. Return a stable pre-edit reader and unpublished
 * transaction together. Preserve untouched sections and the original expiry;
 * competing mutation/deletion must serialize or return BUSY. The reader
 * supports repeated reads, including after commit, until close. max_bytes
 * bounds the final record, including untouched sections. */
typedef struct ailo_record_edit {
  const char *namespace_id;
  ailo_record_protocol protocol;
  const char *id;
  size_t max_bytes;
  ailo_u64 now;
} ailo_record_edit;
/** Application-owned durable repository, not an evictable cache. Callbacks are
 * synchronous, must not throw/longjmp, and consume borrowed data before return.
 * reserve admits the full max_bytes and TTL BEFORE inference. It sets a unique
 * non-NULL transaction, including on failures requiring abort. write receives
 * incremental JSON in independent output/input/metadata sections. commit
 * atomically publishes all, retaining the transaction on failure; on success
 * it consumes it.
 * abort consumes unpublished state, must not fail, and tolerates NULL.
 * open returns NOT_FOUND for unavailable/unauthorized records and a non-NULL
 * stable snapshot handle on success; close consumes it, including after failed
 * reads. read forwards the original section bytes to the sink, honors
 * cancellation, and must never return success after a rejected sink call. The
 * eight record callbacks are required; the conversation pair is optional.
 * Resources live until client destroy; distinct clients may call the same
 * provider concurrently. */
typedef struct ailo_record_repository {
  void *user_data;
  ailo_status (*reserve)(void *, const ailo_record_metadata *, void **,
                         ailo_error *);
  ailo_status (*write)(void *, void *, ailo_record_section, const void *,
                       size_t, ailo_error *);
  ailo_status (*commit)(void *, void *, ailo_error *);
  void (*abort)(void *, void *);
  ailo_status (*open)(void *, const char *, ailo_record_protocol, const char *,
                      void **, ailo_u64 *, ailo_error *);
  ailo_status (*read)(void *, void *, ailo_record_section, ailo_output_sink,
                      void *, ailo_error *);
  void (*close)(void *, void *);
  ailo_status (*erase)(void *, const char *, ailo_record_protocol, const char *,
                       ailo_error *);
  /** Optional pair enabling conversations. amend owns a transaction using
   * write/commit/abort. STATE replaces private context; ITEMS appends item
   * rows. Each row is {id,wire,canonical}; generated compaction control rows
   * have canonical=null and canonical queries skip them. IDs are namespace-wide
   * unique; item queries must also verify parent ID.
   * Without response, OUTPUT replaces the conversation object. Keep
   * deleted roots as minimal tombstones (private deleted flag); never erase
   * item rows as a side effect. query owns a reader using read/close. All
   * revisions and item IDs must be checked atomically, including cross-client
   * callers. */
  ailo_status (*amend)(void *, const ailo_conversation_change *, void **,
                       ailo_error *);
  ailo_status (*query)(void *, const ailo_conversation_query *, void **,
                       ailo_error *);
  /** Optional stored-list and metadata-update capabilities, independent of
   * each other and of the conversation pair. scan uses read(OUTPUT)/close;
   * expiry=0 for collection queries, parent expiry for message/input pages.
   * edit uses write/commit/abort plus read/close, returning both handles even
   * on an error requiring cleanup. Commit updates metadata indexes atomically.
   */
  ailo_status (*scan)(void *, const ailo_record_query *, void **, ailo_u64 *,
                      ailo_error *);
  ailo_status (*edit)(void *, const ailo_record_edit *, void **, void **,
                      ailo_u64 *, ailo_error *);
} ailo_record_repository;

typedef struct ailo_openai_config {
  const char *namespace_id;
  const ailo_record_repository *repository;
  ailo_bool zero_data_retention;
  /** Chat requires explicit store=true by default. Nonzero enables default
   * storage. Explicit request store overrides defaults, except under ZDR. */
  ailo_bool chat_store_by_default;
  /** Zero selects 30 days; smaller nonzero values are invalid. */
  ailo_u64 response_retention_seconds;
  /** Zero selects 30 days from creation. Nonzero selects a finite local TTL;
   * reads and metadata updates do not extend the deadline. */
  ailo_u64 chat_retention_seconds;
  /** Zero selects 32 MiB. Charged output/probability memory, not model/KV RAM.
   * Unstored Chat streaming retains only bounded pending token metadata. */
  size_t max_output_memory_bytes;
  /** Zero selects 64 MiB across all serialized repository sections. */
  size_t max_record_bytes;
  /** Trusted standalone/automatic compaction policy; copied at construction.
   * NULL selects the native defaults. No extra wire request controls. */
  const struct ailo_compaction_policy *compaction;
  /** Path of the Pouch store file. NULL selects $XDG_STATE_HOME/ailo, falling
   * back to $HOME/.local/state/ailo. Opened lazily on the first storage
   * operation. Ignored when repository supplies an application-owned provider.
   */
  const char *state_path;
  /** Default Pouch encryption key file. NULL selects
   * $XDG_CONFIG_HOME/ailo/pouch.key, falling back to
   * $HOME/.config/ailo/pouch.key. A new store generates this mode-0600 file.
   * Existing stores require their original key. Both paths must be absolute
   * and the key must be outside the store root.
   * The constructor copies both paths. */
  const char *encryption_key_file;
} ailo_openai_config;

typedef struct ailo_api_info {
  int http_status;
  const char *content_type;
  /** Positive bytes have reached the sink; errors afterwards require the
   * embedding transport to close an already-started response. */
  ailo_bool started;
  ailo_bool stored;
  char id[64];
  ailo_run_info run;
  /** Static method list for the embedding transport's Allow header on 405.
   * NULL on other outcomes. No HTTP headers are written by the library. */
  const char *allow;
} ailo_api_info;

ailo_openai_config ailo_openai_default_config(void);
/** Transport-neutral routing over this receiver's served model and existing
 * OpenAI operations. target is an origin-form /v1/path?query, at most 16 KiB.
 * Method/path strings and body are borrowed for the synchronous call. Query
 * strings use percent encoding and bracketed metadata/include arrays; unknown
 * or duplicate scalar parameters fail before output. GET/DELETE accept no
 * body. Preflight errors emit no bytes; use status/error to build the HTTP
 * error response. The embedding server owns authentication and HTTP framing.
 * Model discovery does not load weights or acquire publisher metadata. */
ailo_status ailo_client_handle(ailo_client *, const char *, const char *,
                               const void *, size_t, ailo_output_sink, void *,
                               ailo_api_info *, ailo_error *);
/** JSON input is borrowed for the synchronous call; output is direct JSON or
 * SSE according to stream. No sockets/HTTP runtime. out_info is cleared on
 * entry, provides status/usage on failure. Preflight errors emit no bytes.
 * Sink returns positive to accept ALL bytes, zero to cancel, negative to fail.
 * Streaming never waits for the reply to finish, including store=true. */
ailo_status ailo_client_chat_completions(ailo_client *, const void *, size_t,
                                         ailo_output_sink, void *,
                                         ailo_api_info *, ailo_error *);
/** Repository reads/deletion use only the configured trusted namespace.
 * Input=true retrieves the stored input-message array instead of completion.
 * Missing, unauthorized or expired records return NOT_FOUND/HTTP 404. */
ailo_status ailo_client_chat_retrieve(ailo_client *, const char *, ailo_bool,
                                      ailo_output_sink, void *, ailo_api_info *,
                                      ailo_error *);
ailo_status ailo_client_chat_delete(ailo_client *, const char *,
                                    ailo_output_sink, void *, ailo_api_info *,
                                    ailo_error *);
ailo_status ailo_client_chat_list(ailo_client *, const void *, size_t,
                                  ailo_output_sink, void *, ailo_api_info *,
                                  ailo_error *);
ailo_status ailo_client_chat_update(ailo_client *, const char *, const void *,
                                    size_t, ailo_output_sink, void *,
                                    ailo_api_info *, ailo_error *);
ailo_status ailo_client_chat_messages_list(ailo_client *, const char *,
                                           const void *, size_t,
                                           ailo_output_sink, void *,
                                           ailo_api_info *, ailo_error *);
/** Responses output is explicitly retained within max_output_memory_bytes for
 * full done/terminal repeats; every available delta is still sent immediately.
 * Stored records default to at least 30 days. previous_response_id reads the
 * trusted repository and does not inherit prior top-level instructions. */
ailo_status ailo_client_responses(ailo_client *, const void *, size_t,
                                  ailo_output_sink, void *, ailo_api_info *,
                                  ailo_error *);
ailo_status ailo_client_response_retrieve(ailo_client *, const char *,
                                          ailo_output_sink, void *,
                                          ailo_api_info *, ailo_error *);
ailo_status ailo_client_response_delete(ailo_client *, const char *,
                                        ailo_output_sink, void *,
                                        ailo_api_info *, ailo_error *);
ailo_status ailo_client_response_input_items_list(ailo_client *, const char *,
                                                  const void *, size_t,
                                                  ailo_output_sink, void *,
                                                  ailo_api_info *,
                                                  ailo_error *);
/** Stateless standalone Responses compaction. Writes the canonical next window
 * as response.compaction JSON; performs no response-record storage. */
ailo_status ailo_client_response_compact(ailo_client *, const void *, size_t,
                                         ailo_output_sink, void *,
                                         ailo_api_info *, ailo_error *);
ailo_status ailo_client_conversation_create(ailo_client *, const void *, size_t,
                                            ailo_output_sink, void *,
                                            ailo_api_info *, ailo_error *);
ailo_status ailo_client_conversation_retrieve(ailo_client *, const char *,
                                              ailo_output_sink, void *,
                                              ailo_api_info *, ailo_error *);
ailo_status ailo_client_conversation_update(ailo_client *, const char *,
                                            const void *, size_t,
                                            ailo_output_sink, void *,
                                            ailo_api_info *, ailo_error *);
ailo_status ailo_client_conversation_delete(ailo_client *, const char *,
                                            ailo_output_sink, void *,
                                            ailo_api_info *, ailo_error *);
ailo_status ailo_client_conversation_items_create(ailo_client *, const char *,
                                                  const void *, size_t,
                                                  ailo_output_sink, void *,
                                                  ailo_api_info *,
                                                  ailo_error *);
ailo_status ailo_client_conversation_item_retrieve(ailo_client *, const char *,
                                                   const char *, const void *,
                                                   size_t, ailo_output_sink,
                                                   void *, ailo_api_info *,
                                                   ailo_error *);
ailo_status ailo_client_conversation_item_delete(ailo_client *, const char *,
                                                 const char *, ailo_output_sink,
                                                 void *, ailo_api_info *,
                                                 ailo_error *);
ailo_status ailo_client_conversation_items_list(ailo_client *, const char *,
                                                const void *, size_t,
                                                ailo_output_sink, void *,
                                                ailo_api_info *, ailo_error *);
#ifdef __cplusplus
}
#endif
#endif
