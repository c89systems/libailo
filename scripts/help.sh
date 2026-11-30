#!/usr/bin/env bash
set -euo pipefail
cat <<'HELP'
deps [DEPENDENCY=name] [TARGET=id]  Acquire verified pinned components.
gpu-tools                        Build pinned host shader tools and matching Mesa generators.
test-gpu-tools                   Verify real shader compilation and invalid-input failures.
gpu-deps [TARGET=id]              Build static libdrm core/amdgpu with pinned Bootlin.
test-gpu-deps [TARGET=id]         Check relocated static dependency linkage (no GPU needed).
test-static-mesa [TARGET=id]      Build/check static RADV/ANV, common archives and relocation.
test-static-vulkan [TARGET=id]    Check built-in dispatch and absence of external loading.
build [PRESET=name]                Build through serialized Bash/CMake drivers.
                                  PRESET=library excludes Python test/tool checks.
build-debug                       Build default Vulkan+CPU configuration.
build-release                     Build native release configuration.
test [PRESET=name]                 Run deterministic CTest checks.
test-debug                        Run debug checks.
test-install-tree                 Verify relocated CMake/pkg-config C/C++ consumers.
test-foundation-matrix            Verify static/shared libffi and collection SDKs on four Linux targets.
clean                             Remove build/, dist/ and local .cache/; preserve global cache.
print-release-version             Read exact lightweight tag/candidate/archive version.
lua-build [PRESET=cpu|debug]       Build Lua receiver against installed shared ABI.
lua-test [PRESET=cpu|debug]        Test installed Lua receiver and pslog interop.
lua-valgrind                     Run the full CPU inference/ownership Valgrind suite.
package-lua                      Package separate Lua source, rockspec and source rock.
package-source                   Require an exact release tag and complete facade, then archive.
test-source-archive               Check development source archive staging/rejection/determinism.
package-source-smoke SOURCE_ARCHIVE=path
                                 Reconstruct a source archive without VCS state (CPU build).
package [PRESET=name]             Require exact tag/full facade, then stage a stripped SDK.
package-checksums ARTIFACT_DIRECTORY=path ARTIFACT_VERSION=X.Y.Z ARTIFACT_LIST=path
                                 Write the sole checksum manifest from explicit artifact names.
package-verify CHECKSUM_MANIFEST=path
                                 Verify every checksum-listed source/SDK archive.
release-matrix                   Build and verify four Linux SDKs, the Apple Silicon SDK, and the static musl server locally.
valgrind                          Check native executables (requires Valgrind).
valgrind-model                    Check static/shared GGUF inference in the native CPU build.
valgrind-acquisition              Check C89 model cache and TLS transport ownership.
inference-smoke-vulkan            Require GGUF decode on a real Vulkan device.
test-vulkan-memory [GPU_MEMORY_RUNS=100]
                                 Require exact shared-memory isolation on a real GPU.
test-openai-agent [PRESET=name]    Verify Codex turns/tools, remote compaction and opaque replay.
test-openai-inference [PRESET=x86_64-linux-gnu-release] [INFERENCE_ACQUIRE=offline|download]
                      [INFERENCE_BACKEND=cpu|vulkan]
                                 Run trained text/media serving and Codex CTest acceptance.
                                 Native musl also checks static ELF and runtime file/process traces.
test-scalar-matrix                 Run scalar/bridge checks on four Linux targets.
                                  Cross execution requires qemu-arm/aarch64.
example-smoke-local                Build and exercise local C89 examples.
tts [TTS_TEXT='...']               Speak English with Kokoro on the selected PipeWire output.
tts-download                     Prepare Kokoro in the shared model cache.
dictation-parakeet                Start English dictation with prepared local models.
dictation-nemotron                Start multilingual dictation with language autodetection.
                                  Both accept -mic, -mix, -mic-diarization, and -mix-diarization.
                                  Set DICTATION_BACKEND=cpu|vulkan for either family.
                                  Set DICTATION_LANGUAGE=sv-SE to select Swedish with Nemotron.
dictation                         Short name for dictation-parakeet.
dictation-remote-{mic,mix}[-diarization]
                                 Send PipeWire audio to AILO_SERVER_URL using AILO_API_KEY.
upstream-inventory                Compare pinned public compiler AST declarations.
generate-native                   Regenerate tracked bindings from the AST inventory.
facade-coverage                   Require complete coverage of the pinned public C API.
format                            Format project C/C++ sources.
format-check                      Assert project formatting.
finalize-slice                    Format and run deterministic checks.
HELP
