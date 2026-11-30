#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail

mode=$1
example="build/$PRESET/ailo_synthesize_example"
if [[ ! -x "$example" ]]; then scripts/build.sh --preset "$PRESET"; fi
if [[ "$mode" == tts-download ]]; then exec "$example" --prepare; fi

model=${TTS_MODEL:---default}
voice=${TTS_VOICE:-af_heart}
if [[ -n ${TTS_TEXT:-} ]]; then
  printf '%s\n' "$TTS_TEXT" | "$example" "$model" "$voice"
else
  exec "$example" "$model" "$voice"
fi
