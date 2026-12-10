# Live speech

`ailo/speech.h` accepts mono 16 kHz float PCM and emits UTF-8 transcript
deltas on the caller's thread. The engine keeps the encoder and RNN-T state
across chunks. Use one stream per utterance or continuous input and call
`finish` to flush its tail. CPU is the default. Vulkan can be requested
explicitly and uses the same Vulkan eligibility policy as RF-DETR.

The model is a caller-supplied, trusted cache-aware Parakeet GGUF, such as
LocalAI's [Nemotron 3.5 Streaming conversion](https://huggingface.co/mudler/parakeet-cpp-gguf#nemotron-35-asr-streaming-06b).
Nemotron's weights use [OpenMDW-1.1](https://openmdw.ai/license/1-1/).

For applications, `ailo/speech_receiver.h` provides one receiver for PCM,
microphone, or playback. Start from `ailo_speech_receiver_default_config()`
to download the pinned recognizer and VAD on first open. Set
`enable_diarization` for speaker labels and `offline = 1` for an
offline open. Drive it with `receiver->push` or `receiver->poll`, then call
`receiver->finish` and `receiver->destroy`.

`ailo/transcription.h` accepts one raw mono Opus packet carrying 20 ms of
audio per push. The session emits append-only text, speaker and overlap
metadata, and turn boundaries as separate events. The caller supplies
transport framing and calls `finish` to flush pending text.

`ailo_speech_receiver_new_timed` returns structured C fragments. Each text
fragment timestamps the first audio it represents. `AILO_SPEECH_CLOCK_AUDIO`
counts milliseconds from the first input frame, including any leading silence.
`AILO_SPEECH_CLOCK_UNIX` expresses PipeWire capture time in Unix epoch
milliseconds. Capture derives a continuous clock from its first PCM buffer.
Punctuation lookahead preserves the original audio offset.

Bind `ailo_listen_ws_new` from `ailo/audio_ws.h` after upgrading
`GET /v1/listen`. Send one raw mono Opus packet carrying 20 ms of audio
per binary message. The handler sends JSON `Transcript` fragments,
`Diarization` changes, and `TurnEnd` boundaries with a shared `turn_id`.
Append transcript fragments with a space unless the fragment has
`join_previous: true`, which preserves words written without spaces.
Diarization reports `speaker`
and `overlap` separately. `KeepAlive` leaves the stream open and
`CloseStream` flushes pending text before normal closure.

### File upload over Listen

`ailo_speech_transcribe_file` transcribes a local WAV, MP3 or FLAC file.
`ailo_remote_transcription_file` uses the same decoder, streams 20 ms Opus
packets to Listen and calls the sink while the upload is active. The decoder
uses a 768 KiB heap budget and a 20 ms PCM buffer. Files stay on the client.

An authenticated WebSocket client waits for `Metadata`, then sends binary
Opus packets while receiving JSON events. `Metadata.timestamp_unit` is `ms`.
By default, events contain `timestamp_clock: "audio"` and an integer
`timestamp_ms` relative to input start. Before the first packet, the client
may send `{"type":"AudioClock","epoch_ms":0,"pre_skip_ms":6}` to account for
Opus encoder delay. Set `epoch_ms` to the Unix time of the first captured
frame for live input. In that case the server returns `timestamp_clock: "unix"`.
End the upload with `CloseStream` and continue receiving until the server
closes. `Transcript`, `Diarization` and `TurnEnd` retain their existing turn
IDs and metadata.

The receiver uses the shared model cache. `ailo/artifact.h` provides the same
download and cache operations for other file formats, with SHA-256 required
for remote artifacts. For punctuation, supply `punctuation_model` (MNN) and
`punctuation_vocabulary` (GGUF) sources and set `enable_punctuation`. The
receiver acquires both. For turns containing unspaced Han, kana or Thai,
the receiver streams the recognizer's text directly. The upstream Horizon
checkpoint is ONNX and JSON. The bundled conversion script below prepares the
files for publishing.

`ailo/audio_capture.h` reads the default microphone or the monitor of the
default PipeWire playback sink in the same format. The bounded capture queue
reports overruns to its reader. The desktop session supplies routing policy.
The macOS CPU SDK accepts caller-supplied PCM. The native macOS test suite
feeds recorded audio into both recognizers. Microphone and playback capture
require a separate Core Audio implementation.

Each target appends punctuated fragments to stdout as you speak. Every
emitted byte stays fixed. Ctrl+C flushes pending words without adding a newline.
After 1.25 seconds of detected silence, Silero closes pending text and the
recognizer starts with fresh caches on the same audio stream.

| Input | Parakeet Realtime 120M (English) | Nemotron 3.5 Streaming 0.6B (multilingual) |
| --- | --- | --- |
| Microphone | `make dictation-parakeet` | `make dictation-nemotron` |
| Desktop mix | `make dictation-parakeet-mix` | `make dictation-nemotron-mix` |
| Microphone with speaker labels | `make dictation-parakeet-mic-diarization` | `make dictation-nemotron-mic-diarization` |
| Desktop mix with speaker labels | `make dictation-parakeet-mix-diarization` | `make dictation-nemotron-mix-diarization` |

