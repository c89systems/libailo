#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
example=$1
model=$2
wav=$3
work=$(mktemp -d "$4/pipewire-example.XXXXXXXX")
server= manager= loopback= listener=
cleanup() {
  for pid in "$listener" "$loopback" "$manager" "$server"; do
    if [[ -n "$pid" ]]; then
      kill "$pid" 2>/dev/null || :
      wait "$pid" 2>/dev/null || :
    fi
  done
}
trap cleanup EXIT
trap 'exit 1' HUP INT TERM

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
pw-loopback --name ailo-fixture --channels 1 --channel-map '[ MONO ]' \
  --capture-props 'media.class=Audio/Sink node.name=ailo-fixture-sink' \
  --playback-props 'media.class=Audio/Source node.name=ailo-fixture-source' \
  >"$work/loopback.log" 2>&1 &
loopback=$!
arguments=("$model")
if [[ -n ${6:-} ]]; then
  arguments+=(--punctuation "$6/punctuation.mnn" "$6/vocab.gguf")
fi
if [[ ${5:-cpu} == vulkan ]]; then
  arguments+=(--vulkan)
fi
"$example" "${arguments[@]}" >"$work/transcript" 2>"$work/listener.log" &
listener=$!

# Wait for policy to connect the source to the build-only example.
ready=false
for ((i=0; i<100; ++i)); do
  if pw-link -l 2>/dev/null | grep -F 'ailo-default-input:' > /dev/null; then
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
# Overdrive the float stream so capture must handle peaks above full scale.
timeout 20 pw-play --volume=4.0 --target ailo-fixture-sink "$wav"
for ((i=0; i<40; ++i)); do
  if grep -qi 'what you can do for your country' "$work/transcript"; then
    break
  fi
  kill -0 "$listener" || { cat "$work/listener.log" >&2; exit 1; }
  sleep 0.1
done
if [[ -n ${6:-} ]]; then
  # A finalized, punctuated utterance must arrive while capture is open.
  grep -qF 'And so, my fellow Americans,' "$work/transcript"
  grep -qF 'Ask what you can do for your country.' "$work/transcript"
fi
kill -INT "$listener"
wait "$listener" || { cat "$work/listener.log" >&2; exit 1; }
listener=
cat "$work/transcript"
grep -qi 'what you can do for your country' "$work/transcript"
if [[ -n ${6:-} ]]; then
  cmp <(printf '%s\n' 'And so, my fellow Americans, ask not what your country can do for you. Ask what you can do for your country.') "$work/transcript"
fi
