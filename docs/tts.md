# Text to speech

`ailo/tts.h` exposes local CPU synthesis with VibeVoice Realtime 0.5B.
Feed UTF-8 text with `ailo_tts_stream_push`. PCM arrives on the push or
finish caller's thread as mono 24 kHz floats. Call `ailo_tts_stream_finish`
at the end of a turn. An open turn can pause for further text and resume
the same model state. A model context limit ends an overlong turn.

```sh
make tts
make tts TTS_TEXT='Tell me what you hear.'
make tts-download TTS_VOICE=emma
make tts TTS_VOICE=emma
```

Run `make tts` in a terminal and type. Speech starts when VibeVoice has
enough text for a native input window. Enter finishes the current turn
and lets you start another. Ctrl+D finishes and exits. Ctrl+C cancels.
At keyboard pace, playback can run out of audio mid-word while the model
waits for the next text window.
Line breaks in bracketed pastes stay in the current turn. Piped text
stays in one model turn until EOF.

The demo uses the selected PipeWire output device and defaults to Carter.
On a fresh checkout, build the examples with `make build PRESET=cpu-release`
and fetch the assets with `make tts-download`. The download uses libailo's
shared cache and verifies the pinned GGUF checksums. Set `TTS_MODEL_DIR`
to use a prepared local bundle or `TTS_CACHE_DIR` to override the cache.

Supply a trusted Realtime 0.5B model and matching preset voice GGUF. The
[LocalAI model repository](https://huggingface.co/mudler/vibevoice.cpp-models)
provides compatible examples. The included `scripts/convert_vibevoice_vocab.py`
converts its `tokenizer.gguf` to the expected Qwen2 vocab-only GGUF. The
script uses the pinned llama.cpp `gguf-py` module and NumPy. See the
[publisher's model card](https://huggingface.co/microsoft/VibeVoice-Realtime-0.5B)
for model terms.

Run the build-only example with text on stdin and the model, vocab and voice
paths as arguments. The default output is PipeWire. An optional fourth path
selects a seekable signed 16-bit PCM WAV. Ctrl+C cancels playback.
