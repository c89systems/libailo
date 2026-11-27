#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
example=$1
model=$2
wav=$3
work=$(mktemp -d "$4/pipewire-example.XXXXXXXX")
server= manager= loopback= listener= player=
cleanup() {
  for pid in "$player" "$listener" "$loopback" "$manager" "$server"; do
    if [[ -n "$pid" ]]; then
      kill "$pid" 2>/dev/null || :
      wait "$pid" 2>/dev/null || :
    fi
  done
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

fail_transcript() {
  printf '%s\n' "$1" >&2
  cat "$work/transcript" "$work/listener.log" >&2
  exit 1
}

# The fixture runs on a private socket with its own routing policy and state.
# It never reads or changes the workstation's microphone or default nodes.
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
arguments=("$model")
capture_node=ailo-default-input
if [[ ${8:-} == mix ]]; then
  # No source exists in this fixture. Speech can only come from the sink monitor.
  pw-cli create-node adapter '{ factory.name = support.null-audio-sink node.name = ailo-fixture-sink media.class = Audio/Sink audio.position = [ FL FR ] object.linger = true }' \
    >"$work/loopback.log" 2>&1
  arguments+=(--mix)
  capture_node=ailo-playback-mix
else
  pw-loopback --name ailo-fixture --channels 1 --channel-map '[ MONO ]' \
    --capture-props 'media.class=Audio/Sink node.name=ailo-fixture-sink' \
    --playback-props 'media.class=Audio/Source node.name=ailo-fixture-source' \
    >"$work/loopback.log" 2>&1 &
  loopback=$!
fi
if [[ -n ${6:-} ]]; then
  arguments+=(--punctuation "$6/punctuation.mnn" "$6/vocab.gguf")
fi
if [[ -n ${7:-} ]]; then
  arguments+=(--vad "$7")
fi
if [[ -n ${9:-} ]]; then
  arguments+=(--diarization "$9")
fi
if [[ ${5:-cpu} == vulkan ]]; then
  arguments+=(--vulkan)
fi
if [[ -n ${6:-} ]]; then
  # Give the example a narrow terminal on stderr and capture pure stdout.
  printf -v launch 'stty cols 42; printf "%%s\\n" "$$" > %q; exec' "$work/child.pid"
  printf -v command ' %q' "$example" "${arguments[@]}"
  printf -v output ' >%q' "$work/transcript"
  SHELL=$(command -v bash) script -qefc "$launch$command$output" /dev/null \
    </dev/null >"$work/listener.log" 2>&1 &
else
  "$example" "${arguments[@]}" >"$work/transcript" 2>"$work/listener.log" &
fi
listener=$!

# Wait for policy to connect the source to the build-only example.
ready=false
for ((i=0; i<100; ++i)); do
  if pw-link -l 2>/dev/null | grep -F "$capture_node:" > /dev/null; then
    ready=true
    break
  fi
  kill -0 "$listener" || { cat "$work/listener.log" >&2; exit 1; }
  sleep 0.1
done
if ! "$ready"; then
  cat "$work/listener.log" "$work/manager.log" "$work/loopback.log" >&2
  exit 1
fi
signal_target=$listener
utterances=1
volume=4.0
if [[ -n ${6:-} ]]; then
  read -r signal_target <"$work/child.pid"
  utterances=2
  volume=1.0
fi
sentence='And so[,.]? [^.!?]*for you[.!?] Ask what you can do for your country\.'
expected=
punctuated_preview='(And so|my fellow Americans|can do for you)[.,?!]'
if [[ -n ${9:-} ]]; then
  # The LibriSpeech fixture contains four alternating turns from two voices.
  utterances=1
  sentence='\[Person 1\] [^[]*quilter[^[]* \[Person 2\] [^[]*phoebe[^[]* \[Person 1\] [^[]*quilter[^[]* \[Person 2\] [^[]*phoebe[^[]*(\[Unknown speaker\] [^[]+)?'
  punctuated_preview='\[Person 1\] '
fi
for ((utterance=1; utterance<=utterances; ++utterance)); do
  expected+="${expected:+ }$sentence"
  # Overdrive the raw capture test. Exercise punctuation on clean speech.
  timeout 40 pw-play --volume="$volume" --target ailo-fixture-sink "$wav" &
  player=$!
  if [[ -n ${6:-} && $utterance == 1 ]]; then
    # Observe punctuation in the preview before the first utterance is
    # committed. A final alone would hide a regression to raw previews.
    for ((i=0; i<90; ++i)); do
      if grep -aEq "$punctuated_preview" "$work/listener.log" || ! kill -0 "$player" 2>/dev/null; then
        break
      fi
      sleep 0.1
    done
    if ! grep -aEq "$punctuated_preview" "$work/listener.log" || [[ -s "$work/transcript" ]] ||
      ! kill -0 "$player" 2>/dev/null; then
      fail_transcript 'Expected a punctuated preview during the first playback'
    fi
  fi
  wait "$player"
  player=
  for ((i=0; i<40; ++i)); do
    if [[ -n ${6:-} ]]; then
      grep -qixE "$expected" "$work/transcript" && break
    elif grep -qi 'what you can do for your country' "$work/transcript"; then
      break
    fi
    kill -0 "$listener" || { cat "$work/listener.log" >&2; exit 1; }
    sleep 0.1
  done
  if [[ -n ${6:-} ]]; then
    grep -qixE "$expected" "$work/transcript" ||
      fail_transcript "Expected $utterance punctuated utterances before shutdown"
  fi
done
kill -INT "$signal_target"
wait "$listener" || { cat "$work/listener.log" >&2; exit 1; }
listener=
cmp -s "$work/transcript" <(tr -d '\r\n' <"$work/transcript") ||
  fail_transcript 'Expected transcript without line breaks'
printf '%s\n' "$(cat "$work/transcript")"
if [[ -n ${6:-} ]]; then
  grep -qixE "$expected" "$work/transcript" ||
    fail_transcript 'Expected space-separated utterances on stdout'
  LC_ALL=C tr '\r' '\n' <"$work/listener.log" |
    LC_ALL=C awk '/^\033\[K/ && length(substr($0, 4)) >= 42 { exit 1 }'
else
  grep -qi 'what you can do for your country' "$work/transcript"
fi
