#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
example=$1
models=$2
work=$(mktemp -d "$3/tts-pipewire.XXXXXXXX")
mode=$4
server= manager= recorder= speaker=
cleanup() {
  for pid in "$speaker" "$recorder" "$manager" "$server"; do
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
sink='{ factory.name = support.null-audio-sink node.name = tts-fixture-sink media.class = Audio/Sink audio.position = [ FL FR ] object.linger = true }'
pw-cli create-node adapter "$sink" >"$work/sink.log" 2>&1
properties='{ stream.capture.sink = true node.name = tts-fixture-recorder }'
record_args=(--raw --rate 24000 --channels 1 --format s16 --latency 20ms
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
if [[ "$mode" == tty ]]; then
  mkfifo "$work/keys"
  exec 3<>"$work/keys"
  printf -v command ' %q' "$example" "${assets[@]}"
  SHELL=$(command -v bash) script -qefc "exec$command" /dev/null \
    <"$work/keys" 3>&- >"$work/example.log" 2>&1 &
  speaker=$!
  for ((i=0; i<60; ++i)); do
    if grep -Fq 'Type to speak.' "$work/example.log"; then break; fi
    kill -0 "$speaker"
    sleep 0.05
  done
  grep -Fq 'Type to speak.' "$work/example.log"
  rg -qF $'\033[?2004h' "$work/example.log"
  # A newline in a short pasted prefix must leave the model turn open.
  printf '\033[200~Good\n' >&3
  sleep 1.5
  od -An -v -t d2 "$work/monitor.pcm" |
    awk '{ for (i=1; i<=NF; ++i) if ($i > 128 || $i < -128) exit 1 }' ||
    { printf 'Pasted newline finished a turn\n' >&2; exit 1; }
  prefix='morning. I hope you can hear every word I am '
  for ((i=0; i<${#prefix}; ++i)); do
    printf '%s' "${prefix:i:1}" >&3
    sleep 0.10
  done
  # Give the open turn more than one native text window, since the first
  # synthesized window can include a quiet lead-in.
  heard=false
  for ((i=0; i<40; ++i)); do
    if od -An -v -t d2 "$work/monitor.pcm" |
      awk '{ for (i=1; i<=NF; ++i) if ($i > 128 || $i < -128) ++n }
           END { exit (n < 2000) }'; then
      heard=true
      break
    fi
    kill -0 "$speaker"
    sleep 0.10
  done
  "$heard" || { printf 'No speech before Enter\n' >&2; cat "$work/example.log" >&2; exit 1; }
  printf 'saying.\033[201~\nThis is the next turn.\004' >&3
  exec 3>&-
  wait "$speaker" || { cat "$work/example.log" >&2; exit 1; }
  speaker=
  rg -qF $'\033[?2004l' "$work/example.log"
else
  {
    printf '%s' "Good morning. This is a playback test for"
    sleep 0.6
    printf '%s\n' " streaming text to speech through PipeWire."
  } | "$example" "${assets[@]}" 2>"$work/example.log" ||
    { cat "$work/example.log" "$work/record.log" >&2; exit 1; }
fi

# pw-record's exit status varies with the raw-output termination path.
# Assess the whole playback through drain, including gaps between chunks.
kill -INT "$recorder"
wait "$recorder" || :
recorder=
od -An -v -t d2 "$work/monitor.pcm" |
  awk -v mode="$mode" '{
    for (i=1; i<=NF; ++i) {
      ++position;
      if ($i > 128 || $i < -128) {
        ++audible;
        if (last && position - last > gap) gap = position - last;
        last = position;
      }
    }
  }
  END {
    printf "%d audible samples, longest interior quiet interval %.3f s\n",
           audible, gap / 24000;
    exit (audible < 12000 || (mode == "realtime" && gap > 28800));
  }'
