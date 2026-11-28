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

The SDK's `ailo/tts.h` also exposes VibeVoice Realtime 0.5B. Call
`ailo_tts_stream_push` with UTF-8 text and `ailo_tts_stream_finish` at the
end of a turn. The engine emits mono 24 kHz PCM on the caller's thread.
Use a compatible model, Qwen2 vocabulary and preset voice from the
[LocalAI model repository](https://huggingface.co/mudler/vibevoice.cpp-models).
`scripts/convert_vibevoice_vocab.py` converts its tokenizer to the SDK's
vocabulary format using llama.cpp's `gguf-py` and NumPy.
