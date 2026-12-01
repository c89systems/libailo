#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
binary=$1
work=$(mktemp -d "$2/ailo-server.XXXXXXXX")
readelf=$3
model=$4
tts_model=${5:-}
audio_fixture=${6:-}
asr_model=${7:-}
asr_vad=${8:-}
asr_diarization=${9:-}
asr_punctuation=${10:-}
asr_pcm=${11:-}
remote_sdk=${12:-}
remote_example=${13:-}
asr_wav=${14:-}
rfdetr=${15:-}
yolo26=${16:-}
vision_image=${17:-}
kokoro_upstream=${18:-}
kokoro_lexicons=${19:-}
server=
reader=
listener=
cold_owner=
cleanup() {
  local status=$?
  if [[ -n "$cold_owner" ]]; then
    kill -TERM "$cold_owner" 2>/dev/null || :
    wait "$cold_owner" || :
  fi
  if [[ -n "$listener" ]]; then
    kill -TERM "$listener" 2>/dev/null || :
    wait "$listener" || :
  fi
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
    if [[ -f "$work/listen.log" ]]; then cat "$work/listen.log" >&2; fi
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
configured_model="$work/configured.gguf"
cp -- "$model" "$work/weights.gguf"
ln -s weights.gguf "$configured_model"
"$binary" key init "$store"
alice=$("$binary" key issue "$store" alice)
bob=$("$binary" key issue "$store" bob)
[[ "$alice" && "$bob" && "$alice" != "$bob" ]]
opts=()
vision_models=()
if [[ -n "$rfdetr" ]]; then opts+=(--rfdetr-model "$rfdetr"); vision_models+=(rfdetr/1); fi
if [[ -n "$yolo26" ]]; then opts+=(--yolo26-model "$yolo26"); vision_models+=(yolo26/1); fi
if [[ -n "$tts_model" ]]; then opts+=(--tts-model "$tts_model"); fi
if [[ -n "$audio_fixture" && -n "$asr_model" && -n "$asr_vad" &&
      -n "$asr_diarization" && -n "$asr_punctuation" && -n "$asr_pcm" ]]; then
  opts+=(--asr-model "$asr_model" --asr-vad-model "$asr_vad"
    --asr-diarization-model "$asr_diarization" --asr-punctuation "$asr_punctuation")
else
  asr_pcm=
fi
start_server() {
  local attempt name listening on port_label
  : >"$work/port"
  "$binary" serve --port 0 --tls-cert "$work/cert.pem" --tls-key "$work/key.pem" \
    --auth-store "$store" --state-dir "$work/state" --store-key "$work/pouch.key" \
    --model "$configured_model" --offline "$@" >"$work/port" 2>"$work/server.log" &
  server=$!
  for ((attempt=0; attempt<100; ++attempt)); do
    [[ ! -s "$work/port" ]] || break
    kill -0 "$server" || break
    sleep 0.05
  done
  read -r name listening on port_label port <"$work/port"
  [[ "$name $listening $on $port_label" == 'ailo listening on port' &&
    "$port" =~ ^[0-9]+$ ]]
  curl_options=(--noproxy '*' --cacert "$work/ca.pem" --max-time 30 --no-buffer
    --resolve "localhost:$port:127.0.0.1" --silent --show-error)
}
request() {
  local expected=$1 token=$2 path=$3 status
  shift 3
  local output="$work/body"
  if [[ "$path" == /v1/audio/speech ]]; then output="$work/speech.pcm"; fi
  local options=("${curl_options[@]}" --output "$output" --write-out '%{http_code}')
  if [[ -n "$token" ]]; then
    status=$(printf 'header = "Authorization: Bearer %s"\n' "$token" |
      curl "${options[@]}" --config - "$@" "https://localhost:$port$path")
  else
    status=$(curl "${options[@]}" "$@" "https://localhost:$port$path")
  fi
  [[ "$status" == "$expected" ]] ||
    { printf '%s: expected HTTP %s, got %s\n' "$path" "$expected" "$status" >&2; return 1; }
}

start_server "${opts[@]}"
request 401 '' /v1/models
request 401 invalid /v1/models
request 200 "$alice" /v1/models
jq -e '.object == "list" and .data[0].id == "ailo"' "$work/body" >/dev/null
request 200 "$bob" /v1/models
request 404 "$alice" /v1/unknown
request 405 "$alice" /v1/models --data ''
if [[ -n "$audio_fixture" ]]; then
  "$audio_fixture" upload-admission "https://localhost:$port" "$work/ca.pem" <<<"$alice"
  request 200 "$alice" /v1/models
fi
upgrade=(--http1.1 -H 'Connection: Upgrade' -H 'Upgrade: websocket'
  -H 'Sec-WebSocket-Version: 13' -H 'Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==')
for route in /v1/listen /v1/speak; do
  request 401 '' "$route" "${upgrade[@]}"
  request 401 invalid "$route" "${upgrade[@]}"
  request 400 "$alice" "$route"
  rg -q 'Invalid WebSocket handshake' "$work/body"
done

if ((${#vision_models[@]})); then
  request 401 '' /info
  request 200 "$alice" /info
  jq -e '.name == "libailo"' "$work/body" >/dev/null
  request 200 "$alice" /openapi.json
  jq -e '.paths["/infer/object_detection"].post' "$work/body" >/dev/null
  request 200 "$alice" /model/registry
  jq -e '.models | length == 0' "$work/body" >/dev/null
  base64 -w0 -- "$vision_image" >"$work/image.b64"
  for vision_model in "${vision_models[@]}"; do
    jq -n --arg model "$vision_model" --rawfile image "$work/image.b64" \
      '{model_id:$model,image:{type:"base64",value:$image},confidence:0.25}' >"$work/image.json"
    request 200 "$alice" /infer/object_detection --json "@$work/image.json"
    jq -e '.image.width > 0 and (.predictions | length > 0)' "$work/body" >/dev/null
    request 200 "$bob" /model/registry
    jq -e --arg model "$vision_model" 'any(.models[]; .model_id == $model)' "$work/body" >/dev/null
  done
  request 200 "$alice" /model/clear --json '{}'
  jq -e '.models | length == 0' "$work/body" >/dev/null
else
  request 404 "$alice" /info
fi

request 200 "$alice" /v1/conversations --json '{}'
conversation=$(jq -er '.id' "$work/body")
request 404 "$bob" "/v1/conversations/$conversation"
request 200 "$alice" "/v1/conversations/$conversation"
request 200 "$alice" /v1/responses --json \
  '{"model":"ailo","input":[{"role":"user","content":"Remember this detail."},{"type":"compaction_trigger"}],"store":true}'
response=$(jq -er '.id' "$work/body")
jq -ec '.output[] | select(.type == "compaction" and (.encrypted_content | length > 0))' \
  "$work/body" >"$work/checkpoint.json"
jq -n --slurpfile checkpoint "$work/checkpoint.json" \
  '{model:"ailo",input:($checkpoint + [{role:"user",content:"Continue."}]),store:false,max_output_tokens:16,temperature:0}' \
  >"$work/replay.json"
request 400 "$bob" /v1/responses --json "@$work/replay.json"
next_alice=$("$binary" key rotate "$store" alice)
[[ "$alice" != "$next_alice" ]]
request 401 "$alice" /v1/models
request 200 "$next_alice" "/v1/conversations/$conversation"
request 404 "$bob" "/v1/conversations/$conversation"
request 200 "$next_alice" /v1/responses --json "@$work/replay.json"
request 200 "$next_alice" "/v1/responses/$response"
jq -e --slurpfile checkpoint "$work/checkpoint.json" 'any(.output[]; . == $checkpoint[0])' \
  "$work/body" >/dev/null
request 404 "$bob" "/v1/responses/$response"

# The server reuses the loaded weights even when the configured pathname
# temporarily disappears. Cache the same caller-controlled key separately.
prompt='{"model":"ailo","messages":[{"role":"user","content":"Read these exact tokens before answering."}],"prompt_cache_key":"shared-by-callers","max_tokens":8,"temperature":0}'
request 200 "$next_alice" /v1/chat/completions --json "$prompt"
jq -e '.usage.prompt_tokens_details.cached_tokens == 0' "$work/body" >/dev/null
mv -- "$configured_model" "$work/retained.gguf"
request 200 "$next_alice" /v1/chat/completions --json "$prompt"
jq -e '.usage.prompt_tokens_details.cached_tokens > 0' "$work/body" >/dev/null
request 200 "$bob" /v1/chat/completions --json "$prompt"
jq -e '.usage.prompt_tokens_details.cached_tokens == 0' "$work/body" >/dev/null
request 200 "$bob" /v1/chat/completions --json "$prompt"
jq -e '.usage.prompt_tokens_details.cached_tokens > 0' "$work/body" >/dev/null
mv -- "$work/retained.gguf" "$configured_model"

if [[ -n "$tts_model" ]]; then
  sentence="The window is open. Please take a moment to listen carefully."
  tts_request=$(jq -nc --arg s "$sentence $sentence $sentence $sentence" \
    '{model:"kokoro", voice:"alloy", input:$s, response_format:"pcm"}')
  printf 'header = "Authorization: Bearer %s"\n' "$next_alice" >"$work/voice.curl"
  curl "${curl_options[@]}" --config "$work/voice.curl" --limit-rate 48k \
    --json "$tts_request" --output "$work/speech.pcm" --write-out '%{http_code}' \
    "https://localhost:$port/v1/audio/speech" >"$work/voice.status" &
  reader=$!
  for ((attempt=0; attempt<400; ++attempt)); do
    [[ ! -s "$work/speech.pcm" ]] || break
    kill -0 "$reader" || break
    sleep 0.05
  done
  [[ -s "$work/speech.pcm" ]]
fi

chatter=$bob
if [[ -n "$asr_pcm" ]]; then
  printf '%s\n' "$bob" >"$work/listen.key"
  "$audio_fixture" listen "wss://localhost:$port/v1/listen" "$work/ca.pem" \
    "$asr_pcm" <"$work/listen.key" >"$work/listen.log" 2>&1 &
  listener=$!
  for ((attempt=0; attempt<500; ++attempt)); do
    if rg -q '^live transcript$' "$work/listen.log"; then break; fi
    kill -0 "$listener" || break
    sleep 0.05
  done
  rg -q '^live transcript$' "$work/listen.log"
  chatter=$("$binary" key issue "$store" carol)
fi
request 200 "$chatter" /v1/chat/completions --json \
  '{"model":"ailo","messages":[{"role":"user","content":"Hello"}],"stream":true,"max_tokens":8,"temperature":0}'
rg -q '^data: \[DONE\]' "$work/body"
rg -q '"object":"chat\.completion\.chunk"' "$work/body"
if [[ -n "$reader" ]]; then
  kill -0 "$reader"
fi
if [[ -n "$listener" ]]; then
  kill -0 "$listener"
fi
if [[ -n "$tts_model" && -n "$audio_fixture" ]]; then
  "$audio_fixture" speak "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$next_alice"
  "$audio_fixture" invalid "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$next_alice"
  "$audio_fixture" overload "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$next_alice"
  "$audio_fixture" drop "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$next_alice"
fi
if [[ -n "$listener" ]]; then
  wait "$listener"
  listener=
fi
if [[ -n "$reader" ]]; then
  wait "$reader"
  reader=
  [[ $(<"$work/voice.status") == 200 ]]
  size=$(wc -c <"$work/speech.pcm")
  [[ "$size" -gt 48000 && $((size % 2)) == 0 ]]
fi

if [[ -n "$asr_pcm" && -n "$remote_sdk" ]]; then
  AILO_API_KEY="$bob" "$remote_sdk" "wss://localhost:$port/v1/listen" \
    "$work/ca.pem" "$asr_pcm"
  if [[ -n "$remote_example" && -f "$asr_wav" ]] &&
      command -v dbus-run-session pipewire wireplumber pw-loopback pw-cli pw-play >/dev/null; then
    for mode in mic mix; do
      AILO_SERVER_URL="wss://localhost:$port/v1/listen" AILO_API_KEY="$bob" \
        AILO_CA_FILE="$work/ca.pem" dbus-run-session -- bash \
        "$(dirname "$0")/test_speech_example.sh" "$remote_example" "" "$asr_wav" \
        "$work" cpu "$asr_punctuation" "" "$mode" "$asr_diarization" "" remote
    done
    if command -v ffmpeg >/dev/null; then
      AILO_SERVER_URL="wss://localhost:$port/v1/listen" AILO_API_KEY="$bob" \
        AILO_CA_FILE="$work/ca.pem" dbus-run-session -- bash \
        "$(dirname "$0")/test_speech_example.sh" "$remote_sdk" "" "$asr_wav" \
        "$work" cpu "" "" mix "" "" remote-drain
    fi
  fi
fi
kill -TERM "$server"
wait "$server"
server=

start_server --tts-model "$work/missing.tmod"
request 200 "$next_alice" /v1/responses --json "@$work/replay.json"
request 200 "$next_alice" "/v1/responses/$response"
request 400 "$bob" /v1/responses --json "@$work/replay.json"
"$binary" key revoke "$store" alice
request 401 "$next_alice" /v1/models
request 401 "$next_alice" /v1/speak "${upgrade[@]}"
request 200 "$bob" /v1/models
request 405 "$bob" /v1/audio/speech
request 400 "$bob" /v1/audio/speech --json '{'
request 404 "$bob" /v1/audio/speech --json '{"model":"unknown","voice":"alloy","input":"Hello."}'
if rg -q 'could not open speech model' "$work/server.log"; then
  printf 'Invalid speech request attempted to open a model\n' >&2
  exit 1
fi
request 500 "$bob" /v1/audio/speech --json '{"model":"kokoro","voice":"alloy","input":"Hello."}'
jq -e '.error.type == "server_error"' "$work/speech.pcm" >/dev/null
rg -q 'could not open speech model' "$work/server.log"
kill -TERM "$server"
wait "$server"
server=

store="$work/independent-auth"
"$binary" key init "$store"
other_alice=$("$binary" key issue "$store" alice)
if [[ -n "$audio_fixture" ]] && command -v flock >/dev/null; then
  cache="$work/cold-cache"
  derived="$cache/ailo/derived/kokoro-v1.0-vox-v0.19.5-misaki-0.9.4-native"
  mkdir -p "$derived"
  exec {cold_lock}>"$derived/.ailo-kokoro.lock"
  flock -n "$cold_lock"
  XDG_CACHE_HOME="$cache" start_server {cold_lock}>&-
  # One worker waits in model acquisition while the rest wait for the voice.
  # Keep the cache lock held while testing normal closes, resets, and Speak.
  "$audio_fixture" close-cold "https://localhost:$port" "$work/ca.pem" <<<"$other_alice"
  "$audio_fixture" reset-cold "https://localhost:$port" "$work/ca.pem" <<<"$other_alice"
  "$audio_fixture" speak-close-cold "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$other_alice"
  printf 'header = "Authorization: Bearer %s"\n' "$other_alice" >"$work/cold.curl"
  curl "${curl_options[@]}" --config "$work/cold.curl" --max-time 10 \
    --json '{"model":"kokoro","voice":"alloy","input":"Hello."}' \
    "https://localhost:$port/v1/audio/speech" >"$work/cold-owner" 2>&1 &
  cold_owner=$!
  sleep 0.1
  "$audio_fixture" speak-close-cold "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$other_alice"
  "$audio_fixture" drop-cold "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$other_alice"
  kill -0 "$cold_owner"
  kill -TERM "$cold_owner"
  wait "$cold_owner" || :
  cold_owner=
  exec {cold_lock}>&-
else
  start_server
fi
request 200 "$other_alice" /v1/models
request 404 "$other_alice" "/v1/conversations/$conversation"
request 404 "$other_alice" "/v1/responses/$response"
request 400 "$other_alice" /v1/responses --json "@$work/replay.json"
kill -TERM "$server"
wait "$server"
server=

if [[ -n "$tts_model" && -n "$kokoro_upstream" && -n "$kokoro_lexicons" ]]; then
  source "$(dirname "$0")/kokoro_fixture.sh"
  cache="$work/default-voice"
  ailo_test_kokoro_assets "$cache/ailo" "$kokoro_upstream" "$kokoro_lexicons"
  derived="$cache/ailo/derived/kokoro-v1.0-vox-v0.19.5-misaki-0.9.4-native/af_heart-bf16.tmod"
  speech='{"model":"kokoro","voice":"alloy","input":"Hello world. This is native Kokoro.","response_format":"pcm"}'
  [[ ! -e "$derived" ]]
  XDG_CACHE_HOME="$cache" start_server
  [[ ! -e "$derived" ]]
  request 200 "$other_alice" /v1/audio/speech --json "$speech"
  cmp -- "$derived" "$tts_model"
  [[ $(wc -c <"$work/speech.pcm") -gt 24000 ]]
  mv -- "$work/speech.pcm" "$work/default-voice.pcm"
  kill -TERM "$server"
  wait "$server"
  server=

  # A fresh process must synthesize offline using only the derived voice.
  mv -- "$cache/ailo/models" "$work/raw-kokoro"
  XDG_CACHE_HOME="$cache" start_server
  request 200 "$other_alice" /v1/audio/speech --json "$speech"
  cmp -- "$work/default-voice.pcm" "$work/speech.pcm"
  kill -TERM "$server"
  wait "$server"
  server=
  printf 'Server prepared and reused the default Kokoro voice offline\n'
fi
