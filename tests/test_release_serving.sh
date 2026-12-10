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
for tool in curl jq openssl base64 python3 rg cmake ctest od awk qemu-x86_64; do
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
model_cache="$build/release-model-fixtures"
printf 'Acquiring pinned models for the staged server\n'
models=$(XDG_CACHE_HOME="$model_cache" timeout 600 "$build/ailo_server_model_fixture")
recognizer= vision= voice_model=
while IFS='=' read -r name path; do
  case "$name" in
    recognizer) recognizer=$path ;;
    vision) vision=$path ;;
    voice) voice_model=$path ;;
    *) printf 'Unexpected release model fixture %s\n' "$name" >&2; exit 1 ;;
  esac
done <<<"$models"
[[ -s "$recognizer" && -s "$vision" && -s "$voice_model" ]]
XDG_CACHE_HOME="$model_cache" bash "$root/tests/test_ailo_transcribe.sh" \
  "$binary" "$recognition_audio" "$build"

cmake -S "$root" -B "$build" -DAILO_KOKORO_TEST_MODEL="$voice_model" \
  -DAILO_SPEECH_TEST_EOU_MODEL="$recognizer"
trained=(tts-kokoro-static tts-kokoro-shared tts-http-kokoro-static
  tts-http-kokoro-shared tts-native-cancel tts-recognizable-speech
  tts-pipewire-playback tts-pipewire-terminal)
selection="^($(IFS='|'; printf '%s' "${trained[*]}"))$"
registered=$(ctest --test-dir "$build" --show-only=json-v1 -R "$selection")
for test in "${trained[@]}"; do
  jq -e --arg test "$test" 'any(.tests[]; .name == $test)' <<<"$registered" >/dev/null ||
    { printf 'Required trained release test is missing: %s\n' "$test" >&2; exit 1; }
done
cmake --build "$build" --parallel "${AILO_JOBS:-2}" --target ailo_tts_static_test \
  ailo_tts_shared_test ailo_tts_http_static_test ailo_tts_http_shared_test \
  ailo_tts_native_cancel_test ailo_synthesize_example
ctest --test-dir "$build" --output-on-failure -j1 -R "$selection"

python3 "$root/tests/speech_pcm_fixture.py" "$recognition_audio" "$work/asr.f32"

store="$work/auth"
"$binary" key init "$store"
text=$("$binary" key set "$store" release-text)
voice=$("$binary" key set "$store" release-voice)
speech=$("$binary" key set "$store" release-speech)
start() {
  local attempt program listening on port_label
  : >"$work/port"
  XDG_CACHE_HOME="$model_cache" "$@" "$binary" serve --port 0 \
    --tls-cert "$work/cert.pem" --tls-key "$work/key.pem" \
    --auth-store "$store" --state-path "$work/state" --store-key "$work/pouch.key" \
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
}
stop() {
  kill -TERM "$server"
  wait "$server"
  server=
}
post() {
  local token=$1 route=$2
  shift 2
  printf 'header = "Authorization: Bearer %s"\n' "$token" |
    curl --silent --show-error --fail-with-body --noproxy '*' --cacert "$work/ca.pem" \
      --resolve "localhost:$port:127.0.0.1" --max-time 60 --config - "$base$route" "$@"
}
start
post "$voice" /v1/audio/speech --dump-header "$work/headers" \
  --json '{"model":"kokoro","voice":"alloy","input":"The window is open. Please take a moment to listen carefully.","response_format":"pcm"}' \
  >"$work/voice.pcm"
rg --crlf -ixq 'content-type: audio/pcm' "$work/headers"
samples=$(wc -c <"$work/voice.pcm")
[[ "$samples" -gt 48000 && $((samples % 2)) == 0 ]]
od -An -v -t d2 "$work/voice.pcm" |
  awk '{ for (i = 1; i <= NF; ++i) if ($i > 128 || $i < -128) ++audible }
       END { exit !(audible > 1024) }'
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
stop
printf 'Staged server passed HTTPS speech, concurrent Chat/Speak/Listen and RF-DETR inference\n'

# Execute model operators at the advertised CPU floor as well as on the
# developer's host, which may have newer instructions. QEMU also verifies
# the complete cached GGUF checksum in the cold request.
start qemu-x86_64 -cpu Haswell-noTSX
post "$text" /v1/chat/completions --max-time 120 \
  --json '{"model":"ailo","messages":[{"role":"user","content":"Say hello."}],"temperature":0,"max_tokens":3}' |
  jq -e '.usage.completion_tokens_details.reasoning_tokens == 0 and
    (.choices[0].message.content | length > 0)' >/dev/null
stop
printf 'Staged server completed model-backed Chat on AVX2-class Haswell\n'
