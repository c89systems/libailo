#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
example=$1
models=$2
work=$(mktemp -d "$3/tts-pipewire.XXXXXXXX")
server= manager= recorder=
cleanup() {
  for pid in "$recorder" "$manager" "$server"; do
    if [[ -n "$pid" ]]; then
      kill "$pid" 2>/dev/null || :
      wait "$pid" 2>/dev/null || :
    fi
  done
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

export XDG_RUNTIME_DIR="$work" XDG_STATE_HOME="$work/state" XDG_CONFIG_HOME="$work/config"
export PIPEWIRE_RUNTIME_DIR="$work" PIPEWIRE_REMOTE=pipewire-0

pipewire >"$work/server.log" 2>&1 &
server=$!
for ((i=0; i<60; ++i)); do
  [[ ! -S "$work/pipewire-0" ]] || break
  sleep 0.05
done
[[ -S "$work/pipewire-0" ]]

wireplumber --profile=policy >"$work/manager.log" 2>&1 &
manager=$!
sink='{ factory.name = support.null-audio-sink node.name = tts-fixture-sink media.class = Audio/Sink audio.position = [ MONO ] object.linger = true }'
pw-cli create-node adapter "$sink" >"$work/sink.log" 2>&1
properties='{ stream.capture.sink = true node.name = tts-fixture-recorder }'
record_args=(--raw --rate 24000 --channels 1 --format s16 --sample-count 144000
             --target tts-fixture-sink -P "$properties")
pw-record "${record_args[@]}" "$work/monitor.pcm" >"$work/record.log" 2>&1 &
recorder=$!
for ((i=0; i<80; ++i)); do
  if pw-link -l 2>/dev/null | grep -F 'tts-fixture-recorder:' >/dev/null; then
    break
  fi
  kill -0 "$recorder"
  sleep 0.1
done
pw-link -l | grep -F 'tts-fixture-recorder:'

assets=("$models/vibevoice-realtime-0.5B-q8_0.gguf" "$models/qwen2-vocab.gguf"
        "$models/voice-en-Carter_man.gguf")
{
  printf '%s' "Good morning. This is a playback test for"
  sleep 0.6
  printf '%s\n' " streaming text to speech through PipeWire."
} | "$example" "${assets[@]}" 2>"$work/example.log" ||
  { cat "$work/example.log" "$work/record.log" >&2; exit 1; }

# pw-record's exit status varies with the raw-output termination path.
# Assert the delivered byte count and signal from the monitor instead.
wait "$recorder" || :
recorder=
[[ $(wc -c <"$work/monitor.pcm") -ge 192000 ]] ||
  { cat "$work/record.log" >&2; exit 1; }
od -An -v -t d2 "$work/monitor.pcm" |
  awk '{ for (i=1; i<=NF; ++i) if ($i > 128 || $i < -128) ++audible }
       END { printf "%d audible samples on the PipeWire monitor\n", audible;
             exit (audible < 12000) }'
