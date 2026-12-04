# OpenAI adapter operations

`ailo/openai.h` exposes Chat Completions and Responses over the existing receiver,
without an HTTP server. `client->chat_completions` and
`ailo_client_chat_completions` accept request JSON, a synchronous byte sink and
caller-owned `ailo_api_info`. The
request mapper supports the qualified text, function, schema, sampling and
reasoning controls in [the receiver contract](client.md). Unavailable controls
fail explicitly. The transport-neutral dispatcher routes the implemented model,
Chat, Responses and conversation operations, including stored queries and
metadata updates. An embedding server supplies the HTTP transport.

Chat accepts integer seeds from 0 through 4294967294. Omit `seed` to sample
with a random seed.

Matched multimodal receivers accept Chat user `image_url` and `input_audio`
parts, and Responses `input_image` parts, while generating ordinary text deltas.
The [image/audio contract](multimodal.md) specifies formats, bounded decoding,
application-owned URL/file-ID resolution and encrypted retained-media replay.

The strict C89 [serving handler](serving.md) wraps this dispatcher with typed
response headers, OpenAI-shaped preflight errors, immediate byte forwarding and
explicit finish/abort callbacks. It adds no listener or inference path.

```c
/* After constructing client; sink consumes every byte before returning. */
ailo_api_info result;
ailo_error error;
const char *json =
    "{\"model\":\"local-model\",\"messages\":[{\"role\":\"user\","
    "\"content\":\"Hello\"}],\"store\":false,\"stream\":true}";
ailo_status status = client->chat_completions(
    client, json, strlen(json), sink, user_data, &result, &error);
```

`stream=true` writes JSON/SSE directly through lonejson: role chunks, immediate
content/function deltas, probability chunks, finish chunks, optional final usage
and `data: [DONE]`. Every frame shares the completion ID, model and creation
time. Each supplied byte range is borrowed only until the sink returns; positive
accepts all bytes, zero cancels, negative fails. No complete SSE frame or reply
is collected for unstored streaming. Native item boundaries and raw reasoning
do not become invented Chat fields. Reasoning usage still counts toward total
completion tokens.

`stream=false` explicitly retains a bounded typed result and writes one
`chat.completion` JSON object after generation. Stored requests retain that same
typed output while forwarding deltas immediately. No second serialized reply
buffer is created. The default charged output/probability memory limit is 32 MiB;
configure `max_output_memory_bytes` through `config.openai`. The charge includes
payload and entry metadata; allocator capacity, temporary single-token Unicode
conversion, the native sampler's one-token alternatives and model/context/cache
allocations are separate. Native
sampled-output limits also apply. A JSON document/frame has a 64 MiB writer
limit; stored sections additionally share the configured record byte limit.

Logprobs use the receiver's raw-byte provenance and classification watermarks.
Content deltas are forwarded first; a probability-only chunk may follow once a
token's visible bytes are classified. The chosen entry contains its projection
into visible content and the original sampled-token probability, not a
fabricated probability from retokenizing the reply. Chosen tokens outside the
native top twenty use the documented -9999 sentinel even when fewer alternatives
are requested. Hidden reasoning, framing,
function syntax and stop bytes are excluded from chosen content entries. Top
alternatives retain the sampled vocabulary bytes. Incomplete UTF-8 token pieces
have a replacement-character display label and exact `bytes` arrays. Very low
probabilities also use the API's -9999 floor. Only unsettled token metadata is kept
for unstored streaming, within the same memory quota.

Stream obfuscation defaults on. Random characters in the `obfuscation` field
pad JSON frame lengths to 256-byte multiples. `include_obfuscation=false`
disables this. This is the local padding algorithm; OpenAI does not publish an
exact padding algorithm or packetization guarantee. `include_usage=true` emits
null usage on ordinary chunks and a final usage chunk with empty choices.

Preflight failures emit no bytes. `http_status`, `content_type`, `started` and
actual native usage are available in `ailo_api_info`; the library returns an
`ailo_status` and diagnostic. The embedding handler builds its error response
before output starts, or closes an already-started response on failure. A
failed/cancelled stream has no successful terminal finish or `[DONE]`. Reentry
and overlapping operations use the client's ordinary busy contract.

## Transport-neutral handler

`client->handle` / `ailo_client_handle` accepts an uppercase method, origin-form
target (`/v1/path?query`), borrowed JSON bytes, sink and `ailo_api_info`. It routes
one configured receiver/model. A server serving several models selects the
receiver and aggregates its model catalog at its own boundary. No listener,
authentication, TLS, HTTP framing, CORS or connection management is introduced.
The same adapter methods own retention, repository admission and immediate
delta delivery. The dispatcher adds no output buffer or second evaluation path.

