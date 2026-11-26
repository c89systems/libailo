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

With examples enabled, run `ailo_transcribe_example MODEL.gguf [--vulkan]`
from the build directory. It prints English transcript text to stdout.
Ctrl+C stops capture and flushes pending speech before exiting. The SDK
includes the example source.

Parakeet Realtime 120M provides lower-latency English text without punctuation
or capitalization. [Download the GGUF](https://huggingface.co/mudler/parakeet-cpp-gguf#realtime_eou_120m-v1).

For trained CTest runs, set `AILO_SPEECH_TEST_MODEL` and
`AILO_SPEECH_TEST_PCM` (the JFK clip as raw float PCM). Setting
`AILO_SPEECH_TEST_WAV` also exercises the example with an isolated PipeWire
session and virtual input.
