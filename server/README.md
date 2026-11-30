# ailo server

The x86-64 Linux musl archive contains the static `bin/ailo` server. Run
`ailo --help` for model, listener, TLS, and optional OAuth2 settings.

```sh
ailo key init ./auth-state
ailo key issue ./auth-state example-client
ailo serve --auth-store ./auth-state --tls-cert ./cert.pem --tls-key ./key.pem
```

Save the token printed by `issue` and send it as `Authorization: Bearer TOKEN`.
Use `ailo key rotate` or `ailo key revoke` with the same store and client ID.
Changes apply to subsequent requests without a restart. Rotation preserves the
client's conversation namespace.

The HTTPS listener defaults to `localhost:8443`. Use a certificate valid for
the configured TLS name and trusted by your clients. `/v1/models`,
`/v1/chat/completions`, and the conversation routes use the configured LLM.
`/v1/audio/speech` and `wss://HOST/v1/speak` prepare and cache the default
Kokoro model on first use. Supply `--tts-model` for a prepared local model.
Speak accepts `Speak`, `Flush`, `Clear`, and `Close`
JSON controls and sends mono 24 kHz signed 16-bit little-endian PCM.

`wss://HOST/v1/listen` accepts one raw mono Opus packet per binary message
with 20 ms of audio at a 16 kHz input rate. Wait for `Metadata`, then send
audio and read events concurrently. Append `Transcript.text` within each
`turn_id`. `Diarization` reports speaker and overlap separately, and
`TurnEnd` marks the boundary. Send `CloseStream` to flush and close.
Enable speakers with `--asr-diarization` and punctuation with
`--asr-punctuation DIRECTORY`. Both WebSocket routes require the same
Bearer authentication as HTTPS.

Build and package locally with `scripts/package.sh --server --development
--output-directory build/server-artifacts`. The archive records the SDK build
inputs in `sdk-dependencies.json` and the libknurl pin in
`server-dependencies.json`.