| Target | Methods |
| --- | --- |
| `/v1/models`, `/v1/models/{model}` | GET |
| `/v1/chat/completions` | GET list, POST generate |
| `/v1/chat/completions/{id}` | GET retrieve, POST metadata update, DELETE |
| `/v1/chat/completions/{id}/messages` | GET |
| `/v1/responses` | POST |
| `/v1/responses/compact` | POST |
| `/v1/responses/{id}` | GET, DELETE |
| `/v1/responses/{id}/input_items` | GET |
| `/v1/conversations` | POST |
| `/v1/conversations/{id}` | GET, POST metadata update, DELETE |
| `/v1/conversations/{id}/items` | GET list, POST append |
| `/v1/conversations/{id}/items/{item}` | GET, DELETE |

Model discovery returns this receiver's configured served ID without loading
weights, reading its card or downloading metadata. The model shape follows
[the official Models reference](https://developers.openai.com/api/reference/resources/models/methods/list).
`created=0` represents an unknown model creation time; `owned_by="local"` is the
local serving label, not a claim about training authorship or weight licensing.
Use the separate model card for verified artifact facts and publisher claims.

Targets are limited to 16 KiB and JSON bodies to 8 MiB. Path components are
percent-decoded separately, so a slash inside an encoded model ID remains part
of that ID. Literal `+` is preserved in paths; query form encoding maps `+` to
space and `%2B` to a literal plus. Invalid percent encoding, UTF-8 or control
characters fail before output. Methods are case sensitive; trailing/double
slashes are not normalized into alternative routes.

Stored Chat list accepts `after`, `limit`, `order`, `model` and
`metadata[key]=value`, following the [official query contract](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/list).
Chat messages accepts `after`, `limit`, `order`. Response input pages and
conversation item pages additionally accept repeated `include[]=value`;
single conversation-item retrieval accepts `include[]` alone. Existing adapter
validation enforces values and capabilities. Duplicate scalar/metadata filters,
unknown queries and unavailable options fail explicitly. GET and DELETE accept
no body; an absent POST body becomes `{}` and the owning adapter validates its
required fields. Retained-response retrieval currently accepts no query options;
background retrieval/resumption is not implemented.

Unknown routes return NOT_FOUND/404. Unsupported methods on known routes return
UNSUPPORTED/405, with `info.allow` pointing to a static method list for the
server's `Allow` header. Other preflight failures retain ordinary adapter status
mapping and emit no bytes. The embedding server builds its HTTP error response;
once `info.started` is true, it owns closing a failed response. Sink cancellation,
callback errors and receiver busy/lifetime rules are unchanged.
Cancellation admitted during route validation carries into the owning adapter;
its callbacks still reject same-client reentry as busy.

Lua uses `client:handle(method, target, json_or_nil, sink)` and returns the same
API information/error table as direct adapter calls, including `allow` on 405.
The binding passes bytes and callback failures through the shared C ABI.

## Retained records

The Responses parser recognizes the Codex CLI `client_metadata` telemetry
extension as a flat map of at most 16 UTF-8 string entries (keys at most 128
bytes, values at most 4096 bytes). These untrusted hints do not enter the model
prompt, retained application metadata or trusted namespace. This is a named
client extension, not a claim that it is part of the public OpenAI wire schema.
Unknown request fields still fail explicitly.

Set `config.openai` to an `ailo_openai_config`. Strings and the repository method
table are copied; callback user resources remain borrowed until client destroy.
A configured repository needs every transaction/read/delete method and a trusted
`namespace_id`. Request `user`, `metadata` and `safety_identifier` never authorize
record access. Separate clients may call a shared provider concurrently; the
provider owns durable storage, authorization, atomic publication and expiry
cleanup. These are records, not evictable KV entries. Omitting `repository`
selects the built-in encrypted Pouch store and defaults the trusted namespace to
`default`. Its paths, key ownership and concurrency are documented in
[persistence](persistence.md).

Chat storage is opt-in: omitted/null `store` defaults to false, and explicit
`store=true` retains the completion. The trusted `chat_store_by_default` option
can enable default storage; explicit request `store` overrides that setting,
except when trusted ZDR policy forces false. The default repository opens lazily
when a storage-dependent operation first needs it. Ordinary Chat requests send
their conversation history each turn and need no retained completion.

Stored Chat completions expire 30 days after creation by default, including
explicit `store=true` requests. `chat_retention_seconds=0` selects that default;
a nonzero value selects a finite local TTL. Reads, continuation activity and
metadata edits do not renew the original deadline. Expired records return 404
and are excluded from lists; Pouch removes expired records in maintenance.
Responses' configured TTL is validated to at least 30 days and applied to each
stored response. The [retention contract](inference-backend.md) records the
official source and the distinction from conversation-item lifetime.

The repository first reserves the entire `max_record_bytes` allowance and
retention deadline. The default is 64 MiB across all sections. Each transaction
receives independent incremental JSON sections:

- `AILO_RECORD_INPUT`: normalized input-message array, including function history.
- `AILO_RECORD_OUTPUT`: complete `chat.completion` object, not SSE frames.
- `AILO_RECORD_METADATA`: request metadata object, separate from the wire result.
- `AILO_RECORD_CHAT_MESSAGES`: normalized input messages with stable message IDs
  and the stored-message content shape, for cursor queries.

Failure while reserving, writing, generating or forwarding pre-terminal output
aborts unpublished state. A successful commit atomically publishes all sections
before finish/usage/`[DONE]` or buffered output is sent. If the transport fails
after this commit, `info.stored` remains true: a completed durable record is not
undone by a later disconnect. Providers must not evict records before their
deadline; a zero deadline means explicit deletion. Reserve failures returning a
transaction still receive abort. Commit failure retains ownership for abort.

`chat_retrieve(client, id, input, sink, user, info, error)` reads the completion
or its normalized input array directly through the provider's sink, without
collecting the stored JSON. The library rejects expired records before sending
bytes, closes read handles on every path, and enforces its read byte limit.
Missing/unauthorized/expired records return `AILO_NOT_FOUND` and HTTP 404.
`chat_delete` emits the documented deletion object after the provider deletes
the record. The in-process handler routes these operations; an HTTP listener
remains the embedding application's responsibility. Paginated operations below
use separate query primitives.

## Stored lists, input pages and metadata updates

`chat_list(query_json, ...)`, `chat_messages_list(id, query_json, ...)` and
`response_input_items_list(id, query_json, ...)` return `object:list`, incremental
data items, first/last IDs and `has_more`. Queries accept `after`, `limit`
(1..100, default 20) and `order`; Chat defaults to ascending order, Responses
input items to descending order. Chat completion lists also accept `model` and
an AND filter of metadata key/value pairs. Responses input pages accept the same
supported reasoning/logprob `include` values as conversation item queries.
Unavailable include fields are rejected. These follow the official
[Chat list](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/list),
[stored messages](https://developers.openai.com/api/reference/resources/chat/subresources/completions/subresources/messages/methods/list)
and [Responses input items](https://developers.openai.com/api/reference/resources/responses/subresources/input_items/methods/list)
contracts. The local Chat page limit is bounded even where the reference does
not state a numeric maximum.

Stored Responses now also write `AILO_RECORD_RESPONSE_INPUT_ITEMS`, a normalized
array of input items for that request, including resolved previous/conversation
context. Top-level instructions remain a separate Response field. The index
precedes automatic compaction and
does not contain that request's generated output. New input IDs are assigned
before inference for the stored index; they do not mutate authenticated native
inference state. Explicit input IDs are preserved. Original structured new-input
diagnostics are preserved; easy messages and inherited context use canonical
item views. This is separate from the private compactable inference checkpoint.
Compaction replay accepts storage-assigned IDs on previously anonymous items;
original explicit IDs and all authenticated content remain bound and are checked.
Chat message IDs are stable completion-ID/index pairs. Supported text parts are
joined incrementally into stored-message content; native function history keeps
its call/result associations. Deleting or expiring the parent removes its pages.

Configure optional repository `scan(query, &reader, &expiry)`. The borrowed query
contains namespace, protocol, section, optional parent ID/cursor/model, metadata
pairs, order, limit and the current Unix time. It returns a stable OUTPUT array
with at most `limit+1` rows, using ordinary `read`/`close`. The provider checks
authorization, parent existence and expiry, filters expired records, and sorts
records by creation time with a stable tie-breaker. Collection expiry is zero;
child pages report the parent's original expiry. Item/record bodies, including
strings, pass incrementally through the existing lonejson projection; libailo
does not collect a complete page or item. Cursor admission and query indexes
belong to the provider. `stored_record_queries` reports configured support.
Input item serialization places type before encrypted content; providers must
preserve that stored order. This lets projection omit optional reasoning tokens
without buffering them. Required compaction tokens are always preserved.

`chat_update(id, json, ...)` accepts required nullable `metadata` only, following
the official [update contract](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/update).
The map replaces prior metadata; null clears it. Generation parameters, input,
output choices and the original expiry are preserved. Configure optional
repository `edit(change, &transaction, &reader, &expiry)`. It exclusively admits
the existing record and returns an unpublished transaction plus a stable
pre-edit reader. Untouched sections are preserved. The byte allowance covers
the final record, including untouched sections; the provider enforces admission.
Competing mutation/deletion must serialize or return BUSY.

The library incrementally copies OUTPUT, replacing only top-level metadata,
writes METADATA and commits both atomically with provider indexes. Failed
read/write/commit aborts without emitting success bytes. After commit it reads
the same snapshot again, applying the same patch directly to the output sink.
The reader must support repeated reads through commit until close; the complete
completion is never buffered. A post-commit sink failure leaves `info.stored`
true. Expiry is not renewed by editing or listing. `scan` and `edit` are
independent optional callbacks; `stored_chat_metadata_update` reports the latter.

## Responses

`client->responses` / `ailo_client_responses` accepts the same raw request/sink/
info arguments as Chat. It uses the existing in-process inference producer.
Text, schemas, function tools, qualified reasoning text and logprobs follow the
request mapper's supported controls. A stream sends named SSE lifecycle,
content, reasoning and argument events with monotonic `sequence_number`, stable
item/call IDs and zero-based output/content indices. There is no Chat `[DONE]`
marker. The terminal event is `response.completed` or `response.incomplete`
with `max_output_tokens` details when the native output limit is reached.
An earlier completed function call may coexist with a later incomplete message.
For functions, the added-item event waits only for the bounded name and
precedes the first argument delta. Truncated calls end with an incomplete
output item. Only a completed call emits `response.function_call_arguments.done`.
Arguments do not wait for the function or response to complete.

The [official streaming contract](https://developers.openai.com/api/reference/resources/responses/streaming-events)
repeats finalized text/arguments/items and the full terminal response. Responses
therefore explicitly collects typed output within `max_output_memory_bytes`,
including when `store=false`, while delivering each delta immediately. It does
not spool output or build a complete JSON/SSE buffer. Each wire frame and stored
section is written directly through lonejson. Logprob metadata follows raw byte
provenance: visible text is immediate, with a separate empty text delta when
its probability becomes settled. Hidden framing/reasoning tokens do not become
answer probabilities. Split UTF-8 vocabulary pieces use replacement display
labels and retain their exact byte arrays. Finalized parts include their
collected logprobs and alternatives.

Stored Responses default to true unless ZDR overrides storage. The repository
reserves the full quota before model loading/inference, then atomically publishes
input lineage, output and user metadata. Successful done/terminal events follow
commit. Output failure before publication aborts the transaction; disconnect
after commit leaves `info.stored=true`. Without storage, completed item events
are sent when their metadata settles. An inference/quota/repository failure
after complete SSE frames can emit `response.failed`; a rejected sink or partial
frame requires the transport to close. Neither failure path emits successful
terminal completion. Buffered `stream=false` returns a JSON response using the
same explicitly retained typed output.

`response_retrieve(id, ...)` streams the stored Response object directly from the
repository; `response_delete(id, ...)` emits `response.deleted` after deletion.
Both use `AILO_RECORD_RESPONSE` and the trusted namespace, with expiry checked
before bytes are sent. Chat records are a separate protocol domain.

`previous_response_id` resolves canonical stored input and output, checks model/tokenizer/
template identity, and prepends the accumulated typed lineage to new input.
Prior top-level `instructions` are excluded; current instructions affect only
the current request. Each child stores its accumulated lineage independently,
so deleting/expiring a parent does not break an already-created child. Combined
retained input and output are limited to 4096 items and 4096 content parts.
The serialized checkpoint and owned lineage each have a 64 MiB ceiling, and
the configured repository byte limit can be smaller. A Responses turn that
exceeds these bounds fails before commit. The private input section
is an envelope with `ailo_model_identity`, `input` and diagnostic-free canonical
`output` arrays; it is not an
input-items page index. Output logprobs are validated as diagnostic
metadata on replay and are not rendered into the model prompt or copied into
canonical descendant input. Chaining reads this private section alone, so large
wire logprob diagnostics do not consume the lineage input budget. Each original
stored output retains its logprobs.

Standalone compaction and canonical-window replay are implemented below.
Stored input-item pagination is implemented above; HTTP routes remain a separate
embedding integration. Capability
fields distinguish implemented Responses operations, configured record storage,
and configured conversation support.

## Conversations

The receiver exposes conversation create/retrieve/update/delete and item
create/retrieve/delete/list, through the corresponding
`ailo_client_conversation_*` free functions and receiver methods in
[`ailo/openai.h`](../include/ailo/openai.h). Create/update/item-create accept raw
JSON bodies; item retrieval/list accept an optional raw JSON query object.
No HTTP listener is introduced. Operations return the same `ailo_api_info` and
byte-sink/error contract as the other adapters.

This follows the official [conversation state guide](https://developers.openai.com/api/docs/guides/conversation-state)
and [Conversations reference](https://developers.openai.com/api/reference/resources/conversations).
Default Pouch expires conversations and their item archives after 90 days of
inactivity, renewed only by a newly committed nonempty append. Reads, metadata
edits, item deletions, empty appends and failed/aborted writes do not renew it.
Expired parents reject retrieval, item queries and mutations with HTTP 404;
cleanup removes the conversation, its item archive and its deletion markers.
An already-open snapshot remains readable through cleanup. Explicit deletion
retains the surviving item archive without automatic expiry. Custom repositories
own their lifetime policy; response-record expiry is independent. See
[persistence](persistence.md) for cleanup and existing-deadline semantics.

The Responses create operation accepts a conversation ID string or
`{ "id": "conv_..." }`, prepends its saved
context, and appends new input/output items on success, including `store=false`
and trusted ZDR. The response record, if requested, retains its separate lifetime.
`previous_response_id` and `conversation` are mutually exclusive. Per-request
top-level instructions are not inherited; explicit system/developer items are.

Create and item-create accept at most 20 items. IDs omitted on input are assigned
before admission; duplicate input IDs are rejected. Easy messages are normalized
to item objects with IDs, type, status and content arrays. Supplied wire diagnostics
are preserved for item retrieval while canonical model input omits diagnostics.
Each replayable item can contain up to 4 MiB of text and function arguments.
Updates replace the metadata map; null clears it. Query options are `after`,
`limit` (1..100, default 20), `order` (`asc`/`desc`, default `desc`) and `include`
(`reasoning.encrypted_content`, `message.output_text.logprobs`). Pages return
`object:list`, data, first/last IDs and `has_more`. Item bodies and string values
pass incrementally from provider to sink; no complete item or page is assembled
by libailo.

Deleting a [conversation](https://developers.openai.com/api/reference/resources/conversations/methods/delete)
does not delete its item rows. The root becomes unavailable to retrieval,
updates and new responses. A minimal tombstone clears root metadata/context and
preserves the parent identity needed to retrieve or explicitly delete surviving
items. Empty appends preserve a valid inference checkpoint. Ordinary items
extend a compacted checkpoint up to its replay limit. An append beyond that limit
or a canonical item deletion invalidates the checkpoint, so the next response
reconstructs context from the remaining canonical item rows. Original
history survives automatic compaction. Generated compaction control items are omitted
from reconstruction so deleted history cannot reappear through an old checkpoint.
An imported opaque window still obeys its authentication and binding constraints.
Append a complete standalone window only when the conversation has no archived
replayable input. An imported automatic window becomes the active checkpoint
while earlier rows remain readable in the archive. A Responses request that
posts an automatic replacement lists its new input in the response's input
items. Earlier archive rows remain available through the conversation listing.
The encrypted conversation state remembers deleted item IDs while an imported
window remains in the archive. A new item can reuse a deleted item's ID. Replay
tracks the deleted versions by fingerprint, so deleting the new item also
preserves the earlier deletion. Replay skips those items and any archived tool
result whose call was removed from the window or its suffix. If the record
budget fills, deletion can reclaim markers that no surviving authenticated
automatic window references. A standalone window or an opaque semantic summary
can require keeping those markers. An item with the same ID and a different
fingerprint remains in a replacement window. An
automatic replacement that reuses a deleted ID is rejected if the deleted item
has no comparable fingerprint. Replay drops older summaries that may contain
deleted text. The response input page for that reconstruction retains the
opaque checkpoint and omits the same archived tool results as inference.
Standalone archive replay verifies the surviving bound items in order and carries
their assigned archive IDs into resealed checkpoints. An identical item that
reuses a deleted anonymous item's archive ID remains in the suffix. Ordinary
archive replay also skips results whose calls were deleted. Deleting a result
suppresses its completed call in its original window and in checkpoints that
copied the pair. Deleting a replacement checkpoint
suppresses results that depended on it, even when an older call reused the same
call ID. After the last imported checkpoint is deleted, call IDs whose archived
calls are gone are available for reuse. A new
summary built from the remaining history replays normally. Surviving rows
remain available through the conversation item API. Deleting a wire-only row
preserves existing replay summaries. Automatic replacements count only their
effective window and suffix against the replay budget.

The bounded inference checkpoint is distinct from the full durable item archive.
Context decoding uses the same 64 MiB and 4096 item and part limits as retained
Responses. Reconstruction can read rows from multiple transactions up to those
limits. Oversized reconstruction fails explicitly. It does not evict or
silently truncate stored items. A changed model/template can rebuild ordinary
canonical history instead of trying to open an incompatible compacted checkpoint.
Conversation reasoning/compaction requires configured stable keys with no expiry,
so persisted replay state does not expire before its conversation.

Configure the optional `amend` and `query` callback pair on the existing record
repository. Both are required to enable conversations. `conversation_api`
advertises implementation; `response_conversations` reports the configured pair.
Existing record-only providers need not implement it. All operations use the
trusted client namespace, not a request metadata/user field.

`amend(change)` admits the whole operation before inference. The change contains
namespace, conversation ID, action, prior revision, byte allowance, new input IDs,
optional item ID and optional response-record metadata. It atomically compares
the revision, checks IDs and holds the conversation until commit/abort; conflicts
return `AILO_BUSY` before inference. `open` readers must be stable snapshots across
all section reads. A response plus its conversation mutation commits atomically,
before successful done/terminal events. Cancellation or failed publication aborts
both. A disconnect after commit does not undo durable state.

Transactions write ordinary response sections when response storage is requested.
`AILO_RECORD_CONVERSATION_STATE` replaces the private context checkpoint/revision.
`AILO_RECORD_CONVERSATION_ITEMS` appends rows shaped `{id,wire,canonical}`: the
original wire item plus its durable native view. Generated compaction control
rows have null canonical views. Without a response record, ordinary OUTPUT writes
the conversation object; an omitted OUTPUT preserves the existing object.
Providers treat checkpoints as opaque library state and maintain revision/ID
constraints, durability, authorization, quota admission and atomic publication.

`query(query)` opens a stable reader of an item array scoped to namespace and
parent conversation, optionally one item or a cursor page. It uses ordinary
`read(OUTPUT, emit)` and `close`. Return at most `limit+1` rows so libailo can compute
`has_more`; internal limit zero requests ascending canonical history, excluding
null canonical rows. Item IDs are namespace-wide unique and parent association
must also be checked. Providers must reject expired parents before opening the
reader and keep admitted snapshots stable through cleanup. The provider
preserves the stored field order, with `type` before `encrypted_content`
as documented by `ailo_conversation_query` in `include/ailo/openai.h`. The
item filter uses that order to stream encrypted content according to the item
type. The per-transaction byte allowance covers all sections together. The
provider sets total archive capacity through its admission policy. The built-in
provider creates its configured state root and encryption key on first use.
A custom provider retains its own construction policy.

## Standalone Responses compaction

`client->response_compact` / `ailo_client_response_compact` accepts request JSON,
byte sink and `ailo_api_info`, following the official
[`/responses/compact` contract](https://developers.openai.com/api/reference/resources/responses/methods/compact).
Its required `model` selects the served model (null selects the configured
default). Supported fields are `input`, `instructions`, `previous_response_id`,
`prompt_cache_key`, `prompt_cache_retention` and `service_tier`. Generation/store/
stream controls belong to Responses create and are rejected here.

The operation returns `response.compaction` with ID, creation time, canonical
output items and actual model-pass usage. It reserves no response record and
creates no retrievable record, including when the client's normal create policy
defaults to storage. An explicit prior response still uses the trusted repository
for its input. Input must fit the model context before summary generation.

Set the trusted `openai.compaction` policy to choose the native target, recent
turns, output/summary reserves and summary byte limit; the constructor copies it.
Omission uses the native defaults. `instructions` reaches the summary model as a
separate developer message, alongside the fixed provenance/schema task. It does
not become inherited instructions in the returned window. Canonical system and
developer input messages remain protected in that window. A short window can
return unchanged items with zero model-pass usage. Impossible reduction, summary
failure, quota exhaustion and cancellation return explicit errors.

The model's bounded summary and authenticated state are materialized during
compaction; ordinary generation still forwards each available delta immediately.
The compact result uses the endpoint's synchronous JSON shape and is written
directly to the byte sink after validation, without a complete serialized-result
buffer or a temporary-file spool.

Pass the entire returned output array into the next Responses request, then append
new items. Retained items, their order and the compaction item are authenticated;
pruning or substituting them fails before generation. Per-request `instructions`
may change independently. The adapter authenticates the native window, adjusts
its instruction prefix/provenance indices and reseals it without exposing the
summary. Native C89 continuation tokens and Responses window envelopes have
different protocol purposes; use each with its corresponding receiver operation.
OpenAI-issued opaque items are not local libailo items.

Responses envelopes use a separate HKDF-SHA256-derived AES-256-GCM key and random
96-bit nonces. Authentication binds the header, item ID, model/template identity
and trusted API namespace, in addition to the compactor's key domain. The inner
native token authenticates retained roles/content and the semantic summary.
Decryption authenticates before parsing. Derived keys and envelope plaintext
buffers are cleansed; key rotation uses the configured old-key ring. Decoded
envelopes share the compactor's byte limit (default 1 MiB, at most 4 MiB), and
canonical output obeys the API memory quota.

Stateless replay can use the client's ephemeral keys or explicitly configured
stable keys. Reconstruction/restart replay needs compatible configured keys,
namespace and model/template. Compactor TTL applies to these envelopes; reads do
not extend an expired item. Stored compacted Responses require stable keys and
either no compactor expiry or a TTL at least as long as response retention.
Publication reseals the state, covering the record's full promised lifetime.
The application retains those keys
for as long as records remain usable; no plaintext key file is created.

## Automatic Responses compaction

Responses create also accepts a final
`{"type":"compaction_trigger","id":"optional"}` input item (the ID may be
omitted or null), as defined by the current
[Responses input schema](https://developers.openai.com/api/reference/resources/responses/methods/create).
This performs compaction immediately and returns a normal Response containing
only an opaque compaction output item. No ordinary answer or tool call is
generated. `stream=true` delivers the existing created/in-progress, compaction
item and completed events; buffered requests use the ordinary Response shape.
The trusted compaction policy still bounds summary work and protected history.
An already-small window returns an authenticated full-window checkpoint without
a summary pass. Replay the output array with new input, or chain a stored result
with `previous_response_id`. Both survive receiver reconstruction with compatible
keys. Prior top-level instructions remain per-request. Stored input-item pages
include the trigger; inference lineage excludes this consumed control item.
The same admission, stable-key/retention, quota, cancellation and atomic-publication
rules apply. `response_compaction_trigger` advertises this capability. A trigger
must be last and contain only its type and optional ID; other input item kinds
and unsupported protocol extensions retain their explicit rejection behavior.

Responses create accepts `context_management: [{"type":"compaction",
"compact_threshold":N}]`, following the official
[compaction guide](https://developers.openai.com/api/docs/guides/compaction).
The trigger counts the rendered input and unfinished native output. Omitting
`compact_threshold` or setting it to null selects the context size minus the
trusted output reserve. A configured
target must be below that trigger; an omitted target selects 75% of the explicit
trigger. The native policy otherwise supplies the target, recent turns, summary
context, token/byte bounds and output reserve. Each request has at most four
compaction passes. Impossible reductions and exhausted bounds fail explicitly.

Preflight and in-flight compaction use the same separate summary context and
native context rebuild as ordinary receiver generation. The active message,
function arguments, reasoning parser, sampler, IDs and token provenance continue
across the rebuild. Available text/reasoning/argument deltas still reach the sink
immediately; context reconstruction never redelivers previously emitted deltas.

A compaction output item is added before its model pass with empty encrypted
content. As specified by the official
[streaming events reference](https://developers.openai.com/api/reference/resources/responses/streaming-events),
new summary output can produce `response.compaction.compacting` at most once per
30 seconds; that progress event carries no summary. Short passes need no progress
event. Use the completed compaction item from `response.output_item.done` or the
terminal response for replay. Its ID and output index remain stable.

Append output to input normally, or drop everything before the most recent
automatic compaction item and append new input. Both forms restore the same
authenticated canonical input. Incomplete function calls remain visible in the
response output and are ignored by Responses replay. Each completed automatic
envelope also carries the complete generated items preceding it, including a message
that continued across the checkpoint. This bounded state is finalized at response
completion, so the compaction done event is deferred until then. Immediate deltas
continue throughout generation. Standalone windows still require every retained
item; the authenticated envelope distinguishes the two replay contracts.

Automatic envelopes share the existing encryption, purpose/key/model/namespace
binding, TTL and byte limits. Their state and encrypted output count against the
API memory budget. Stored automatic requests require stable keys and a TTL
covering response retention even if the threshold is not reached. The private
record stores the final compacted input and ordinary generated output exactly
once, permitting `previous_response_id` chaining across receiver reconstruction.
Publication remains atomic before successful done/terminal events. Summary work
is included in wire usage; native info keeps its separate compaction counters.
`response_automatic_compaction` now advertises this integration.

## Encrypted reasoning replay

Qualified Responses reasoning items include local `encrypted_content` by default,
following the current [Responses create reference](https://developers.openai.com/api/reference/resources/responses/methods/create)
and [reasoning guide](https://developers.openai.com/api/docs/guides/reasoning).
This also applies to `store=false` and the trusted ZDR profile. The legacy
`include: ["reasoning.encrypted_content"]` is accepted without enabling logprobs
or changing that default. Nonempty reasoning summaries remain unsupported; raw
local reasoning is not relabeled as a summary.

Reasoning deltas reach the sink immediately. The added item has null encrypted
content; its completed `response.output_item.done` item contains the final token.
For an unstored response, that done event can precede subsequent answer tokens.
Stored responses retain the existing atomic-publication rule for done events.
Use a final item for replay, including when its status is `incomplete`.

Pass the reasoning item with its ID, empty `summary` array and encrypted content
into subsequent input. Plain `content` may be omitted or empty. If supplied, it
must match the authenticated content exactly. The adapter restores canonical
reasoning before inference and normalizes a reasoning-only historical turn with
an internal empty assistant message when required by the native template. It
does not emit a fabricated answer item. Raw reasoning input remains supported.

The token contains bounded canonical reasoning state encrypted with AES-256-GCM,
using a separate HKDF-SHA256 purpose, `libailo.responses.reasoning:1`. Model/template,
namespace, key domain, item ID, issue/expiry timestamps and payload length are
authenticated. Compaction tokens and reasoning tokens cannot substitute for each
other. Authentication precedes parsing. The existing compactor byte limit, key
rotation and TTL apply, alongside API input/output budgets; plaintext and derived
secret buffers are cleansed. Model identity is established before generation,
so a done-item encryption step never starts hashing model files between deltas.

Stateless ephemeral keys work within the owning client. Reconstruction or restart
requires compatible configured keys. Stored requests that generate reasoning
require stable configured keys and TTL zero or at least the response retention
period; a missing policy fails before events or inference and aborts any record
reservation. Private retained lineage stores canonical reasoning rather than a
dependency on a public replay token. Public retrieval preserves the encrypted
wire item. Only compatible libailo instances can consume these local tokens;
they are not OpenAI-issued state. `response_reasoning_encryption` advertises the
implemented integration.

## Lua

`client:chat_completions(json, sink)` passes raw JSON through the same C ABI and
delivers each byte string immediately. The result contains HTTP metadata,
stored/started flags, ID and native usage. Callback errors return `nil, error`
with the original Lua value in `error.cause`; returning false cancels. Logger
configuration and native logging ownership follow the ordinary Lua constructor.
No model output is assembled by the Lua binding. Retained operations are
`client:chat_retrieve(id, sink, {input=true})` (omit options for the completion)
and `client:chat_delete(id, sink)`.
Responses uses `client:responses(json, sink)`, `response_retrieve(id, sink)` and
`response_delete(id, sink)`, with the same result/error/cancellation contract.
Standalone compaction is `client:response_compact(json, sink)` and returns the
same info/error shape. Configure its policy under `openai.compaction` using the
ordinary native compaction policy fields.

Configure the same trusted profile through `ailo.new{..., openai={...}}`:
`namespace_id`, `repository`, `zero_data_retention`, `chat_store_by_default`,
`response_retention_seconds`, `chat_retention_seconds`,
`max_output_memory_bytes`, `max_record_bytes` and `compaction`. Defaults match C.
Unsigned
64-bit TTLs accept an exact nonnegative integer or `{hi=...,lo=...}`.
The repository is an application-owned table or userdata receiver with all
eight methods below; the constructor captures its methods and retains the
receiver until client close. Later method replacement does not change that
client's callbacks. The application supplies the durable implementation.

| Receiver method | Successful return |
| --- | --- |
| `reserve(metadata)` | transaction |
| `write(transaction, section, bytes)` | `true` |
| `commit(transaction)` | `true`, consuming transaction |
| `abort(transaction)` | no return required; must succeed |
| `open(namespace_id, protocol, id)` | reader, expiry |
| `read(reader, section, emit)` | `true` |
| `close(reader)` | no return required; must succeed |
| `erase(namespace_id, protocol, id)` | `true` |

Metadata has `namespace_id`, `protocol`, `id`, `created_at`, `expires_at` and
`max_bytes`. Protocol is `"chat"` or `"response"`; section is `"output"`,
`"input"`, `"metadata"`, `"chat_messages"` or `"response_input_items"` for record
operations; conversations add the protocol and two sections described above.
Expiry uses Unix seconds with zero meaning until
deletion. `read` calls `emit(bytes)` synchronously for each available chunk and
must stop when it returns false. It runs on the invoking Lua thread. The emitter
rejects calls after `read` returns or throws; retaining it does not extend reader
or client lifetime.

Optional Lua `scan(query)` returns `reader, expiry` (or `nil, error`), and
`edit(change)` returns `transaction, reader, expiry` (or `nil, error`). For partial
failure, return the handles and expiry followed by an error; both handles are
cleaned up. The facade captures these methods at construction just like the
required callbacks. Use `chat_list(sink, query_json)`,
`chat_messages_list(id, sink, query_json)`,
`response_input_items_list(id, sink, query_json)` and
`chat_update(id, json, sink)`. Query JSON defaults to `{}`. No extra user-facing
logger or native-handle plumbing is required.

Failure returns `nil, error`, or throws a Lua value. `reserve` may return a
transaction plus an error for subsequent abort; `open` may return reader,
expiry, error for subsequent close. Error tables with a recognized native
`code` preserve that status; other values become `io_failed`. The original
value is exposed as `error.cause`. Cleanup errors are reported separately as
`error.cleanup_cause`, preserving an earlier output/provider failure. Callbacks
must not yield and all calls are protected before crossing native C++ frames.
