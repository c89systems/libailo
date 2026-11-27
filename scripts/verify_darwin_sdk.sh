#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
sdk=$1
description=$("$root/scripts/cpkt-toolchains.sh" discover arm64-apple-darwin)
otool= nm=
while IFS='=' read -r key value; do
  case "$key" in otool) otool=$value ;; nm) nm=$value ;; esac
done <<<"$description"
[[ -x "$otool" && -x "$nm" ]] || { printf 'darwin-sdk: complete local osxcross is required\n' >&2; exit 2; }
library="$sdk/lib/libailo.0.dylib"
[[ -f "$library" && -L "$sdk/lib/libailo.dylib" ]]
[[ -z $(find "$sdk/lib" \( -name '*.so*' -o -name '*pipewire*' -o -name 'libstdc++*' \) -print -quit) ]]
[[ $("$otool" -D "$library" | tail -1) == @rpath/libailo.0.dylib ]]
load=$("$otool" -l "$library")
rg -q 'minos 15\.0$' <<<"$load"
if rg -q 'cmd LC_RPATH' <<<"$load"; then
  printf 'darwin-sdk: unexpected dylib runtime search path\n' >&2
  exit 1
fi
while IFS= read -r file; do
  case "$file" in
    @rpath/*.dylib|/usr/lib/*.dylib|/System/Library/Frameworks/*) ;;
    *) printf 'darwin-sdk: unexpected install name %s\n' "$file" >&2; exit 1 ;;
  esac
done < <("$otool" -L "$library" | sed -n 's/^[[:space:]]*\([^[:space:]]*\) (compatibility version.*/\1/p')
while IFS= read -r -d '' file; do
  "$otool" -hv "$file" | awk '/^[[:space:]]*MH_MAGIC/ { seen=1; if ($2 != "ARM64") exit 1 } END { if (!seen) exit 1 }'
done < <(find "$sdk/lib" -type f \( -name '*.a' -o -name '*.dylib' \) -print0)
diff -u <(cat "$root/cmake"/ailo{,-native,-variadic,-macros,-model,-mnn}.exports | LC_ALL=C sort -u) \
  <("$nm" -gUj "$library" | sed 's/^_//' | LC_ALL=C sort -u)
"$root/scripts/verify_install_privacy.sh" "$sdk" "$otool"
mkdir -p "$root/build/install-tests"
work=$(mktemp -d "$root/build/install-tests/relocate-darwin.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
mv "$sdk" "$work/relocated SDK"
"$root/scripts/test_darwin_consumers.sh" "$work/relocated SDK"
printf 'Darwin ARM64 SDK: exact exports, relocatable install names, and installed consumer links passed\n'
