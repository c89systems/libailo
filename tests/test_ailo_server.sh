#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
binary=$1
work=$(mktemp -d "$2/ailo-server.XXXXXXXX")
readelf=$3
model=$4
tts_model=${5:-}
server=
reader=
cleanup() {
  local status=$?
  if [[ -n "$reader" ]]; then
    kill -TERM "$reader" 2>/dev/null || :
    wait "$reader" || :
  fi
  if [[ -n "$server" ]]; then
    kill -TERM "$server" 2>/dev/null || :
    wait "$server" || :
  fi
  if ((status != 0)); then
    tail -45 "$work/server.log" >&2 || :
    if [[ -s "$work/body" ]]; then head -c 1024 "$work/body" >&2; fi
  fi
  rm -rf -- "$work"
}
trap cleanup EXIT

program_headers=$("$readelf" --program-headers "$binary")
dynamic=$("$readelf" --dynamic "$binary")
[[ "$program_headers" != *INTERP* && "$dynamic" != *NEEDED* ]]
"$binary" --help | rg -q 'ailo serve'

source "$(dirname "$0")/tls_fixture.sh"
ailo_test_tls "$work"
store="$work/auth"
"$binary" key init "$store"
alice=$("$binary" key issue "$store" alice)
bob=$("$binary" key issue "$store" bob)
[[ "$alice" && "$bob" && "$alice" != "$bob" ]]
opts=()
if [[ -n "$tts_model" ]]; then opts+=(--tts-model "$tts_model"); fi
"$binary" serve --port 0 --tls-cert "$work/cert.pem" --tls-key "$work/key.pem" \
  --auth-store "$store" --state-dir "$work/state" --store-key "$work/pouch.key" \
  --model "$model" --offline "${opts[@]}" >"$work/port" 2>"$work/server.log" &
server=$!
for ((attempt=0; attempt<100; ++attempt)); do
  [[ ! -s "$work/port" ]] || break
  kill -0 "$server" || break
  sleep 0.05
done
read -r name listening on port_label port <"$work/port"
[[ "$name $listening $on $port_label" == 'ailo listening on port' &&
  "$port" =~ ^[0-9]+$ ]]

request() {
  local expected=$1 token=$2 path=$3 status
  shift 3
  local output="$work/body"
  if [[ "$path" == /v1/audio/speech ]]; then output="$work/speech.pcm"; fi
  local options=(--noproxy '*' --cacert "$work/ca.pem" --max-time 30 --no-buffer
    --resolve "localhost:$port:127.0.0.1" --silent --show-error
    --output "$output" --write-out '%{http_code}')
  if [[ -n "$token" ]]; then
    status=$(printf 'header = "Authorization: Bearer %s"\n' "$token" |
      curl "${options[@]}" --config - "$@" "https://localhost:$port$path")
  else
    status=$(curl "${options[@]}" "$@" "https://localhost:$port$path")
  fi
  [[ "$status" == "$expected" ]] ||
    { printf '%s: expected HTTP %s, got %s\n' "$path" "$expected" "$status" >&2; return 1; }
}

request 401 '' /v1/models
request 401 invalid /v1/models
request 200 "$alice" /v1/models
jq -e '.object == "list" and .data[0].id == "ailo"' "$work/body" >/dev/null
request 200 "$bob" /v1/models
request 404 "$alice" /v1/unknown
request 405 "$alice" /v1/models --data ''

request 200 "$alice" /v1/conversations --json '{}'
conversation=$(jq -er '.id' "$work/body")
request 404 "$bob" "/v1/conversations/$conversation"
request 200 "$alice" "/v1/conversations/$conversation"
next_alice=$("$binary" key rotate "$store" alice)
[[ "$alice" != "$next_alice" ]]
request 401 "$alice" /v1/models
request 200 "$next_alice" "/v1/conversations/$conversation"
request 404 "$bob" "/v1/conversations/$conversation"

if [[ -n "$tts_model" ]]; then
  sentence="The window is open. Please take a moment to listen carefully."
  tts_request=$(jq -nc --arg s "$sentence $sentence $sentence $sentence" \
    '{model:"kokoro", voice:"alloy", input:$s, response_format:"pcm"}')
  request 200 "$next_alice" /v1/audio/speech --json "$tts_request" \
    --limit-rate 48k &
  reader=$!
  for ((attempt=0; attempt<400; ++attempt)); do
    [[ ! -s "$work/speech.pcm" ]] || break
    kill -0 "$reader" || break
    sleep 0.05
  done
  [[ -s "$work/speech.pcm" ]]
fi

request 200 "$bob" /v1/chat/completions --json \
  '{"model":"ailo","messages":[{"role":"user","content":"Hello"}],"stream":true,"max_tokens":8,"temperature":0}'
rg -q '^data: \[DONE\]' "$work/body"
rg -q '"object":"chat\.completion\.chunk"' "$work/body"
if [[ -n "$reader" ]]; then
  kill -0 "$reader"
  wait "$reader"
  reader=
  size=$(wc -c <"$work/speech.pcm")
  [[ "$size" -gt 48000 && $((size % 2)) == 0 ]]
fi

"$binary" key revoke "$store" alice
request 401 "$next_alice" /v1/models
request 200 "$bob" /v1/models
kill -TERM "$server"
wait "$server"
server=
