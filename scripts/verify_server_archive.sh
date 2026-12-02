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
trap 'cmake -E rm -rf "$work"' EXIT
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
printf 'Verified static server archive %s.tar.gz\n' "$name"
