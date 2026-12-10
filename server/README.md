# ailo server

The x86-64 Linux musl archive contains the static `bin/ailo` server. Run
`ailo --help` for model, listener, TLS, and optional OAuth2 settings.
`ailo serve` requires SSE4.2, AVX, AVX2, BMI2, FMA and F16C.

```sh
ailo key init ./auth-state
ailo key set ./auth-state example-client
ailo serve --auth-store ./auth-state --tls-cert ./cert.pem --tls-key ./key.pem
```

Save the token printed by `key set` and send it as `Authorization: Bearer TOKEN`.
Running `key set` again for the same client ID immediately replaces the
previous token and preserves the client's conversation namespace. Use
`ailo key revoke STORE ID` to revoke a token. Changes apply to subsequent
requests without a restart. Keep `ailo-tenant-id` with the credential
store when moving or backing it up. Independently initialized stores have
separate retained records even if they use the same client ID.

For OAuth2 clients, set `--oauth-issuer`, `--oauth-audience`, and
`--oauth-scope` in place of `--auth-store`. Use the issuer's JWT access
token as the Bearer token. `--oauth-jwks-uri` and `--oauth-ca-file` override
key discovery and the issuer's trust file when needed.

The HTTPS listener defaults to `localhost:8443`. Use a certificate valid for
the configured TLS name and trusted by your clients. `/v1/models`,
`/v1/chat/completions`, `/v1/responses`, and the conversation routes use the
configured LLM. Use `--state-path` for the Pouch file and `--store-key` for
its external key. Keep both to retain stored records and replay encrypted
Responses items after a restart. Replay
is scoped to the authenticated client ID and the configured model.
Choose a single URL path segment for `--model-id` so clients can retrieve it
through `/v1/models/{model}`.
The default LLM is Qwen3-4B-Instruct-2507 Q4_K_M. The first inference request
downloads and caches the pinned GGUF (2.50 GB) from Hugging Face when needed.
Use `--model GGUF` for local weights or `--offline` to use only cached or
local files. The server loads CPU weights on first use and reuses them until
restart. Requests use independent inference contexts, with prompt-cache reuse
scoped to the authenticated client ID.
Cold inference may defer the first HTTP byte. Upload and response-write
progress limits apply independently.
While a WebSocket model starts, the server sends periodic Pings and allows
five minutes by default. Override this with `--audio-setup-timeout SECONDS`.
`/v1/audio/speech` and `wss://HOST/v1/speak` prepare and cache the default
Kokoro model on first use. Supply `--tts-model` for a prepared local model.
Speak accepts `Speak`, `Flush`, `Clear`, and `Close`
JSON controls and sends mono 24 kHz signed 16-bit little-endian PCM.
Read PCM while sending text. A full input queue closes the session with
WebSocket code `1013` and releases the speech worker.

`wss://HOST/v1/listen` accepts one raw mono Opus packet per binary message
with 20 ms of audio at a 16 kHz input rate. Wait for `Metadata`, then send
audio and read events concurrently. Append `Transcript.text` within each
`turn_id`. `Diarization` reports speaker and overlap separately, and
`TurnEnd` marks the boundary. Send `CloseStream` to flush and close.
Enable speakers with `--asr-diarization` and punctuation with
`--asr-punctuation DIRECTORY`. Both WebSocket routes require the same
Bearer authentication as HTTPS.

Enable the Roboflow routes with `--rfdetr-model GGUF` or `--yolo26-model MNN`.
The aliases are `rfdetr/1` and `yolo26/1`. Authenticated callers share this
vision model registry, including its load and unload operations. The
route schema is available at `/openapi.json` when vision is enabled.

## Local transcription

```sh
ailo tx --mic
ailo tx --mix --format text
ailo transcribe meeting.flac --format srt -o meeting.srt
ailo tx meeting.mp3 --output meeting.json
```

`transcribe` and `tx` default to the PipeWire microphone, JSON, and stdout.
`--mix` captures the default playback monitor. Ctrl+C flushes and closes
capture. The default recognizer, VAD, and speaker diarizer use the shared
model cache. Use `--offline` for cached or local assets, `--no-diarization`
to omit speaker labels, and `--punctuation DIRECTORY` for external punctuation.

JSON streams a single array of `Transcript`, `Diarization`, and `Final`
records. Each carries `turn_id`, `timestamp_ms`, and `timestamp_clock`.
File times are measured from the beginning of the audio. Live times are
Unix milliseconds. Append nonempty `text` within each turn, using a space
unless `join_previous` is true. A `Final` can include the last text of a turn.
Known speakers have labels such as `P1`. `--format text` uses a timestamp
and `[P1]`-style label per sentence or turn. SRT splits long captions into
two lines of up to 42 characters and estimates end times from fragment timing.
Live SRT timecodes start at the first event. Diagnostics use libpslog on
stderr with its default console colors and info threshold. Set `--log-level`
to change the threshold.

Applications embedding the SDK can use `ailo/routes.h` to match HTTP and
WebSocket paths, dispatch to their configured handlers, and open audio
sessions through their own transport.

Build and package locally with `scripts/package.sh --server --development
--output-directory build/server-artifacts`. The archive records the SDK build
inputs in `sdk-dependencies.json` and the libknurl pin in
`server-dependencies.json`.
`make release-matrix` builds from a clean signed release checkout and includes
the separate server archive in the checksum manifest alongside the SDKs.
