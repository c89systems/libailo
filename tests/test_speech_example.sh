#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
example=$1
model=$2
wav=$3
diarization=${9:-}
mode=${11:-}
work=$(mktemp -d "$4/pipewire-example.XXXXXXXX")
if [[ "$mode" == *-drain ]]; then
  ffmpeg -nostdin -loglevel error -ss 0.45 -i "$wav" -t 1.55 "$work/short.wav"
fi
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

if [[ "$mode" == startup-disconnect ]]; then
  # With no session manager or source, capture can connect to the core but
  # cannot enter STREAMING. Disconnect once the reader proves it is waiting.
  "$example" --capture-startup-disconnect "$work/capture-ready" \
    >"$work/transcript" 2>"$work/listener.log" &
  listener=$!
  for ((i=0; i<80; ++i)); do
    [[ ! -f "$work/capture-ready" ]] || break
    kill -0 "$listener" || fail_transcript "Capture exited before startup"
    sleep 0.05
  done
  [[ -f "$work/capture-ready" ]] || fail_transcript "Capture startup timed out"
  kill "$server"
  wait "$server" || :
  server=
  wait "$listener" || fail_transcript "Capture did not report the disconnect"
  listener=
  exit 0
fi

wireplumber --profile=policy >"$work/manager.log" 2>&1 &
manager=$!
arguments=("$model")
if [[ ${11:-} == remote ]]; then arguments=(); fi
if [[ "$mode" == remote-drain ]]; then arguments=(--capture-drain); fi
if [[ "$mode" == local-drain ]]; then arguments=(--capture-drain "$model" "$7"); fi
if [[ "$mode" == tx ]]; then
  arguments=(tx --offline --model "$model" --vad-model "$7")
  if [[ -n "$diarization" ]]; then
    arguments+=(--diarization-model "$diarization")
  else
    arguments+=(--no-diarization)
  fi
fi
capture_node=ailo-default-input
if [[ ${8:-} == mix ]]; then
  # No source exists in this fixture. Speech can only come from the sink monitor.
  pw-cli create-node adapter '{ factory.name = support.null-audio-sink node.name = ailo-fixture-sink media.class = Audio/Sink audio.position = [ FL FR ] object.linger = true }' \
    >"$work/loopback.log" 2>&1
  arguments+=(--mix)
  capture_node=ailo-playback-mix
else
  if [[ "$mode" == tx ]]; then arguments+=(--mic); fi
  pw-loopback --name ailo-fixture --channels 1 --channel-map '[ MONO ]' \
    --capture-props 'media.class=Audio/Sink node.name=ailo-fixture-sink' \
    --playback-props 'media.class=Audio/Source node.name=ailo-fixture-source' \
    >"$work/loopback.log" 2>&1 &
  loopback=$!
fi
if [[ "$mode" == remote ]]; then
  if [[ -n ${9:-} ]]; then arguments+=(--diarization); fi
elif [[ "$mode" != *-drain && "$mode" != tx ]]; then
  if [[ -n ${6:-} ]]; then
    arguments+=(--punctuation "$6/punctuation.mnn" "$6/vocab.gguf")
  fi
  if [[ -n ${7:-} ]]; then
    arguments+=(--vad "$7")
  fi
  if [[ -n ${9:-} ]]; then
    arguments+=(--diarization "$9")
  fi
  if [[ -n ${10:-} ]]; then
    arguments+=(--language "${10}")
  fi
  if [[ ${5:-cpu} == vulkan ]]; then
    arguments+=(--vulkan)
  fi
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
if [[ "$mode" == tx ]]; then
  timeout 35 pw-play --target ailo-fixture-sink "$wav" &
  player=$!
  for ((i=0; i<120; ++i)); do
    if rg -iq 'quilter' "$work/transcript"; then break; fi
    kill -0 "$player" "$listener" 2>/dev/null ||
      fail_transcript 'Expected a JSON delta during PipeWire playback'
    sleep 0.1
  done
  rg -iq 'quilter' "$work/transcript" && kill -0 "$player" ||
    fail_transcript 'Expected a JSON delta during PipeWire playback'
  wait "$player"
  player=
  kill -INT "$listener"
  wait "$listener" || fail_transcript 'Transcription did not finish on SIGINT'
  listener=
  jq -e 'all(.[]; .timestamp_clock == "unix" and .timestamp_ms >= 1000000000000)
    and any(.[]; .type == "Final")
    and ([.[].text | select(.)] | join(" ") | ascii_downcase | test("quilter.*phoebe"))' \
    "$work/transcript" >/dev/null || fail_transcript 'Incomplete live JSON transcript'
  if [[ -n "$diarization" ]]; then
    jq -e '[.[].speaker_label] | index("P1") and index("P2")' \
      "$work/transcript" >/dev/null || fail_transcript 'Expected two live speaker labels'
  fi
  exit 0
