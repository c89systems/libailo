# lua-ailo

Lua 5.5.1 receiver facade over the installed libailo shared C ABI. The native
module does not embed a second llama, libailo, Lua or pslog runtime.

The binding and local runner compile with explicit `-std=c89`, pedantic errors
and warnings as errors. On the supported LP64 Linux targets, Lua's documented
`LUA_USE_C89` long/double declarations preserve the provider's 64-bit integer/
double calling ABI; runtime numeric sizes are checked by `luaL_checkversion`.
The external libpslog Lua provider retains its own upstream language standard.

The serving receiver is constructed with `client:new_handler(options)`; options
may lower `max_body_bytes` and `max_target_bytes`. Call
`handler:handle({method="GET",target="/v1/models"}, transport)`, where transport
has `:begin(headers)`, `:write(bytes)`, `:finish()` and `:abort()` methods. The
transport receiver may carry its own connection state in ordinary table fields.
Each method accepts by returning normally, cancels with false, or fails by throwing;
abort must complete cleanup even after another callback failed. Callback errors
return their original Lua value in `error.cause`. Successful transport completion
returns information with `request_id`, `http_status`, `bytes_written`, `started`,
`completed` and `aborted`; HTTP error outcomes return nil,error with this
information in `error.info`. Bytes flow directly through the public C handler.
The handler pins its client; close handlers before closing that client. Join
active calls before closing. Transport callbacks must not yield. The synchronous
callback/backpressure and application-owned networking contract is in
[the serving specification](../docs/serving.md).

```lua
local ailo = require("ailo")
local pslog = require("pslog")
local log = pslog.new_json("inference.log", { min_level = "debug" })
local client, err = ailo.new {
  source = { local_path = "model.gguf" },
  backend = "auto", logger = log,
}
assert(client, err and err.message)
local info, failure = client:generate({
  items = {{ role = "user", content = "Explain gravity briefly." }},
  max_tokens = 64,
}, function(event)
  if event.kind == "text_delta" then
    io.write(event.data)
    io.flush()
  end
end)
assert(info, failure and failure.message)
client:close()
log:close()
```

RF-DETR uses `ailo.new_vision_rfdetr{source={local_path="rfdetr-nano.gguf"}}`.
Call `detector:detect(jpeg_or_png_bytes, {score_threshold=0.5, masks=false})`;
RGB8 accepts `{data=bytes, format="rgb8", width=w, height=h, stride=w*3}`.
Results own their detections, names and binary mask strings. `capabilities`,
`devices`, `load`, `unload`, `cancel` and `close` mirror the [C API](../include/ailo/vision_rfdetr.h).
`auto` selects CPU; Vulkan is explicit. HTTP uses the separate
[`ailo.new_roboflow_handler`](../docs/roboflow.md) constructor.

YOLO26 uses `ailo.new_vision_yolo26{source={local_path="yolo26n.mnn"}}` with the same
image and detection tables, an `info` method, and object detection through the
same Roboflow handler.

`new` copies configuration through the C constructor. Choose `source.local_path`
or explicit Hugging Face `repo`, `revision`, `filename`. `cache_root`, `sha256`
(dense array, false skips one checksum), `offline`, `split_shards`,
`bearer_token`, `max_bytes`, timeouts and attempts mirror the public C source.
Downloads are on by default. Set `offline=true` to use local or cached files.
Tokens come from explicit configuration. Default cache is
`$XDG_CACHE_HOME/ailo` or `$HOME/.cache/ailo`. Full unsigned 64-bit `max_bytes`
accepts `{hi=...,lo=...}`; other integers are checked exactly.

