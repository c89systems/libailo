# Live speech

`ailo/speech.h` accepts mono 16 kHz float PCM and emits UTF-8 transcript
deltas on the caller's thread. The engine keeps the encoder and RNN-T state
across chunks. Use one stream per utterance or continuous input and call
`finish` to flush its tail. CPU is the default. Vulkan can be requested
explicitly and uses the same Vulkan eligibility policy as RF-DETR.

The model is a caller-supplied, trusted cache-aware Parakeet GGUF, such as
LocalAI's [Nemotron 3.5 Streaming conversion](https://huggingface.co/mudler/parakeet-cpp-gguf#nemotron-35-asr-streaming-06b).
Nemotron's weights use [OpenMDW-1.1](https://openmdw.ai/license/1-1/).

`ailo/audio_capture.h` reads the PipeWire session's default input in the same
format. The bounded capture queue reports overruns to its reader. The client
and its capture modules are bundled, and the desktop session supplies the
socket and routing policy.

With examples enabled, run `ailo_transcribe_example` from the build directory.
For English dictation, use Parakeet Realtime 120M with the Horizon Labs
punctuation model. The terminal previews current words on stderr and writes
punctuated utterances to stdout as they finish. Ctrl+C flushes the last
utterance. [Parakeet GGUF](https://huggingface.co/mudler/parakeet-cpp-gguf#realtime_eou_120m-v1)

```sh
ailo_transcribe_example realtime_eou_120m-v1-q8_0.gguf \
  --punctuation punctuation.mnn vocab.gguf
```

Add `--vulkan` to select Vulkan for recognition. Punctuation runs on CPU.
Passing only a speech model uses the append-only text stream.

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
