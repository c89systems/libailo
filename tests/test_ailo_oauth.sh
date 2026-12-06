#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
binary=$1
issuer_server=$2
work=$(mktemp -d "$3/ailo-oauth.XXXXXXXX")
audio_fixture=$4
tts_model=${5:-}
server=
idp=
cleanup() {
  local status=$?
  for process in "$server" "$idp"; do
    if [[ -n "$process" ]]; then
      kill -TERM "$process" 2>/dev/null || :
      wait "$process" || :
    fi
  done
  if ((status != 0)); then
    tail -n 40 -- "$work/openssl.log" "$work/issuer.log" "$work/server.log" >&2 || :
  fi
  cmake -E rm -rf "$work"
}
trap cleanup EXIT

source "$(dirname "$0")/tls_fixture.sh"
ailo_test_tls "$work"
base64url() { base64 -w0 | tr -- '+/' '-_' | tr -d '='; }
openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 \
  -pkeyopt rsa_keygen_pubexp:65537 -out "$work/signer.pem" 2>"$work/openssl.log"
modulus=$(openssl rsa -in "$work/signer.pem" -modulus -noout)
escaped=$(sed 's/../\\x&/g' <<<"${modulus#Modulus=}")
n=$(printf '%b' "$escaped" | base64url)
jwks=$(jq -nc --arg modulus "$n" \
  '{keys:[{kty:"RSA",kid:"fixture",alg:"RS256",use:"sig",n:$modulus,e:"AQAB"}]}')

wait_ready() {
  local process=$1 file=$2
  for ((attempt=0; attempt<100; ++attempt)); do
    [[ ! -s "$file" ]] || return 0
    kill -0 "$process" || return 1
    sleep 0.05
  done
  return 1
}
"$issuer_server" jwks "$work/cert.pem" "$work/key.pem" "$jwks" \
  >"$work/issuer.port" 2>"$work/issuer.log" &
idp=$!
wait_ready "$idp" "$work/issuer.port"
read -r idp_port <"$work/issuer.port"
[[ "$idp_port" =~ ^[0-9]+$ ]]
issuer="https://localhost:$idp_port"
opts=()
if [[ -n "$tts_model" ]]; then opts+=(--tts-model "$tts_model"); fi
"$binary" serve --port 0 --tls-cert "$work/cert.pem" --tls-key "$work/key.pem" \
  --oauth-issuer "$issuer" --oauth-audience ailo --oauth-scope inference \
  --oauth-jwks-uri "$issuer/jwks" --oauth-ca-file "$work/ca.pem" \
  --offline --state-path "$work/state" --store-key "$work/pouch.key" \
  "${opts[@]}" >"$work/port" 2>"$work/server.log" &
server=$!
wait_ready "$server" "$work/port"
read -r name listening on port_label port <"$work/port"
[[ "$name $listening $on $port_label" == 'ailo listening on port' && "$port" =~ ^[0-9]+$ ]]

now=$(date +%s)
token() {
  local subject=$1 scope=$2 audience=$3 source=$4 expiry=$5 type=${6:-at+jwt}
  local header claims unsigned signature
  header=$(jq -nc --arg type "$type" '{alg:"RS256",kid:"fixture",typ:$type}' | base64url)
  claims=$(jq -nc --arg sub "$subject" --arg scope "$scope" --arg aud "$audience" \
    --arg iss "$source" --argjson exp "$expiry" --argjson iat "$now" \
    '{sub:$sub,client_id:$sub,iss:$iss,aud:$aud,scope:$scope,exp:$exp,iat:$iat}' | base64url)
  unsigned="$header.$claims"
  signature=$(printf '%s' "$unsigned" | openssl dgst -sha256 -sign "$work/signer.pem" | base64url)
  printf '%s.%s\n' "$unsigned" "$signature"
}
expires=$((now + 120))
alice=$(token client-alice inference ailo "$issuer" "$expires")
bob=$(token client-bob inference ailo "$issuer" "$expires")

request() {
  local expected=$1 credential=$2 path=$3 actual
  shift 3
  actual=$(printf 'header = "Authorization: Bearer %s"\n' "$credential" |
    curl --config - --noproxy '*' --cacert "$work/ca.pem" --max-time 10 \
      --silent --show-error --output "$work/body" --write-out '%{http_code}' \
      "$@" "https://localhost:$port$path")
  [[ "$actual" == "$expected" ]] ||
    { printf '%s: expected HTTP %s, got %s\n' "$path" "$expected" "$actual" >&2; return 1; }
}

request 200 "$alice" /v1/models
jq -e '.object == "list"' "$work/body" >/dev/null
request 401 opaque-key /v1/models
request 401 "$(token client-alice view ailo "$issuer" "$expires")" /v1/models
request 401 "$(token client-alice inference wrong "$issuer" "$expires")" /v1/models
request 401 "$(token client-alice inference ailo "$issuer/other" "$expires")" /v1/models
request 401 "$(token client-alice inference ailo "$issuer" "$((now - 300))")" /v1/models
request 401 "$(token client-alice inference ailo "$issuer" "$expires" JWT)" /v1/models
request 401 "${alice%.*}.AAAA" /v1/models

request 200 "$alice" /v1/conversations --json '{}'
conversation=$(jq -er '.id' "$work/body")
request 404 "$bob" "/v1/conversations/$conversation"
request 200 "$alice" "/v1/conversations/$conversation"
request 401 opaque-key /v1/speak --http1.1 -H 'Connection: Upgrade' \
  -H 'Upgrade: websocket' -H 'Sec-WebSocket-Version: 13' \
  -H 'Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ=='
if [[ -n "$tts_model" ]]; then
  "$audio_fixture" speak "wss://localhost:$port/v1/speak" "$work/ca.pem" <<<"$bob"
fi
printf '%s\n' 'OAuth2 access tokens, JWKS-backed rejection cases, and tenant isolation passed.'
