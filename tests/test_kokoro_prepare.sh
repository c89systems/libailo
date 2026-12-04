#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
example=$1
reference=$2
upstream=$3
lexicons=$4
probe=${6:-}
work=$(mktemp -d "$5/kokoro-native.XXXXXXXX")
server=
cleanup() {
  if [[ -n "$server" ]]; then kill -TERM "$server" 2>/dev/null || :; wait "$server" || :; fi
  rm -rf -- "$work"
}
trap cleanup EXIT

root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
source "$root/tests/kokoro_fixture.sh"
python3 "$root/scripts/generate_kokoro_layout.py" "$upstream/kokoro-v1_0.pth" \
  "$upstream/config.json" "$upstream/voices/af_heart.pt" "$lexicons" "$work/layout.inc"
cmp "$work/layout.inc" "$root/src/ailo_kokoro_layout.inc"

export TTS_CACHE_DIR="$work/cache" TTS_OFFLINE=1
if "$example" --prepare >"$work/missing.log" 2>&1; then
  printf 'Offline model preparation unexpectedly succeeded with an empty cache\n' >&2
  exit 1
fi

ailo_test_kokoro_assets "$TTS_CACHE_DIR" "$upstream" "$lexicons"

if [[ -n "$probe" ]]; then
  model=$("$probe" "$TTS_CACHE_DIR")
else
  model=$("$example" --prepare)
fi
cmp "$model" "$reference"
[[ -n $(find "$TTS_CACHE_DIR/models" -name kokoro-v1_0.pth -type f -print -quit) ]]
mv "$TTS_CACHE_DIR/models" "$work/raw"
derived=${model%/*}
rm -- "$derived/.ailo-kokoro.lock"
chmod 0500 "$derived"
result=$("$example" --prepare) || :
chmod 0700 "$derived"
[[ "$result" == "$model" && ! -e "$derived/.ailo-kokoro.lock" ]]
printf 'Hello world. This is native Kokoro.\n' |
  "$example" --default af_heart "$work/default.wav"
printf 'Hello world. This is native Kokoro.\n' |
  "$example" "$reference" af_heart "$work/reference.wav"
cmp "$work/default.wav" "$work/reference.wav"
[[ $(wc -c <"$work/default.wav") -gt 24000 ]]

# An offline repair without source assets fails without replacing the entry.
truncate -s 64 "$model"
if "$example" --prepare >"$work/corrupt.log" 2>&1; then
  printf 'A truncated prepared model was unexpectedly accepted\n' >&2
  exit 1
fi
[[ $(wc -c <"$model") == 64 ]]
rg -Fq 'Cached Kokoro weights are missing in offline mode' "$work/corrupt.log"
mv "$work/raw" "$TTS_CACHE_DIR/models"
[[ $("$example" --prepare) == "$model" ]]
cmp "$model" "$reference"

# Alter payload bytes without changing the model size, header, or manifest.
size=$(wc -c <"$model")
printf 'fixture corruption' | dd of="$model" bs=1 seek="$((size - 18))" conv=notrunc status=none
[[ $(wc -c <"$model") == "$size" ]]
if cmp -s "$model" "$reference"; then
  printf 'The payload fixture failed to change the model\n' >&2
  exit 1
fi
[[ $("$example" --prepare) == "$model" ]]
cmp "$model" "$reference"

if [[ -n "$probe" ]]; then
  # Discarded shared-cache files must be left intact during online repair.
  voice=$(find "$TTS_CACHE_DIR/models" -name af_heart.pt -type f -print -quit)
  wheel=$(find "$TTS_CACHE_DIR/models" -name misaki-0.9.4-py3-none-any.whl -type f -print -quit)
  printf 'damaged voice\n' >"$voice"
  printf 'damaged lexicons\n' >"$wheel"
  truncate -s 64 "$model"
  if "$example" --prepare >"$work/corrupt-assets.log" 2>&1; then
    printf 'Damaged cached voice was unexpectedly accepted offline\n' >&2
    exit 1
  fi
  rg -Fq 'Model SHA-256 mismatch' "$work/corrupt-assets.log"
  [[ $(wc -c <"$model") == 64 ]]

  source "$root/tests/tls_fixture.sh"
  ailo_test_tls "$work"
  python3 "$root/tests/kokoro_asset_fixture.py" "$work" \
    "$upstream/voices/af_heart.pt" "$lexicons" >"$work/asset-server.log" 2>&1 &
  server=$!
  for ((attempt=0; attempt<100; ++attempt)); do
    [[ ! -s "$work/port" ]] || break
    kill -0 "$server" || break
    sleep 0.02
  done
  read -r port <"$work/port"
  [[ $(NO_PROXY=localhost no_proxy=localhost \
    "$probe" "$TTS_CACHE_DIR" "https://localhost:$port" "$work/ca.pem") == "$model" ]]
  cmp "$model" "$reference"
  grep -Fxq 'damaged voice' "$voice"
  grep -Fxq 'damaged lexicons' "$wheel"
  kill -TERM "$server"
  wait "$server" || :
  server=
fi

# Offline repair must still reject a damaged shared checkpoint.
checkpoint=$(find "$TTS_CACHE_DIR/models" -name kokoro-v1_0.pth -type f -print -quit)
printf 'damaged fixture weights\n' >"$checkpoint"
truncate -s 64 "$model"
if "$example" --prepare >"$work/corrupt-weights.log" 2>&1; then
  printf 'Damaged cached weights were unexpectedly accepted offline\n' >&2
  exit 1
fi
rg -Fq 'Model SHA-256 mismatch' "$work/corrupt-weights.log"
[[ $(wc -c <"$model") == 64 ]]
