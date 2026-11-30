#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
example=$1
reference=$2
upstream=$3
lexicons=$4
work=$(mktemp -d "$5/kokoro-native.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT

root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
python3 "$root/scripts/generate_kokoro_layout.py" "$upstream/kokoro-v1_0.pth" \
  "$upstream/config.json" "$upstream/voices/af_heart.pt" "$lexicons" "$work/layout.inc"
cmp "$work/layout.inc" "$root/src/ailo_kokoro_layout.inc"

export TTS_CACHE_DIR="$work/cache" TTS_OFFLINE=1
if "$example" --prepare >"$work/missing.log" 2>&1; then
  printf 'Offline model preparation unexpectedly succeeded with an empty cache\n' >&2
  exit 1
fi

model_key=$(printf '%s\0%s' hexgrad/Kokoro-82M f3ff3571791e39611d31c381e3a41a3af07b4987 | sha256sum)
wheel_key=$(printf '%s\0%s' hexgrad/misaki 0.9.4-pypi | sha256sum)
model_cache="$TTS_CACHE_DIR/models/${model_key%% *}"
wheel_cache="$TTS_CACHE_DIR/models/${wheel_key%% *}"
mkdir -p "$model_cache/voices" "$wheel_cache"
cp --reflink=auto "$upstream/kokoro-v1_0.pth" "$model_cache/"
cp --reflink=auto "$upstream/voices/af_heart.pt" "$model_cache/voices/"
cp --reflink=auto "$lexicons" "$wheel_cache/misaki-0.9.4-py3-none-any.whl"

model=$("$example" --prepare)
cmp "$model" "$reference"
mv "$TTS_CACHE_DIR/models" "$work/raw"
[[ $("$example" --prepare) == "$model" ]]
printf 'Hello world. This is native Kokoro.\n' |
  "$example" --default af_heart "$work/default.wav"
printf 'Hello world. This is native Kokoro.\n' |
  "$example" "$reference" af_heart "$work/reference.wav"
cmp "$work/default.wav" "$work/reference.wav"
[[ $(wc -c <"$work/default.wav") -gt 24000 ]]

# A broken derived entry is preserved and reported.
truncate -s 64 "$model"
if "$example" --prepare >"$work/corrupt.log" 2>&1; then
  printf 'A truncated prepared model was unexpectedly accepted\n' >&2
  exit 1
fi
[[ $(wc -c <"$model") == 64 ]]
