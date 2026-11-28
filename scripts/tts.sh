#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail

mode=$1
build="build/$PRESET"
model=vibevoice-realtime-0.5B-q8_0.gguf
case "${TTS_VOICE:-carter}" in
  carter) voice=voice-en-Carter_man.gguf
          voice_sha=b15cd8b9cae6ee2c3d20b0ee6e7bfe93f13489f8b63b6834e9bbf0dfabf6505a ;;
  emma) voice=voice-en-Emma.gguf
        voice_sha=8c96a15786835d73d0e3e7e37af668de6f93392e04de0ada33512ff83f6cc4ba ;;
  *) printf 'tts: choose TTS_VOICE=carter or TTS_VOICE=emma\n' >&2; exit 2 ;;
esac

require_example() {
  if [[ ! -x "$1" ]]; then
    printf 'tts: build the examples with make build PRESET=%s\n' "$PRESET" >&2
    exit 1
  fi
}

acquire() {
  "$cache" --artifact --repo mudler/vibevoice.cpp-models \
    --revision a67807e65e3002e187179a856e96043f75060bc9 \
    --file "$1" --sha256 "$2" "${options[@]}"
}

example="$build/ailo_synthesize_example"
cache="$build/ailo_model_cache_example"
vocab="$build/tts-qwen2-vocab.gguf"
dir=${TTS_MODEL_DIR:-}
if [[ "$mode" == tts ]]; then
  require_example "$example"
  if [[ -z "$dir" ]]; then
    for candidate in build/tts-models build/vibevoice-reference/models; do
      if [[ -r "$candidate/$model" && -r "$candidate/$voice" && -r "$candidate/qwen2-vocab.gguf" ]]; then
        dir=$candidate
        break
      fi
    done
  fi
fi

if [[ "$mode" == tts && -n "$dir" ]]; then
  model="$dir/$model"
  voice="$dir/$voice"
  vocab="$dir/qwen2-vocab.gguf"
else
  require_example "$cache"
  options=()
  [[ -z ${TTS_CACHE_DIR:-} ]] || options+=(--cache "$TTS_CACHE_DIR")
  [[ "$mode" != tts-download ]] || options+=(--download)
  if ! model=$(acquire "$model" 5251e3f0386d1056a90c61b6c7359a4775da44dd19402499bef1989c4b5c653a) ||
     ! voice=$(acquire "$voice" "$voice_sha"); then
    [[ "$mode" != tts ]] || printf 'tts: fetch missing assets with make tts-download TTS_VOICE=%s\n' "${TTS_VOICE:-carter}" >&2
    exit 1
  fi
fi

if [[ "$mode" == tts-download ]]; then
  printf '%s\n' "$model" "$voice"
  exit
fi
for asset in "$model" "$vocab" "$voice"; do
  if [[ ! -f "$asset" || ! -r "$asset" ]]; then
    printf 'tts: cannot read %s. See docs/tts.md for model setup.\n' "$asset" >&2
    exit 1
  fi
done
if [[ -n ${TTS_TEXT:-} ]]; then
  printf '%s\n' "$TTS_TEXT" | "$example" "$model" "$vocab" "$voice"
else
  exec "$example" "$model" "$vocab" "$voice"
fi