fi
if [[ "$mode" == *-drain ]]; then
  timeout 5 pw-play --target ailo-fixture-sink "$work/short.wav"
  kill -INT "$listener"
  if ! wait "$listener"; then cat "$work/listener.log" >&2; exit 1; fi
  listener=
  if [[ "$mode" == local-drain ]]; then
    grep -qi 'quilter' "$work/transcript" || fail_transcript 'Expected queued speech at finish'
  fi
  exit 0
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
first_fragment='^And( so)?([,.?!]| )'
if [[ -n ${9:-} ]]; then
  # The LibriSpeech fixture contains four alternating turns from two voices.
  utterances=1
  sentence='\[P1\] [^[]*quilter[^[]* \[P2\] [^[]*phoebe[^[]* \[P1\] [^[]*quilter[^[]* \[P2\] [^[]*phoebe[^[]*(\[Unknown speaker\] [^[]+)?'
  first_fragment='^\[P1\] [^[]'
fi
matches_transcript() {
  if [[ "$mode" == remote && -n "$diarization" ]]; then
    # Capture timing can introduce an unassigned speaker marker between
    # words. Check the known speakers and text in order and compare the
    # original bytes separately for append-only delivery.
    sed 's/\[Unknown speaker\] //g' "$work/transcript" | grep -qixE "$expected"
  else
    grep -qixE "$expected" "$work/transcript"
  fi
}
for ((utterance=1; utterance<=utterances; ++utterance)); do
  expected+="${expected:+ }$sentence"
  # Overdrive the raw capture test. Exercise punctuation on clean speech.
  timeout 40 pw-play --volume="$volume" --target ailo-fixture-sink "$wav" &
  player=$!
  if [[ -n ${6:-} && $utterance == 1 ]]; then
    # Observe two committed prefixes during playback, then compare the
    # exact bytes with the transcript after subsequent turns and shutdown.
    for ((i=0; i<90; ++i)); do
      if grep -aiEq "$first_fragment" "$work/transcript" ||
        ! kill -0 "$player" 2>/dev/null; then
        break
      fi
      sleep 0.1
    done
    grep -aiEq "$first_fragment" "$work/transcript" && kill -0 "$player" 2>/dev/null ||
      fail_transcript 'Expected committed text on stdout during playback'
    cp "$work/transcript" "$work/first-prefix"
    for ((i=0; i<65; ++i)); do
      if [[ "$work/transcript" -nt "$work/first-prefix" ]] ||
        ! kill -0 "$player" 2>/dev/null; then
        break
      fi
      sleep 0.1
    done
    cp "$work/transcript" "$work/second-prefix"
    first_size=$(wc -c <"$work/first-prefix")
    second_size=$(wc -c <"$work/second-prefix")
    ((second_size > first_size)) && kill -0 "$player" 2>/dev/null ||
      fail_transcript 'Expected additional committed text while playback continues'
  fi
  wait "$player"
  player=
  for ((i=0; i<40; ++i)); do
    if [[ -n ${6:-} ]]; then
      matches_transcript && break
    elif grep -qi 'what you can do for your country' "$work/transcript"; then
      break
    fi
    kill -0 "$listener" || { cat "$work/listener.log" >&2; exit 1; }
    sleep 0.1
  done
  if [[ -n ${6:-} ]]; then
    matches_transcript ||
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
  matches_transcript ||
    fail_transcript 'Expected space-separated utterances on stdout'
  cmp -n "$first_size" "$work/first-prefix" "$work/transcript" &&
    cmp -n "$second_size" "$work/second-prefix" "$work/transcript" ||
    fail_transcript 'Committed transcript bytes changed'
  if grep -aFq $'\033' "$work/listener.log" || grep -aFq $'\033' "$work/transcript"; then
    fail_transcript 'Unexpected terminal control sequence'
  fi
else
  grep -qi 'what you can do for your country' "$work/transcript"
fi
