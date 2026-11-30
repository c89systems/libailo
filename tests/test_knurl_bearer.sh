#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
fixture=$1
program_headers=$("$3" --program-headers "$fixture")
dynamic=$("$3" --dynamic "$fixture")
[[ "$program_headers" != *INTERP* && "$dynamic" != *NEEDED* ]]
work=$(mktemp -d "$2/knurl-bearer.XXXXXXXX")
server=
cleanup() {
  local result=$?
  if [[ -n "$server" ]]; then
    kill -TERM "$server" 2>/dev/null || :
    wait "$server" || :
  fi
  if ((result != 0)); then
    cat "$work/tls.log" "$work/server.log" >&2 || :
  fi
  rm -rf -- "$work"
}
trap cleanup EXIT

umask 077
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -noenc \
  -days 1 -subj '/CN=Ailo TLS fixture CA' \
  -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign \
  -keyout "$work/ca.key" -out "$work/ca.pem" >"$work/tls.log" 2>&1
openssl req -new -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -noenc \
  -subj /CN=localhost -addext subjectAltName=DNS:localhost \
  -addext basicConstraints=critical,CA:FALSE \
  -addext keyUsage=critical,digitalSignature -addext extendedKeyUsage=serverAuth \
  -keyout "$work/key.pem" -out "$work/leaf.csr" >>"$work/tls.log" 2>&1
openssl x509 -req -in "$work/leaf.csr" -CA "$work/ca.pem" -CAkey "$work/ca.key" \
  -set_serial 1 -days 1 -copy_extensions copy -out "$work/cert.pem" \
  >>"$work/tls.log" 2>&1
store="$work/auth"
"$fixture" init "$store"
alice=$("$fixture" issue "$store" alice)
bob=$("$fixture" issue "$store" bob)
[[ -n "$alice" && -n "$bob" && "$alice" != "$bob" ]]
"$fixture" serve "$store" "$work/cert.pem" "$work/key.pem" \
  >"$work/port" 2>"$work/server.log" &
server=$!
for ((attempt=0; attempt<100; ++attempt)); do
  [[ ! -s "$work/port" ]] || break
  kill -0 "$server" || break
  sleep 0.05
done
read -r port <"$work/port"
[[ "$port" =~ ^[0-9]+$ ]]

request() {
  local expected=$1 token=${2:-} status
  local options=(--noproxy '*' --cacert "$work/ca.pem" --max-time 3
    --resolve "localhost:$port:127.0.0.1" --silent --show-error
    --output "$work/body" --write-out '%{http_code}')
  if [[ -n "$token" ]]; then
    status=$(printf 'header = "Authorization: Bearer %s"\n' "$token" |
      curl "${options[@]}" --config - "https://localhost:$port/identity")
  else
    status=$(curl "${options[@]}" "https://localhost:$port/identity")
  fi
  [[ "$status" == "$expected" ]] ||
    { printf 'Expected HTTP %s, got %s\n' "$expected" "$status" >&2; return 1; }
}

request 401
request 401 invalid
request 200 "$alice"
[[ $(<"$work/body") == alice ]]
request 200 "$bob"
[[ $(<"$work/body") == bob ]]
next_alice=$("$fixture" issue "$store" alice)
[[ "$alice" != "$next_alice" ]]
request 401 "$alice"
request 200 "$next_alice"
[[ $(<"$work/body") == alice ]]
"$fixture" revoke "$store" alice
request 401 "$next_alice"
request 200 "$bob"
[[ $(<"$work/body") == bob ]]
kill -TERM "$server"
wait "$server"
server=
