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
mode=${20:-full}
server=
cold_owner=
cleanup() {
  local status=$?
  if [[ -n "$cold_owner" ]]; then
    kill -TERM "$cold_owner" 2>/dev/null || :
    wait "$cold_owner" || :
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

have_tools() {
  local tool
  for tool in "$@"; do
    command -v "$tool" >/dev/null || return 1
  done
}
if have_tools bash "$work/missing-fixture-tool"; then
  printf 'Server test accepted an incomplete tool set\n' >&2
  exit 1
fi

program_headers=$("$readelf" --program-headers "$binary")
dynamic=$("$readelf" --dynamic "$binary")
[[ "$program_headers" != *INTERP* && "$dynamic" != *NEEDED* ]]
"$binary" --help | rg -q 'ailo serve'
"$binary" --help | rg -q 'key set STORE ID +Create or replace'

source "$(dirname "$0")/tls_fixture.sh"
ailo_test_tls "$work"
for invalid_model in org/model 'org\model' 'model:1' 'model?' 'model%' . ..; do
  bad_model_status=0
  timeout 5 "$binary" serve --port 0 --tls-cert "$work/cert.pem" \
    --tls-key "$work/key.pem" --auth-store "$work/invalid-model-auth" \
    --model-id "$invalid_model" --offline >"$work/invalid-model.log" 2>&1 ||
    bad_model_status=$?
  [[ "$bad_model_status" == 2 ]]
  rg -Fq -- '--model-id must be one addressable URL path segment' "$work/invalid-model.log"
done
if [[ -n "$remote_sdk" && "$mode" == full ]]; then
  for fragment_mode in formatted silent complete truncated joined \
      tail-aligned tail-partial tail-short capture-short capture-no-clock capture-untimed \
      ping peer-close blocked-ping blocked-close blocked-keepalive \
      blocked-finish startup-deadline finish-error slow-metadata; do
    : >"$work/transcript-port"
    python3 "$(dirname "$0")/remote_transcript_fixture.py" "$work" "$fragment_mode" >"$work/server.log" 2>&1 &
    server=$!
    for ((attempt=0; attempt<100; ++attempt)); do
      [[ ! -s "$work/transcript-port" ]] || break
      kill -0 "$server" || break
      sleep 0.02
    done
    read -r transcript_port <"$work/transcript-port"
    transcript_url="wss://localhost:$transcript_port/v1/listen"
    if [[ "$fragment_mode" == formatted ]]; then
      "$remote_sdk" --formatted-fragment "$transcript_url" "$work/ca.pem"
    else
      "$remote_sdk" --finish-fragment "$transcript_url" "$work/ca.pem" "$fragment_mode"
    fi
    wait "$server"
    server=
    if [[ "$fragment_mode" == tail-aligned || "$fragment_mode" == tail-partial ]]; then
      "$remote_sdk" --check-tail "$work/tail.packets"
    fi
  done
fi
store="$work/auth"
configured_model="$work/configured.gguf"
cp -- "$model" "$work/weights.gguf"
ln -s weights.gguf "$configured_model"
"$binary" key init "$store"
alice=$("$binary" key set "$store" alice)
bob=$("$binary" key set "$store" bob)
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
    --auth-store "$store" --state-path "$work/state" --store-key "$work/pouch.key" \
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

check_speech_formats() {
  local token=$1 format mime codec rate request_body audio from_events size pcm_size
  local input='The window is open. Please take a moment to listen carefully.'
  local -a decode_options
  for format in pcm wav flac mp3 opus aac; do
    case "$format" in
      pcm) mime=audio/pcm; codec=pcm_s16le; rate=24000 ;;
      wav) mime=audio/wav; codec=pcm_s16le; rate=24000 ;;
      flac) mime=audio/flac; codec=flac; rate=24000 ;;
      mp3) mime=audio/mpeg; codec=mp3; rate=24000 ;;
      opus) mime=audio/ogg; codec=opus; rate=48000 ;;
      aac) mime=audio/aac; codec=aac; rate=24000 ;;
    esac
    audio="$work/response.$format"
    from_events="$work/events.$format"
    request_body=$(jq -nc --arg input "$input" --arg format "$format" \
      '{model:"kokoro",voice:"alloy",input:$input} +
        (if $format == "mp3" then {} else {response_format:$format} end)')
    request 200 "$token" /v1/audio/speech --http1.1 --dump-header "$work/speech.headers" --json "$request_body"
    rg --crlf -ixq "content-type: $mime" "$work/speech.headers"
    rg --crlf -ixq 'transfer-encoding: chunked' "$work/speech.headers"
    mv -- "$work/speech.pcm" "$audio"
    [[ $(wc -c <"$audio") -gt 1024 ]]

    request_body=$(jq -c --arg format "$format" \
      '. + {response_format:$format,stream_format:"sse"}' <<<"$request_body")
    request 200 "$token" /v1/audio/speech --http1.1 --dump-header "$work/speech.headers" --json "$request_body"
    rg --crlf -ixq 'content-type: text/event-stream' "$work/speech.headers"
    rg --crlf -ixq 'transfer-encoding: chunked' "$work/speech.headers"
    # Each event encodes a chunk separately. The client decodes all chunks in
    # order and checks that the only terminal event follows the audio.
    sed -n 's/^data: //p' "$work/speech.pcm" | jq -ers '
      if length > 2 and .[-1].type == "speech.audio.done" and
        .[-1].usage == {input_tokens:0,output_tokens:0,total_tokens:0} and
        all(.[0:-1][]; .type == "speech.audio.delta" and (.audio | type == "string" and length > 0))
      then .[0:-1][].audio else error("Unexpected speech SSE sequence") end' |
      base64 --decode >"$from_events"

    if [[ $format == opus ]]; then
      # Each Ogg stream has a distinct serial number and page CRCs.
      rg -aq 'OpusHead' "$audio"
      rg -aq 'OpusHead' "$from_events"
    else
      cmp -- "$audio" "$from_events"
    fi
    if [[ $format == pcm ]]; then
      pcm_size=$(wc -c <"$audio")
      [[ "$pcm_size" -gt 48000 && $((pcm_size % 2)) == 0 ]]
    elif have_tools ffprobe ffmpeg; then
      [[ $(ffprobe -v error -select_streams a:0 -show_entries stream=codec_name,sample_rate,channels \
        -of csv=p=0 "$audio") == "$codec,$rate,1" ]]
      # Streaming WAV declares an unknown RIFF size. Decode through EOF and
      # verify its samples against the raw PCM instead of using -xerror.
      decode_options=(-xerror)
      if [[ $format == wav ]]; then decode_options=(); fi
      ffmpeg -nostdin -v error "${decode_options[@]}" -i "$audio" \
        -ar 24000 -acodec pcm_s16le -f s16le "$work/decoded.$format.pcm"
      if [[ $format == wav || $format == flac ]]; then
        cmp -- "$work/response.pcm" "$work/decoded.$format.pcm"
      else
        size=$(wc -c <"$work/decoded.$format.pcm")
        [[ $size -ge $((pcm_size - 2)) && $size -le $((pcm_size + 12000)) ]]
      fi
      if [[ $format == opus ]]; then
        ffmpeg -nostdin -v error -xerror -i "$from_events" \
          -ar 24000 -acodec pcm_s16le -f s16le "$work/decoded.opus-sse.pcm"
        cmp -- "$work/decoded.opus.pcm" "$work/decoded.opus-sse.pcm"
      fi
    fi
    printf 'Verified HTTPS speech format %s as audio and SSE\n' "$format"
  done
}

