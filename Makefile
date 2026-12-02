.NOTPARALLEL:
package_preset := $(PRESET)
PRESET ?= debug
TARGET ?= x86_64-linux-gnu
DEPENDENCY ?=
.PHONY: help clean test-foundation-matrix deps build build-debug build-release test test-debug format format-check upstream-inventory finalize-slice valgrind valgrind-model valgrind-acquisition test-scalar-matrix example-smoke-local generate-native facade-coverage inference-smoke-vulkan test-install-tree print-release-version package-source package-source-smoke test-source-archive package package-checksums package-verify release-matrix
help:
	@scripts/help.sh
clean:
	cmake -E rm -rf build dist .cache
test-foundation-matrix:
	scripts/test_foundation_matrix.sh
print-release-version:
	@scripts/release_version.sh --override "$(AILO_VERSION_OVERRIDE)"
package-source:
	scripts/package_source.sh
package-source-smoke:
	scripts/test_release_from_source.sh "$(SOURCE_ARCHIVE)"
test-source-archive:
	scripts/test_source_archive.sh
package:
	scripts/package.sh $(if $(package_preset),--preset "$(package_preset)")
package-checksums:
	scripts/package_checksums.sh "$(ARTIFACT_DIRECTORY)" "$(ARTIFACT_VERSION)" "$(ARTIFACT_LIST)"
package-verify:
	scripts/verify_release_artifacts.sh "$(CHECKSUM_MANIFEST)"
release-matrix:
	scripts/run_release_matrix.sh
deps:
	scripts/deps.sh --target "$(TARGET)" --component "$(DEPENDENCY)"
.PHONY: gpu-deps test-gpu-deps
.PHONY: gpu-tools test-gpu-tools
gpu-tools:
	scripts/build-gpu-tools.sh
test-gpu-tools: gpu-tools
	cmake -P tests/test_gpu_tools.cmake
gpu-deps:
	scripts/build-gpu-deps.sh --target "$(TARGET)"
test-gpu-deps: gpu-deps
	cmake -DAILO_TARGET_ID="$(TARGET)" -P tests/test_gpu_deps.cmake
.PHONY: test-static-mesa
test-static-mesa:
	scripts/build-gpu-deps.sh --target "$(TARGET)" --component mesa
	cmake -DAILO_TARGET_ID="$(TARGET)" -P tests/test_static_mesa.cmake
.PHONY: test-static-vulkan
test-static-vulkan:
	scripts/build-gpu-deps.sh --target "$(TARGET)" --component vulkan-loader
	cmake -DAILO_TARGET_ID="$(TARGET)" -DAILO_STATIC_LOADER=ON -P tests/test_static_mesa.cmake
build:
	scripts/build.sh --preset "$(PRESET)"
build-debug:
	$(MAKE) build PRESET=debug
build-release:
	$(MAKE) build PRESET=x86_64-linux-gnu-release
test: build
	ctest --preset $(PRESET) --output-on-failure -j1
	case "$(PRESET)" in cpu|debug|x86_64-linux-gnu-release) scripts/lua.sh test "$(PRESET)" ;; esac
test-debug:
	$(MAKE) test PRESET=debug
test-install-tree: build
	scripts/test_install_tree.sh "$(PRESET)"
upstream-inventory:
	python3 scripts/upstream_inventory.py
format:
	scripts/format.sh
format-check:
	scripts/format.sh --check
finalize-slice: format test format-check
inference-smoke-vulkan: build
	scripts/test_model_vulkan.sh "$(PRESET)"
.PHONY: test-vulkan-memory
GPU_MEMORY_RUNS ?= 100
test-vulkan-memory: build
	bash scripts/test_vulkan_memory.sh "$(PRESET)" "$(GPU_MEMORY_RUNS)"
.PHONY: inference-smoke-media
MEDIA_BACKEND ?= cpu
MEDIA_ACQUIRE ?= offline
inference-smoke-media: build
	bash scripts/test_media_inference.sh "$(PRESET)" "$(MEDIA_BACKEND)" "$(MEDIA_ACQUIRE)"
.PHONY: test-openai-agent
test-openai-agent: build
	bash scripts/test_openai_agent.sh "$(PRESET)"
valgrind-model:
	scripts/test_model_memory.sh
valgrind-acquisition: build
	scripts/test_model_acquisition_memory.sh "$(PRESET)"
valgrind: build
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=definite --errors-for-leak-kinds=definite build/$(PRESET)/ailo_backend_test
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=definite --errors-for-leak-kinds=definite build/$(PRESET)/ailo_c89_policy
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_values_static
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_values_shared
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_integer_bridge
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_native_records
	GLIBC_TUNABLES=glibc.pthread.stack_cache_size=0 valgrind --child-silent-after-fork=yes --fair-sched=yes --suppressions=scripts/valgrind-libffi.supp --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_native_callbacks
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_native_storage
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_native_test
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_variadic_test
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_variadic_parity
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_macros_test
	valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all build/$(PRESET)/ailo_macros_parity
	scripts/test_model_acquisition_memory.sh "$(PRESET)"
	$(MAKE) valgrind-model
test-scalar-matrix:
	scripts/test_scalar_matrix.sh
example-smoke-local: build
	ctest --preset "$(PRESET)" --output-on-failure -j1 -L example-smoke
.PHONY: tts tts-download
tts tts-download: export PRESET = cpu-release
tts: override export TTS_TEXT := $(value TTS_TEXT)
tts tts-download:
	@bash scripts/tts.sh "$@"
dictation_modes := mic mix mic-diarization mix-diarization
dictation_parakeet := dictation dictation-mix dictation-mic-diarization dictation-mix-diarization \
  dictation-parakeet $(addprefix dictation-parakeet-,$(dictation_modes))
