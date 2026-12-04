#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# == 3 && -f "$1" && -d "$2" && -s "$3" ]] || {
  printf 'Usage: test_release_serving.sh staged-server.tar.gz build-directory two_speakers.wav\n' >&2
  exit 2
}
archive=$1
build=$(realpath -- "$2")
recognition_audio=$3
for tool in curl jq openssl base64 python3 rg; do
  command -v "$tool" >/dev/null || {
    printf 'Release serving verification requires %s\n' "$tool" >&2
    exit 1
  }
done

work=$(mktemp -d "$build/release-serving.XXXXXXXX")
server=
cleanup() {
  local status=$?
  if [[ -n "$server" ]]; then kill -TERM "$server" 2>/dev/null || :; wait "$server" || :; fi
  if ((status != 0)) && [[ -f "$work/server.log" ]]; then tail -30 "$work/server.log" >&2; fi
  rm -rf -- "$work"
}
trap cleanup EXIT

source "$root/tests/tls_fixture.sh"
ailo_test_tls "$work"
name=${archive##*/}
binary="$work/${name%.tar.gz}/bin/ailo"
tar -xzf "$archive" -C "$work" -- "${name%.tar.gz}/bin/ailo"
export XDG_CACHE_HOME="$work/cache"
printf 'Acquiring pinned models for the staged server\n'
vision=$(timeout 600 "$build/ailo_server_model_fixture")
python3 "$root/tests/speech_pcm_fixture.py" "$recognition_audio" "$work/asr.f32"

store="$work/auth"
"$binary" key init "$store"
text=$("$binary" key set "$store" release-text)
voice=$("$binary" key set "$store" release-voice)
speech=$("$binary" key set "$store" release-speech)
"$binary" serve --port 0 --tls-cert "$work/cert.pem" --tls-key "$work/key.pem" \
  --auth-store "$store" --state-dir "$work/state" --store-key "$work/pouch.key" \
  --offline --asr-diarization --rfdetr-model "$vision" >"$work/port" 2>"$work/server.log" &
server=$!
for ((attempt=0; attempt<100; ++attempt)); do
  [[ ! -s "$work/port" ]] || break
  kill -0 "$server" || break
  sleep 0.05
done
read -r program listening on port_label port <"$work/port"
[[ "$program $listening $on $port_label" == 'ailo listening on port' && "$port" =~ ^[0-9]+$ ]]
base="https://localhost:$port"
post() {
  local token=$1 route=$2
  shift 2
  printf 'header = "Authorization: Bearer %s"\n' "$token" |
    curl --silent --show-error --fail-with-body --noproxy '*' --cacert "$work/ca.pem" \
      --resolve "localhost:$port:127.0.0.1" --max-time 60 --config - "$base$route" "$@"
}
post "$voice" /v1/audio/speech --dump-header "$work/headers" \
  --json '{"model":"kokoro","voice":"alloy","input":"The window is open. Please take a moment to listen carefully.","response_format":"pcm"}' \
  >"$work/voice.pcm"
rg --crlf -ixq 'content-type: audio/pcm' "$work/headers"
samples=$(wc -c <"$work/voice.pcm")
[[ "$samples" -gt 48000 && $((samples % 2)) == 0 ]]
printf '%s\n' "$speech" "$voice" "$text" |
  timeout 90 "$build/ailo_server_audio_fixture" concurrent-default "$base" "$work/ca.pem" "$work/asr.f32"

image_pin="$root/tests/fixtures/rfdetr.json"
image_url=$(jq -er '.image.url' "$image_pin")
image_sha=$(jq -er '.image.sha256' "$image_pin")
image_bytes=$(jq -er '.image.bytes' "$image_pin")
curl --silent --show-error --fail --location --max-redirs 5 --max-time 60 \
  --proto '=https' --proto-redir '=https' --max-filesize "$image_bytes" \
  --output "$work/dog.jpeg" "$image_url"
printf '%s  %s\n' "$image_sha" "$work/dog.jpeg" | sha256sum --strict -c -
base64 -w0 -- "$work/dog.jpeg" >"$work/image.b64"
jq -n --rawfile image "$work/image.b64" \
  '{model_id:"rfdetr/1",image:{type:"base64",value:$image},confidence:0.25}' >"$work/image.json"
post "$text" /infer/object_detection --json "@$work/image.json" |
  jq -e '.image.width == 720 and .image.height == 1280 and
    any(.predictions[]; .class == "dog" and .width > 0 and .height > 0)' >/dev/null
kill -TERM "$server"
wait "$server"
server=
printf 'Staged server passed HTTPS speech, concurrent Chat/Speak/Listen and RF-DETR inference\n'
