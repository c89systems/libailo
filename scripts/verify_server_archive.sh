#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# -eq 1 && -f "$1" ]] || { printf 'Usage: verify_server_archive.sh ailo-X.Y.Z-x86_64-linux-musl.tar.gz\n' >&2; exit 2; }
archive=$(realpath -- "$1")
name=${archive##*/}
name=${name%.tar.gz}
target=x86_64-linux-musl
[[ "$name" =~ ^ailo-([0-9]+\.[0-9]+\.[0-9]+)-$target$ ]] ||
  { printf 'server-verify: invalid archive name\n' >&2; exit 2; }
version=${BASH_REMATCH[1]}

mkdir -p "$root/build/packaging"
work=$(mktemp -d "$root/build/packaging/verify-server.XXXXXXXX")
server=
cleanup() {
  if [[ -n "$server" ]]; then kill -TERM "$server" 2>/dev/null || :; wait "$server" || :; fi
  cmake -E rm -rf "$work"
}
trap cleanup EXIT
tar -tzf "$archive" >"$work/entries"
tar -tvzf "$archive" >"$work/details"
[[ -z $(LC_ALL=C sort "$work/entries" | uniq -d) ]] ||
  { printf 'server-verify: duplicate archive entries\n' >&2; exit 1; }
while IFS= read -r entry; do
  [[ "$entry" =~ ^[[:alnum:]_./-]+$ && ! "$entry" =~ (^|/)\.\.?(/|$) ]] ||
    { printf 'server-verify: invalid archive entry\n' >&2; exit 1; }
  case "$entry" in
    "$name/"|"$name/bin/"|"$name/bin/ailo"|"$name"/PACKAGE-*|"$name/share/"|\
      "$name/share/ailo/"|"$name"/share/ailo/*.json|"$name/share/ailo/package.txt"|\
      "$name"/share/ailo/licenses/*|"$name/share/doc/"|"$name"/share/doc/ailo-server/*) ;;
    *) printf 'server-verify: unexpected payload %s\n' "$entry" >&2; exit 1 ;;
  esac
done <"$work/entries"
if rg -q '^[^-d]' "$work/details"; then
  printf 'server-verify: archive entries must be regular files or directories\n' >&2
  exit 1
fi

tar -xzf "$archive" -C "$work"
payload="$work/$name"
for file in bin/ailo PACKAGE-MANIFEST.sha256 PACKAGE-SYMLINKS.txt \
    share/doc/ailo-server/LICENSE share/doc/ailo-server/README.md \
    share/ailo/package.txt share/ailo/server-dependencies.json share/ailo/sdk-dependencies.json \
    share/ailo/licenses/knurl/LICENSE share/ailo/licenses/knurl/kore/LICENSE \
    share/ailo/licenses/musl.txt share/ailo/licenses/cpkt/openssl/LICENSE \
    share/ailo/licenses/cpktmisc/libffi/LICENSE; do
  [[ -f "$payload/$file" ]] ||
    { printf 'server-verify: missing payload %s\n' "$file" >&2; exit 1; }
done
(
  cd -- "$payload"
  find . -type f ! -path './PACKAGE-MANIFEST.sha256' -printf '%P\n' | LC_ALL=C sort |
    while IFS= read -r file; do sha256sum -- "$file"; done
) >"$work/manifest"
diff -u "$payload/PACKAGE-MANIFEST.sha256" "$work/manifest"
[[ ! -s "$payload/PACKAGE-SYMLINKS.txt" ]]
rg -Fxq "version=$version" "$payload/share/ailo/package.txt"
rg -Fxq "target=$target" "$payload/share/ailo/package.txt"
cmp "$root/cmake/server-dependencies.json" "$payload/share/ailo/server-dependencies.json"

tools=$("$root/scripts/discover_target_tools.sh" "$target")
readelf=$(sed -n 's/^readelf=//p' <<<"$tools")
binary="$payload/bin/ailo"
elf=$("$readelf" -W -h -l -d "$binary")
[[ "$elf" == *ELF64* && "$elf" == *'Advanced Micro Devices X86-64'* &&
  "$elf" != *INTERP* && "$elf" != *NEEDED* && "$elf" != *RUNPATH* ]] ||
  { printf 'server-verify: expected a static x86-64 executable\n' >&2; exit 1; }
"$root/scripts/verify_install_privacy.sh" --server "$payload" "$readelf"
[[ $("$binary" --version) == "$version" ]]
server_input=$(sha256sum -- "$payload/share/ailo/server-dependencies.json")
if [[ $("$binary" --build-info) != \
      "$(printf 'target=%s\nserver_dependencies_sha256=%s' "$target" "${server_input%% *}")" ]]; then
  printf 'server-verify: executable does not match the musl build inputs\n' >&2
  exit 1
fi

# Exercise the exact packaged listener and native Bearer store on loopback.
# Model discovery is metadata-only and never downloads weights.
source "$root/tests/tls_fixture.sh"
ailo_test_tls "$work"
"$binary" key init "$work/auth"
token=$("$binary" key set "$work/auth" package-check)
"$binary" serve --port 0 --tls-cert "$work/cert.pem" --tls-key "$work/key.pem" \
  --auth-store "$work/auth" --state-path "$work/state" --store-key "$work/pouch.key" \
  --offline >"$work/port" 2>"$work/serve.log" &
server=$!
for ((attempt=0; attempt<100; ++attempt)); do
  [[ ! -s "$work/port" ]] || break
  kill -0 "$server" || break
  sleep 0.05
done
if ! read -r program listening on port_label port <"$work/port" ||
    [[ "$program $listening $on $port_label" != 'ailo listening on port' ||
       ! "$port" =~ ^[0-9]+$ ]]; then
  cat "$work/serve.log" >&2
  printf 'server-verify: packaged HTTPS listener failed to start\n' >&2
  exit 1
fi
printf 'header = "Authorization: Bearer %s"\n' "$token" |
  curl --silent --show-error --fail --noproxy '*' --cacert "$work/ca.pem" \
    --resolve "localhost:$port:127.0.0.1" --max-time 10 --config - \
    "https://localhost:$port/v1/models" |
  jq -e 'any(.data[]; .id == "ailo")' >/dev/null
kill -TERM "$server"
wait "$server"
server=
printf 'Verified static server archive %s.tar.gz\n' "$name"