Nemotron supplies its own punctuation and detects the language by default.
Set `DICTATION_LANGUAGE` for a known locale. Both families accept
`DICTATION_BACKEND=vulkan`. The original `dictation`, `dictation-mix`,
`dictation-mic-diarization`, and `dictation-mix-diarization` select Parakeet.

```sh
make dictation-nemotron-mix DICTATION_LANGUAGE=sv-SE DICTATION_BACKEND=vulkan
```

`dictation-mix` hears apps routed to the default audio output. The
`-diarization` targets label speakers and look for `nemotron-3-diarization-q8_0.gguf`
under `build/` and `build/asr-investigation/`. `DICTATION_DIARIZATION` selects a
different model path. The CLI labels speakers `[P1]`, `[P2]`, and so on.
The CPU diarizer tracks speakers across pauses and reports
overlap. The [Nemotron 3 Diarization weights](https://huggingface.co/mudler/parakeet-cpp-gguf/blob/07a08a3a405d20c5434b9a1442f6e6cf571f57ad/nemotron-3-diarization-q8_0.gguf) use
[OpenMDW-1.1](https://openmdw.ai/license/1-1/). Set `DICTATION_DIARIZATION=`,
`DICTATION_PUNCTUATION=`, or `DICTATION_VAD=` to disable each feature.

The targets use the `x86_64-linux-gnu-release` example and prepared local
models. Set `PRESET` to select another build. Put the Parakeet Realtime 120M
Q8 GGUF at `build/realtime_eou_120m-v1-q8_0.gguf` and the punctuation assets
in `build/punctuation`, or set `DICTATION_MODEL` and
`DICTATION_PUNCTUATION` to their locations. The target also finds the
prepared assets under `build/asr-investigation`. Punctuation runs on CPU.
[Parakeet GGUF](https://huggingface.co/mudler/parakeet-cpp-gguf#realtime_eou_120m-v1)

Nemotron looks for `localai-nemotron-3.5-asr-streaming-0.6b-q8_0.gguf`
under the same directories. `DICTATION_MODEL` selects a different path.

Place the MIT-licensed Silero VAD GGUF at `build/silero-vad-f32.gguf`,
or set `DICTATION_VAD` to its path. The target also checks the prepared copy
under `build/asr-investigation`. [Silero VAD GGUF](https://huggingface.co/mudler/parakeet-cpp-gguf/blob/07a08a3a405d20c5434b9a1442f6e6cf571f57ad/silero-vad-f32.gguf)

Prepare the punctuation assets once with `scripts/convert_speech_punctuation.py`.
It uses NumPy, ONNX, and the pinned llama.cpp `gguf-py` module. Its inputs are
`onnx/model_quantized.onnx` and `tokenizer.json` from the Apache-2.0 release.
[Horizon Labs checkpoint](https://huggingface.co/Horizon-Labs/multilingual-punctuation-truecase-small/tree/a527b62e5a3e16de7e316f03234c99422b1c8814)

```sh
python3 scripts/convert_speech_punctuation.py model_quantized.onnx tokenizer.json build/punctuation
mnnconvert -f ONNX --modelFile build/punctuation/punctuation.onnx \
  --MNNModel build/punctuation/punctuation.mnn --bizCode AILO_PUNCTUATION
```

For trained CTest runs, set `AILO_SPEECH_TEST_MODEL` and
`AILO_SPEECH_TEST_PCM` (the JFK clip as raw float PCM). Setting
`AILO_SPEECH_TEST_WAV` also exercises the example with an isolated PipeWire
session and virtual input.
Set `AILO_SPEECH_TEST_EOU_MODEL` to the Realtime 120M GGUF and
`AILO_SPEECH_TEST_PUNCTUATION` to the prepared directory to test dictation.
Set `AILO_SPEECH_TEST_VAD` to exercise silence endpoints.
Set `AILO_SPEECH_TEST_DIARIZATION` and `AILO_SPEECH_TEST_TURNS_PCM` to test
speaker turns with Parakeet's `two_speakers.wav` converted to float PCM.

## Remote dictation

`ailo_remote_transcription_new` is the C89 client for a remote `/v1/listen`
service. It uses verified WSS and forwards the same typed transcript, speaker
and turn events as local Opus transcription. Select caller PCM, default
microphone or default playback monitor in its config.

Set `AILO_SERVER_URL` to the full `wss://HOST/v1/listen` URL and
`AILO_API_KEY` to the Bearer token. Use `make dictation-remote-mic` or
`make dictation-remote-mix`. The corresponding `-diarization` targets display
speaker labels when the server enables diarization. `AILO_CA_FILE` selects
an optional TLS trust file. Cold setup has a five-minute deadline by default.
`AILO_REMOTE_TIMEOUT_MS` overrides the client's startup and I/O deadlines.
Ctrl+C flushes and closes the stream.
