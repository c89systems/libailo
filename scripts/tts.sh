#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail

mode=$1
build="build/$PRESET"
cache_root=${TTS_CACHE_DIR:-${XDG_CACHE_HOME:-${HOME:?}/.cache}/ailo}
prepared="$cache_root/derived/kokoro-v1.0-vox-v0.19.5-misaki-0.9.4"
default_model="$prepared/af_heart-bf16.tmod"

fail() {
  printf 'tts: %s\n' "$1" >&2
  exit 1
}

require_example() {
  [[ -x "$1" ]] || fail "build the examples with make build PRESET=$PRESET"
}

acquire() {
  "$build/ailo_model_cache_example" --artifact --repo hexgrad/Kokoro-82M \
    --revision f3ff3571791e39611d31c381e3a41a3af07b4987 \
    --file "$1" --sha256 "$2" --cache "$cache_root" --download
}

if [[ "$mode" == tts-download ]]; then
  if [[ -s "$default_model" ]]; then
    printf '%s\n' "$default_model"
    exit
  fi
  require_example "$build/ailo_model_cache_example"
  [[ -r "$build/tts-converter.path" ]] || fail "build the examples with make build PRESET=$PRESET"
  read -r converter < "$build/tts-converter.path"
  python=${TTS_PYTHON:-python3}
  "$python" -c 'import numpy, torch' ||
    fail "preparing Kokoro requires a Python 3.10+ environment with NumPy and PyTorch. Set TTS_PYTHON to its interpreter."
  weights=$(acquire kokoro-v1_0.pth 496dba118d1a58f5f3db2efc88dbdc216e0483fc89fe6e47ee1f2c53f18ad1e4)
  config=$(acquire config.json 5abb01e2403b072bf03d04fde160443e209d7a0dad49a423be15196b9b43c17f)
  voice=$(acquire voices/af_heart.pt 0ab5709b8ffab19bfd849cd11d98f75b60af7733253ad0d67b12382a102cb4ff)

  mkdir -p "$prepared"
  work=$(mktemp -d "$prepared/.prepare.XXXXXXXX")
  trap 'rm -rf -- "$work"' EXIT
  trap 'exit 1' HUP INT TERM
  mkdir "$work/lexicons" "$work/voices"
  ln -s "$voice" "$work/voices/af_heart.pt"
  curl -fsSL --retry 3 -o "$work/misaki.whl" \
    https://files.pythonhosted.org/packages/82/ec/0ee4110ddb54278b8f21c40a140370ae8f687036c4edf578316602697c56/misaki-0.9.4-py3-none-any.whl
  (cd "$work" && printf '%s  misaki.whl\n' 90e2eeb169786c014c429e5058d2ea6bcd02d651f2a24450ba6c9ffc0f8da15a | sha256sum -c >&2)
  unzip -jq "$work/misaki.whl" misaki/data/us_gold.json misaki/data/us_silver.json \
    misaki/data/gb_gold.json misaki/data/gb_silver.json -d "$work/lexicons"
  # Publish only after conversion succeeds so playback sees a complete model.
  PYTHONDONTWRITEBYTECODE=1 PYTHONPATH="$converter" "$python" -m vox.build_kokoro \
    --config "$config" --ckpt "$weights" --voices "$work/voices" --dtype bf16 \
    --lexicons "$work/lexicons" -o "$work/model.tmod"
  mv -f -- "$work/model.tmod" "$default_model"
  printf '%s\n' "$default_model"
  exit
fi

example="$build/ailo_synthesize_example"
require_example "$example"
model=${TTS_MODEL:-$default_model}
if [[ ! -s "$model" || ! -r "$model" ]]; then
  fail "cannot read $model. Run make tts-download or set TTS_MODEL to a prepared Kokoro .tmod."
fi
voice=${TTS_VOICE:-af_heart}
if [[ -n ${TTS_TEXT:-} ]]; then
  printf '%s\n' "$TTS_TEXT" | "$example" "$model" "$voice"
else
  exec "$example" "$model" "$voice"
fi
