# Text to speech

```sh
make build PRESET=cpu-release
make tts-download
make tts
make tts TTS_TEXT='Tell me what you hear.'
```

The demo runs Kokoro-82M on CPU with the `af_heart` English voice and plays
through the selected PipeWire output. Vox synthesizes each complete sentence
as soon as you type its ending punctuation and a space. Line wraps in pasted
text count as spaces. Enter finishes the current turn. Ctrl+D finishes and
exits. Ctrl+C cancels playback.

`make tts-download` verifies and converts the pinned Kokoro weights and voice
and the English Misaki lexicons in the shared libailo model cache. This
one-time preparation requires Python 3.10+, NumPy, and PyTorch 2.6+. Set
`TTS_PYTHON` to select a Python environment, `TTS_CACHE_DIR` to override the
cache location, or `TTS_MODEL` to use a prepared Vox Kokoro `.tmod`. Set
`TTS_VOICE` to select a speaker included in that model. Playback runs without
Python.

The build-only executable takes `MODEL.tmod SPEAKER [OUT.wav]` and reads
stdin. The optional WAV path writes mono 24 kHz, signed 16-bit PCM.

The demo uses the SDK’s C89 API in `ailo/tts.h`. Set `source.local_path` to
a prepared `.tmod`. For remote acquisition, set `source.repo`,
`source.revision`, `source.filename`, and one SHA-256 checksum. The SDK
downloads on a cache miss by default. Set `source.offline` for cache-only use. It
acquires prepared `.tmod` files. The upstream checkpoint is prepared
separately with `make tts-download`.

The default speaker is `af_heart` and the default is four CPU threads.
Call `ailo_tts_stream_push` with UTF-8 fragments and call
`ailo_tts_stream_finish` to speak the final unfinished sentence. The sink
receives mono 24 kHz PCM on the caller’s thread as each segment is synthesized.
An unfinished suffix can hold up to 8 KiB of input.
## HTTP embedding

Bind `ailo_tts_http_handler` from `ailo/tts_http.h` to
`POST /v1/audio/speech`. The host supplies authentication and maps API
model and voice names to loaded Kokoro voices through `resolve_voice`.
One handler can serve concurrent requests.

The request takes `input`, `model`, and `voice`, with optional `speed`
and `response_format`. It defaults to MP3. Choose `opus`, `aac`, `flac`,
`wav`, or signed 16-bit little-endian `pcm` as needed. Audio is mono.
PCM uses 24 kHz. Streaming WAV uses unknown RIFF and data lengths and
requires an EOF-aware reader. An Opus decoder reports the Ogg timebase
of 48 kHz. With `stream_format: "sse"`, each delta contains base64 for the
next bytes of the selected format. The final event reports zero billable
tokens. Kokoro accepts an empty `instructions` field.

## WebSocket synthesis

Bind `ailo_speak_ws_new` from `ailo/audio_ws.h` after upgrading
`GET /v1/speak`. Supply a loaded voice and run `receive` on an
inference worker. Send successive `Speak` JSON messages with a `text`
field. The handler emits binary 24 kHz mono linear16 when Kokoro commits
a sentence. `Flush` plays pending text before `Flushed`. `Clear`
discards it before `Cleared`. `Close` discards pending text and
requests normal socket closure. The transport can interrupt the current
worker before dispatching `Clear` or `Close` in order.
[Deepgram Speak protocol](https://developers.deepgram.com/reference/text-to-speech/speak-streaming)
