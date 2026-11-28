#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
test=$1
model=$2
root=$(mktemp -d "$3/tts-cache.XXXXXXXX")
trap 'cmake -E rm -rf "$root"' EXIT

digest=$(sha256sum "$model")
digest=${digest%% *}
cache="$root/cache"
path=$("$test" --artifact "$cache" "$digest" path)
"$test" --artifact "$cache" "$digest" miss
[[ ! -e "$cache" ]]

mkdir -p "$(dirname "$path")"
cp -- "$model" "$path"
"$test" --artifact "$cache" "$digest" hit
wrong=0000000000000000000000000000000000000000000000000000000000000000
"$test" --artifact "$cache" "$wrong" mismatch
cmp -- "$model" "$path"