`model_metadata` accepts bounded supplemental JSON with `name`, `license` and
`source.base_models` claims. The constructor copies and validates it through the
C ABI. `client:model_card()` reports claim origins/conflicts and can enrich a
pinned remote model from revision-bound cached Hub metadata, respecting
`offline`. See [model cards](../docs/client.md#model-cards-and-current-capabilities)
for the schema and limits.

`client:handle(method, target, json_or_nil, sink)` dispatches `/v1/...` paths
through those same C ABI operations, including model discovery, stored queries,
Responses compaction and conversations. Query strings use ordinary percent/form
encoding, `metadata[key]` filters and repeated `include[]` values. It returns
normal API info; a 405 error includes `error.info.allow`. Model discovery never
loads weights. The [route contract](../docs/openai.md#transport-neutral-handler)
documents supported targets, limits and the embedding server's responsibilities.

`client:chat_completions(json, sink)` accepts raw OpenAI-shaped request JSON and
forwards JSON/SSE byte strings through the installed C ABI. Set `stream=true`
for immediate deltas and `store=false` for stateless use. It returns ID, HTTP
metadata, started/stored flags and native usage; false from the sink cancels,
and a thrown Lua value is preserved in `error.cause`. The binding never assembles
the reply. The default store is encrypted Pouch; configure `openai.state_directory`
and `openai.encryption_key_file` to override its XDG paths. See
[persistence](../docs/persistence.md). For custom storage, configure a trusted
`openai` profile and an application-owned
repository receiver for retained records. `chat_retrieve(id, sink, options)`
forwards stored JSON directly (`options.input=true` selects normalized input);
`chat_delete(id, sink)` deletes the record. Repository callbacks and cleanup
errors follow the [provider contract](../docs/openai.md#lua).

`client:responses(json, sink)`, `response_retrieve(id, sink)` and
`response_delete(id, sink)` use that same profile and repository. Responses
streams immediate named SSE deltas and explicitly retains typed output within
its configured memory quota for full done/terminal repeats, including when
`store=false`. Previous-response chaining resolves persisted typed lineage
without inheriting prior top-level instructions. `response_compact(json, sink)`
returns a canonical compacted window through the same byte-sink binding; its
policy is `openai.compaction`. Replay the entire returned output array. Stable,
configured compactor keys with no expiry or a TTL covering response retention
are required for storing compacted lineage. Stateless client-lifetime replay can
use ephemeral keys.
Responses create also accepts automatic `context_management` compaction. Deltas
remain immediate through preflight/in-flight context rebuilds; completed opaque
items support pruning before the latest automatic item. Stored automatic requests
use the same stable-key/retention requirement. See [the adapter contract](../docs/openai.md#automatic-responses-compaction).
Responses reasoning items include encrypted replay content by default. Replay a
completed item's ID, empty summary and encrypted content through ordinary input;
its plaintext content is optional and must match if supplied. This also works
for reasoning-only incomplete responses. Stored reasoning requests require the
same stable-key/retention policy. See [encrypted reasoning replay](../docs/openai.md#encrypted-reasoning-replay).
Conversation methods are `conversation_create(json,sink)`,
`conversation_retrieve(id,sink)`, `conversation_update(id,json,sink)`,
`conversation_delete(id,sink)`, `conversation_items_create(id,json,sink)`,
`conversation_item_retrieve(id,item_id,sink,query_json)`,
`conversation_item_delete(id,item_id,sink)` and
`conversation_items_list(id,sink,query_json)`. Queries default to `{}`. Configure
both provider `amend(change)` and `query(query)` methods to enable them. These
return transaction and read handles using the ordinary protected repository
bridge. See [the conversation contract](../docs/openai.md#conversations) for
atomic mutation, permanent item retention and callback section/query shapes.
Stored operations also include `chat_list(sink,query_json)`,
`chat_update(id,json,sink)`, `chat_messages_list(id,sink,query_json)` and
`response_input_items_list(id,sink,query_json)`. Queries default to `{}`.
Configure independent optional repository methods `scan(query)` and
`edit(change)` for pages and metadata edits. They use the protected reader/
transaction bridge and preserve the record's original expiry.

Constructor options also include `model_id`, `chat_template`, `lazy`, backend
`auto`/`cpu`/`vulkan`, `gpu_layers`, `context_tokens`, `batch_tokens`, `threads`,
an optional pslog `logger`,
and optional `gpu={devices={id1,id2},weights={3,1},split="layer"}`. Device IDs
come from `client:devices()`; the arrays are copied. Explicit placement is never
silently retried on CPU. Model-card `placement` reports actual layer/buffer
ownership and native memory allocations. See [GPU placement](../docs/client.md#gpu-placement).
Defaults match the C factories. Unknown keys,
wrong types, holes and out-of-range values return `nil, error`.

Each client has a private prompt/KV cache (64 MiB/eight entries/300 seconds idle).
Set `disable_prompt_cache=true` to disable it, or attach an explicit owner:

```lua
local cache = assert(ailo.new_cache {namespace_id="trusted-tenant", max_entries=4})
local client = assert(ailo.new {source={local_path="model.gguf"}, cache=cache})
cache:close() -- client retains the underlying owner
local stats = assert(client:cache_stats())
assert(client:cache_clear())
client:close()
```

`new_cache` also accepts `max_memory_bytes` and `idle_ttl_seconds`; zero in any
RAM limit disables memory storage. Its `stats`, `clear`, `prune` and idempotent `close`
methods never download weights. Requests can supply `prompt_cache_key` to
partition entries; identity/configuration checks still apply. Statistics expose
hits/misses/evictions, cached/evaluated token counts, bytes and microseconds;
`usage.cached_tokens` counts actually skipped evaluation in the first candidate.
The default memory cache does not retain response records or create files.
For encrypted snapshots, add explicit disk limits and a 32-byte binary key:

```lua
local cache = assert(ailo.new_cache {
  namespace_id="trusted-tenant", key_id="deployment-key-1", key=secret_key,
  max_disk_bytes=256*1024*1024, disk_ttl_seconds=3600,
  max_disk_entries=8, max_snapshot_bytes=64*1024*1024,
  -- directory="/absolute/custom-cache/ailo/inference",
})
local client = assert(ailo.new {source={local_path="model.gguf"}, cache=cache})
assert(client:generate(request, function(event) consume(event) end))
assert(client:snapshot_export("warm-prompt"))
-- A reconstructed client/cache with the same config can import the slot:
assert(client:snapshot_import("warm-prompt", request.prompt_cache_key))
client:close()
cache:close()
```

Omit `directory` for `$XDG_CACHE_HOME/ailo/inference` or
`$HOME/.cache/ailo/inference`. Automatic reuse also survives reconstruction.
Slots share the disk quota and absolute TTL; export can fail after eviction.
Import authenticates and validates before seeding the cache, without replacing
the active native sequence. There is no conversation/generation resume here.
Key rotation uses a new `key_id`; old domains require their own prune/clear.
Lua key strings remain the caller's responsibility. Snapshot buffers are
explicitly materialized within `max_snapshot_bytes`; output deltas remain
immediate. See [snapshot semantics](../docs/client.md#encrypted-prompt-snapshots).

Explicit canonical history uses its own receiver:

```lua
local history = assert(client:new_continuation {max_items=1024, max_bytes=4*1024*1024})
assert(history:append {{role="system", content="Answer briefly.", pinned=true}})
local fork = assert(history:clone())
assert(client:generate({continuation=history, items={{role="user", content="Hello"}},
  max_tokens=32}, function(event) consume(event) end))
assert(history:visit(function(item) inspect(item) end))
local info = assert(history:info())
assert(info.item_count == 2) -- streamed output was never collected/appended
fork:close()
history:close()
```

Generation commits only supplied input after success, including final callback
acceptance. Failure/cancellation leaves history unchanged. Append generated
assistant messages or function calls explicitly if full replay is needed.
Pending tool groups may be stored, but their results must be complete before
generation. `clone` forks immutable prior items; appends diverge. Owners survive
client destruction and are separate from KV eviction. `visit` supplies copied
Lua item/content tables, so modifying them does not alter history. Reentry and
close during a callback return `busy`. The C ABI semantics and bounds are in
[continuation state](../docs/client.md#owned-continuation-state); this receiver
does not create retained OpenAI response records.

Compaction keys can already be configured independently of KV caching:

```lua
local owner = assert(ailo.new_compactor {
  namespace_id="trusted-tenant", key_id="current", key=secret_key,
  old_keys={{key_id="previous", key=previous_secret_key}},
  max_item_bytes=1024*1024, ttl_seconds=0,
})
local client = assert(ailo.new {source={local_path="model.gguf"}, compactor=owner})
local info = assert(owner:info())
owner:close() -- client retains the native key owner
client:close()
```

`new_compactor()` without configuration selects an ephemeral owner. Keys are
32-byte binary strings; the native constructor derives/copies owned keys, while
original Lua strings remain the caller's responsibility. `info` exposes only
ephemeral/key-count/budget/TTL metadata. `kind="compaction"` items carry `id` and
`encrypted_content`, with no role/content/function fields. Compatible opaque
items can be passed to `generate` or appended as part of a complete retained
window to a continuation; `visit` copies their opaque fields. Generation uses
the receiving client's keys, including across history-owner boundaries.
`compaction_replay=true` advertises this path. The constructor does not create a
summary or a retained response record. See [replay](../docs/client.md#authenticated-compaction-replay).

Standalone semantic compaction returns a new continuation and separate statistics:

```lua
local window, info = client:compact({continuation=history}, {
  target_tokens=2048, recent_turns=2, output_reserve_tokens=512,
  summary_context_tokens=8192, summary_tokens=256, max_summary_bytes=32768,
})
assert(window, info and info.message)
assert(client:generate({continuation=window, max_tokens=512}, on_event))
window:close()
```

The source history is unchanged. A no-op still returns a new owned window, with
`info.changed=false`. Summary generation materializes only the bounded summary;
ordinary generation continues to emit immediate deltas. `compaction=true` exposes
this standalone method; `automatic_compaction=true` advertises the generation
policy below. Failures
return `nil, error` with cleared `error.info`. See
[policy and limits](../docs/client.md#standalone-semantic-compaction).

Automatic compaction is explicit and requires a continuation:

```lua
assert(client:generate({continuation=history, max_tokens=1024,
  auto_compaction={trigger_tokens=3500, target_tokens=2048,
    output_reserve_tokens=512, summary_context_tokens=8192, max_passes=4},
}, function(event)
  if event.kind=="compaction" then
    -- Bounded canonical input, not a collected generated reply.
    on_compaction(event.compacted_items, event.compaction)
  elseif event.kind=="text_delta" then on_text(event.data) end
end))
```

The `auto_compaction` table accepts the standalone policy fields plus
`trigger_tokens` and `max_passes`. Summary/rebuild counters are separate fields
in `usage`. Output item IDs and parser/sampler state remain stable across the
control event. A failed/cancelled run leaves `history` unchanged even if it has
already streamed deltas. See [automatic policy](../docs/client.md#automatic-preflight-and-in-flight-compaction).

Requests also accept `reasoning="auto"` (default), `"enabled"` or `"disabled"`,
optional `reasoning_effort` and `max_reasoning_tokens`. Controls require a
qualified template; ignored effort or unsupported disabling fails before
generation. `reasoning_delta` events carry `item_kind="reasoning"`, a separate
item ID and the ordinary lifecycle/usage fields. Answer text and function
arguments keep their existing delta kinds. `usage.reasoning_tokens` is part of
the total completion count. The optional reasoning cap stops LENGTH while an
open block is incomplete, without fabricating an answer. Explicit history uses
`kind="reasoning"` with text content before its assistant message/call group.
See [reasoning semantics](../docs/client.md#reasoning-channels-and-controls) for
supported layouts, bounded carry and accounting details.

Requests contain ordered `items` (kind, role, id, call_id, name, arguments and
content), `max_tokens`, `candidates`, `temperature`, `top_p`, `seed`,
`frequency_penalty`, `presence_penalty`, `stop`, `max_output_bytes`, `output_format`
(`text`, `json_object`, `json_schema`), `json_schema` (JSON string), `logprobs`,
`top_logprobs` (0-20, requires logprobs), and `logit_bias` (a dense array of
`{token_id=...,bias=...}` with unique IDs and finite biases in [-100,100]).
Content is a string or a
dense array of `{kind="text",data="..."}` parts. Matched multimodal receivers also
accept binary `{kind="image",data=bytes,detail="low"}` and `{kind="audio",data=bytes}`
parts. Configure `multimodal.projector` with the ordinary source options; optional
limits, encoder placement and a protected resolver callback follow the
[multimodal contract](../docs/multimodal.md). Core unsupported kinds retain
the C `unsupported` outcome. Token payloads are never assembled into a complete
answer. Events have `kind`, monotonic `sequence`, zero-based `candidate`,
`model_id`, `data`, `finish_reason`, and `usage`. Kinds are `run_begin`,
`choice_begin`, `item_begin`, `content_begin`, `text_delta`, `content_end`,
`item_end`, `choice_end`, `usage`, `run_end`, `function_name_delta`,
`function_arguments_delta`, `reasoning_delta`, `compaction`, and optional
`token`/`output_progress`.
Every event has a stable `run_id`, also returned as `info.id`. Active items have
`item_id`, `item_kind`, `item_index`, and `content_index`; payload and identifier
strings are copied into that event's Lua table. No output history is retained.
Token events carry `token={token_id,data,logprob,top_logprobs,index,byte_offset,
end_of_generation}`; each alternative has token_id/data/logprob. Pieces are raw
bytes and may split UTF-8; text_delta stays valid UTF-8. Probabilities normalize
logits after bias/penalties/grammar and before top-p/temperature. A grammar may
allow fewer alternatives than requested. Token events include
stop/EOG tokens and arrive before their corresponding text delta. The default
sampled-byte budget is 16 MiB across candidates; exceeding it fails without a
successful terminal event. No whole answer is retained.

Text, reasoning and argument deltas expose `raw_offset`, the beginning of their
bytes in the original sampled stream, including hidden framing. Token
`byte_offset` uses the same coordinates. With `logprobs=true`, `output_progress`
reports an exclusive `raw_offset` watermark: earlier mapped deltas have already
arrived and later ones cannot start before it. This lets a consumer discard
settled probability metadata using only bounded parser carry. Coordinates reset
per candidate and survive automatic context rebuilds. Decoded function-name
metadata has no source offset. See [byte provenance](../docs/client.md#generation).

Constrained JSON output uses the C receiver's declared schema subset and limits;
see [the receiver contract](../docs/client.md#constrained-output).
For example, `output_format="json_schema",json_schema='{"const":{"answer":4}}'`
constrains the response while still emitting immediate `text_delta` events.
A `length` finish can leave incomplete JSON;
interruption by a stop sequence returns `model_failed`. No full JSON reply is
collected by this binding.

Completed tool histories use items with `kind="function_call"`, `call_id`,
`name` and `arguments` (a JSON-object string), followed by
`kind="function_result"`, matching `call_id` and text `content`. Calls may also
have an independent item `id`. Complete parallel result groups can arrive in a
different order. Incomplete groups, duplicate identities and orphan results fail
before events. A compatible Jinja `chat_template` is required; unsupported
templates fail instead of dropping fields. The library never executes functions.

For generation, supply `tools={{name="lookup",description="...",
parameters='{"type":"object"}',strict=true}}`. Parameter schemas are JSON
strings; strict mode uses the declared C schema subset. `tool_choice` is `auto`
(default), `none`, `required` or `named`; named also needs `tool_name`.
`allowed_tools={"lookup"}` restricts calls while keeping all definitions in the
prompt. `parallel_tool_calls` defaults true; false allows one call.
`max_tool_calls` is 0-128, with zero selecting 128 (one when parallel is false).
Limits are per candidate; named always allows at most one call.

The template must qualify for an unambiguous marked JSON envelope; unsupported
formats fail before events. Function items have `item_kind="function_call"`,
stable independent `item_id`/`call_id`, and a `name` prefix that is final at
`item_end`. `function_name_delta` supplies decoded name fragments;
`function_arguments_delta` supplies original JSON bytes immediately, before
the call or run completes. These events are not message content. A successful
call-producing choice reports `tool_calls`; length may leave a partial call.
Only execute a call after its successful completion.

`generate` is synchronous: the sink receives each available delta immediately,
including before the next decode. Only boolean false cancels; nil continues.
Sink errors (including attempted yields) return `sink_failed` with the original
`cause` and partial run `info`. Callbacks run on the invoking Lua thread and
must not yield. All Lua allocation/user code in native callbacks is protected
by pcall so errors cannot longjmp through native C++ frames. A separate client
may be used recursively; reentry/close on the active client returns `busy`.
`cancel()` is allowed inside a callback. Native methods remain single-operation
receivers.

`source.progress` optionally receives `{shard,shards,received,total}`; false
cancels, errors return `sink_failed`. Both eager construction and lazy loading
use the active Lua thread. No coroutine pointer is retained between operations.
`model_card()`, `capabilities()` and `devices()` return explicitly buffered JSON
strings from the C ABI. `generate()` returns usage, completed_candidates,
finish_reason and actual_backend (auto means unselected in failure info); failures return nil and a table with code,
status, message, and partial info where applicable. `close()` is idempotent;
GC destroys native producers before releasing the logger.

Logging uses the public libpslog Lua/C interop ABI1. Only live loggers positively
qualified for native sinks are accepted; Lua function/unknown outputs are
rejected before loading. The provider module is resolved through Lua's public
package.searchpath/loadlib facilities; private userdata layouts are never read.
The logger stays retained even after the constructing coroutine is collected.
Do not close borrowed files or explicitly close logger-owned outputs until the
client is closed. Trace/debug/info/warn/error native records carry component,
model_id, phase and continuation fields. Native defaults are silent without a
logger, including llama/GGML and the built-in Vulkan driver stack. Routine
Vulkan diagnostics use TRACE; warnings and failures retain WARN/ERROR severity.
Shared device diagnostics without a receiver scope can use an explicitly
configured native global hook. Errors remain available through returned values.

Build with CMake 3.24+, the installed libailo and libpslog SDKs, a Lua 5.5
SDK at version 5.5.1 or later, and the public pslog_lua.h interop ABI1
header from lua-pslog 0.13.0 or a compatible newer release. Supply
these prefixes in CMAKE_PREFIX_PATH and PSLOG_LUA_INCLUDE_DIR; select your target
toolchain explicitly. The rockspec exposes AILO_DIR, PSLOG_DIR, CPKTLUA_DIR and
PSLOG_LUA_INCDIR for the same dependency selection. Configure the normal system
library search path for the public shared libraries. Test provider code and the
local embedding runner are only built with AILO_LUA_TESTS=ON. ailo.core is an
internal normalized-input bridge; require("ailo") is the public facade.

In the main checkout, `make lua-test PRESET=cpu` builds and installs the facade
and its separate pslog test module against pinned Bootlin/cpkt inputs, then runs
the installed-layout tests. `PRESET=debug` selects the Vulkan-enabled core.
`make package-lua` produces a minimal source archive, release rockspec and source
rock; those products are separate from per-target C SDKs.

The normal CPU test run includes a model-free Pouch open/close/module-unload
regression, both directly and under Valgrind. It has no sleeps, expiry waits or
inference. Callback/finalizer/OOM assertions run separately without Valgrind.
`make lua-valgrind` explicitly runs the complete inference/ownership suite under
Valgrind; that broader E2E suite is excluded from the normal Lua test selection.
Both memory checks reject all lost/reachable allocation kinds. The existing
narrow suppressions cover only loader metadata and libstdc++'s emergency
exception pool; `tests/load_only.lua` reproduces that baseline. Lua, libailo and
pslog allocation sites are not suppressed.

After building the CPU facade, run just the unload regressions with:

```sh
ctest --test-dir build/lua-cpu/build --output-on-failure --no-tests=error -R '^lua-(pouch-unload|memory)$'
```

LuaRocks uses its per-rock lib/lua staging directories, supplied explicitly to
CMake by the rockspec. The direct CMake layout keeps the normal versioned Lua
search paths. LuaRocks tracks Lua's major/minor virtual package. CMake also
checks the selected SDK's patch-level baseline. The local lua-rocks gate
installs both packages into an owned tree and loads their deployed modules
with the pinned runner.