start_server "${opts[@]}"
if [[ "$mode" == long-idle ]]; then
  [[ -n "$asr_pcm" && -n "$remote_sdk" ]]
  AILO_API_KEY="$bob" "$remote_sdk" "wss://localhost:$port/v1/listen" \
    "$work/ca.pem" "$asr_pcm" --long-idle
  exit 0
fi
request 401 '' /v1/models
request 401 invalid /v1/models
request 200 "$alice" /v1/models
jq -e '.object == "list" and .data[0].id == "ailo"' "$work/body" >/dev/null
for prefix in '%761' 'v%31' '%76%31'; do
  request 200 "$alice" "/$prefix/%6dodels"
  jq -e '.object == "list" and .data[0].id == "ailo"' "$work/body" >/dev/null
done
request 401 '' /%76%31/models
# Knurl rejects encoded slashes before the request reaches the route handler.
request 400 "$alice" /v1%2Fmodels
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
  jq -e '.paths["/infer/object_detection"].post.operationId and
    (.paths["/{project}/{version}"] |
      (has("get") | not) and .post.requestBody.required and
      all(.parameters[]; .name != "image")) and
    (.components.schemas.Image.properties.type.enum == ["base64"])' "$work/body" >/dev/null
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
if "$binary" key issue "$store" alice >"$work/key-output" 2>"$work/usage"; then
  echo 'The key CLI accepted the ambiguous issue command' >&2
  exit 1
fi
[[ ! -s "$work/key-output" ]]
request 200 "$alice" /v1/models
next_alice=$("$binary" key set "$store" alice)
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
  check_speech_formats "$next_alice"
