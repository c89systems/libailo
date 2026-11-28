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
