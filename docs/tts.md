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

`make tts` verifies the pinned upstream assets and prepares Kokoro natively
on first use. A new checkpoint download is temporary. The shared cache keeps
the prepared `.tmod` for reuse. `make tts-download` preloads the same cache.
Set `TTS_CACHE_DIR` to select a cache, `TTS_OFFLINE=1` to use cached assets,
or `TTS_MODEL` to open a prepared `.tmod`. `TTS_VOICE` selects a speaker
from a supplied model.

The build-only executable takes `{MODEL.tmod|--default} SPEAKER [OUT.wav]` and reads
stdin. The optional WAV path writes mono 24 kHz, signed 16-bit PCM.

The C89 SDK in `ailo/tts.h` prepares the default model when its source is
unset. Use `ailo_tts_model_acquire` to prepare or locate it ahead of opening.
An explicit source can be a local file or a Hugging Face artifact with a
revision and SHA-256. `source.offline` uses cached files only.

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