dictation_nemotron := dictation-nemotron $(addprefix dictation-nemotron-,$(dictation_modes))
dictation_targets := $(dictation_parakeet) $(dictation_nemotron)
.PHONY: $(dictation_targets)
$(dictation_targets): export PRESET = x86_64-linux-gnu-release
$(dictation_targets): export DICTATION_BACKEND ?= cpu
$(dictation_parakeet): export DICTATION_LANGUAGE ?= en-US
$(dictation_parakeet): export DICTATION_MODEL ?= $(firstword $(wildcard \
  build/realtime_eou_120m-v1-q8_0.gguf \
  build/asr-investigation/realtime_eou_120m-v1-q8_0.gguf) build/realtime_eou_120m-v1-q8_0.gguf)
$(dictation_parakeet): export DICTATION_PUNCTUATION ?= $(firstword $(foreach dir, \
  build/punctuation build/asr-investigation/pnc-qualified, \
  $(if $(and $(wildcard $(dir)/punctuation.mnn),$(wildcard $(dir)/vocab.gguf)),$(dir))) build/punctuation)
$(dictation_nemotron): export DICTATION_LANGUAGE ?= auto
$(dictation_nemotron): export DICTATION_MODEL ?= $(firstword $(wildcard \
  build/localai-nemotron-3.5-asr-streaming-0.6b-q8_0.gguf \
  build/asr-investigation/localai-nemotron-3.5-asr-streaming-0.6b-q8_0.gguf) build/localai-nemotron-3.5-asr-streaming-0.6b-q8_0.gguf)
$(dictation_nemotron): export DICTATION_PUNCTUATION ?=
$(dictation_targets): export DICTATION_VAD ?= $(firstword $(wildcard \
  build/silero-vad-f32.gguf build/asr-investigation/silero-vad-f32.gguf) build/silero-vad-f32.gguf)
$(filter-out %-diarization,$(dictation_targets)): export DICTATION_DIARIZATION ?=
$(filter %-diarization,$(dictation_targets)): export DICTATION_DIARIZATION ?= $(firstword $(wildcard \
  build/nemotron-3-diarization-q8_0.gguf \
  build/asr-investigation/nemotron-3-diarization-q8_0.gguf) build/nemotron-3-diarization-q8_0.gguf)
$(dictation_targets):
	@case "$$DICTATION_BACKEND" in \
	  cpu) set -- ;; \
	  vulkan) set -- --vulkan ;; \
	  *) printf 'dictation: DICTATION_BACKEND must be cpu or vulkan\n' >&2; exit 2 ;; \
	esac; \
	example="build/$$PRESET/ailo_transcribe_example"; \
	if [ ! -f "$$example" ] || [ ! -x "$$example" ]; then \
	  printf 'dictation: missing %s. Build the examples with make build PRESET=%s.\n' "$$example" "$$PRESET" >&2; \
	  exit 1; \
	fi; \
	case "$@" in *-mix|*-mix-diarization) set -- "$$@" --mix ;; esac; \
	[ -z "$$DICTATION_DIARIZATION" ] || set -- "$$@" --diarization "$$DICTATION_DIARIZATION"; \
	[ -z "$$DICTATION_VAD" ] || set -- "$$@" --vad "$$DICTATION_VAD"; \
	if [ -n "$$DICTATION_PUNCTUATION" ]; then \
		set -- "$$@" --punctuation "$$DICTATION_PUNCTUATION/punctuation.mnn" "$$DICTATION_PUNCTUATION/vocab.gguf"; \
	fi; \
	for file in "$$DICTATION_MODEL" "$$@"; do \
	  case "$$file" in --*) continue ;; esac; \
	  if [ ! -f "$$file" ] || [ ! -r "$$file" ]; then \
	    printf 'dictation: cannot read %s. See docs/speech.md for model setup.\n' "$$file" >&2; \
	    exit 1; \
	  fi; \
	done; \
	exec "$$example" "$$DICTATION_MODEL" "$$@" --language "$$DICTATION_LANGUAGE"
dictation_remote := dictation-remote-mic dictation-remote-mix \
  dictation-remote-mic-diarization dictation-remote-mix-diarization
.PHONY: $(dictation_remote)
$(dictation_remote): PRESET = cpu-release
$(dictation_remote):
	@if [ -z "$$AILO_SERVER_URL" ] || [ -z "$$AILO_API_KEY" ]; then \
	  printf 'Set AILO_SERVER_URL and AILO_API_KEY for remote dictation.\n' >&2; exit 2; \
	fi; \
	example="build/$(PRESET)/ailo_remote_transcribe_example"; \
	if [ ! -x "$$example" ]; then scripts/build.sh --preset "$(PRESET)" || exit; fi; \
	set --; \
	case "$@" in *-mix|*-mix-diarization) set -- "$$@" --mix ;; esac; \
	case "$@" in *-diarization) set -- "$$@" --diarization ;; esac; \
	exec "$$example" "$$@"
generate-native:
	python3 scripts/generate_native.py
facade-coverage:
	python3 scripts/generate_native.py --check --require-complete
.PHONY: lua-build lua-test lua-valgrind package-lua
lua-build:
	scripts/lua.sh build "$(PRESET)"
lua-test:
	scripts/lua.sh test "$(PRESET)"
lua-valgrind:
	scripts/lua.sh valgrind cpu
package-lua:
	scripts/package_lua.sh
.PHONY: test-openai-inference
INFERENCE_ACQUIRE ?= offline
INFERENCE_BACKEND ?= cpu
test-openai-inference: PRESET = x86_64-linux-gnu-release
test-openai-inference: build
	bash scripts/test_openai_inference.sh "$(PRESET)" "$(INFERENCE_ACQUIRE)" "$(INFERENCE_BACKEND)"