fi

if [[ -n "$tts_model" && -n "$asr_pcm" ]]; then
  carol=$("$binary" key set "$store" carol)
  printf '%s\n' "$bob" "$next_alice" "$carol" | "$audio_fixture" concurrent \
    "https://localhost:$port" "$work/ca.pem" "$asr_pcm"
else
  request 200 "$bob" /v1/chat/completions --json \
    '{"model":"ailo","messages":[{"role":"user","content":"Hello"}],"stream":true,"max_tokens":8,"temperature":0}'
  rg -q '^data: \[DONE\]' "$work/body"
  rg -q '"object":"chat\.completion\.chunk"' "$work/body"
  if [[ -n "$asr_pcm" ]]; then
    "$audio_fixture" listen "wss://localhost:$port/v1/listen" "$work/ca.pem" \
      "$asr_pcm" <<<"$bob"
  fi
fi
if [[ -n "$tts_model" && -n "$audio_fixture" ]]; then
  request 400 "$next_alice" '/v1/speak?encoding=opus&sample_rate=16000' \
    --header 'Connection: Upgrade' --header 'Upgrade: websocket' \
    --header 'Sec-WebSocket-Version: 13' \
    --header 'Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ=='
  rg -Fxq 'Unsupported Speak query options' "$work/body"
  "$audio_fixture" speak "wss://localhost:$port/v1/speak?encoding=linear16&sample_rate=24000&mo%64el=%6Bokoro" "$work/ca.pem" <<<"$next_alice"
  "$audio_fixture" invalid "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$next_alice"
  "$audio_fixture" overload "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$next_alice"
  "$audio_fixture" drop "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$next_alice"
fi
if [[ -n "$asr_pcm" && -n "$remote_sdk" ]]; then
  AILO_API_KEY="$bob" "$remote_sdk" "wss://localhost:$port/v1/listen" \
    "$work/ca.pem" "$asr_pcm"
  if [[ -f "$asr_wav" ]]; then
    AILO_API_KEY="$bob" "$remote_sdk" --file "wss://localhost:$port/v1/listen" \
      "$work/ca.pem" "$asr_wav"
  fi
  if [[ -n "$remote_example" && -f "$asr_wav" ]] &&
      have_tools dbus-run-session pipewire wireplumber pw-loopback pw-cli pw-play pw-link script; then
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
request 400 "$bob" /v1/audio/speech --http1.1 --json '{}' \
  -H 'Content-Encoding: identity'
request 415 "$bob" /v1/audio/speech --http1.1 --json '{}' \
  -H 'Content-Encoding: gzip'
request 415 "$bob" /v1/audio/speech --http1.1 --json '{}' \
  -H 'Content-Encoding: identity' -H 'content-encoding: gzip'
jq -e '.error.code == "unsupported"' "$work/speech.pcm" >/dev/null
request 415 "$bob" /v1/audio/speech --http1.1 --json '{}' \
  -H 'Content-Encoding: gzip' -H 'Content-Encoding: identity'
request 415 "$bob" /v1/audio/speech --http1.1 --json '{}' \
  -H 'Content-Encoding: identity, gzip'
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
other_alice=$("$binary" key set "$store" alice)
if [[ -n "$audio_fixture" ]] && command -v flock >/dev/null; then
  cache="$work/cold-cache"
  derived="$cache/ailo/derived/kokoro-v1.0-vox-v0.19.5-misaki-0.9.4-native"
  mkdir -p "$derived"
  exec {cold_lock}>"$derived/.ailo-kokoro.lock"
  flock -n "$cold_lock"
  XDG_CACHE_HOME="$cache" start_server --audio-setup-timeout 4 {cold_lock}>&-
  # One worker waits in model acquisition while the rest wait for the voice.
  # Keep the cache lock held while testing normal closes, resets, and Speak.
  "$audio_fixture" close-cold "https://localhost:$port" "$work/ca.pem" <<<"$other_alice"
  "$audio_fixture" reset-cold "https://localhost:$port" "$work/ca.pem" <<<"$other_alice"
  "$audio_fixture" speak-close-cold "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$other_alice"
  "$audio_fixture" setup-timeout "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$other_alice"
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

if [[ -n "$tts_model" && -n "$audio_fixture" ]]; then
  start_server --tts-model "$tts_model" --audio-setup-timeout 1
  request 200 "$other_alice" /v1/audio/speech \
    --json '{"model":"kokoro","voice":"alloy","input":"Ready.","response_format":"pcm"}'
  "$audio_fixture" setup-ready "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$other_alice"
  kill -TERM "$server"
  wait "$server"
  server=
fi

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
