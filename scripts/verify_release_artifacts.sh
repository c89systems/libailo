#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
release=false
if [[ ${1:-} == --release ]]; then release=true; shift; fi
[[ $# -eq 1 && -f "$1" ]] || { printf 'Usage: verify_release_artifacts.sh [--release] libailo-X.Y.Z-CHECKSUMS\n' >&2; exit 2; }
manifest=$(realpath -- "$1")
directory=${manifest%/*}
name=${manifest##*/}
[[ "$name" =~ ^libailo-([0-9]+\.[0-9]+\.[0-9]+)-CHECKSUMS$ ]] || { printf 'artifact-verify: invalid checksum manifest name\n' >&2; exit 2; }
version=${BASH_REMATCH[1]}
while IFS= read -r named; do
  [[ "$named" == "$name" ]] || { printf 'artifact-verify: stale checksum manifest\n' >&2; exit 1; }
done < <(find "$directory" -maxdepth 1 -type f -name 'libailo-*-CHECKSUMS' -printf '%f\n')
mkdir -p "$root/build/packaging"
work=$(mktemp -d "$root/build/packaging/verify-set.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
: > "$work/expected"
while IFS= read -r row; do
  [[ "$row" =~ ^[0-9a-f]{64}[[:space:]][[:space:]](.+)$ ]] || { printf 'artifact-verify: malformed checksum manifest\n' >&2; exit 1; }
  file=${BASH_REMATCH[1]}
  [[ "$file" != */* && ( "$file" == "ailo-$version-x86_64-linux-musl.tar.gz" || "$file" == "libailo-$version"*.tar.gz || "$file" == "lua-ailo-$version.tar.gz" || "$file" == "lua-ailo-$version-1.rockspec" || "$file" == "lua-ailo-$version-1.src.rock" ) && -f "$directory/$file" && ! -L "$directory/$file" ]] || { printf 'artifact-verify: missing/escaping artifact\n' >&2; exit 1; }
  printf '%s\n' "$file" >> "$work/expected"
done < "$manifest"
[[ -s "$work/expected" ]] || { printf 'artifact-verify: empty manifest\n' >&2; exit 1; }
LC_ALL=C sort "$work/expected" -o "$work/expected"
[[ -z $(uniq -d "$work/expected") ]] || { printf 'artifact-verify: duplicate artifact\n' >&2; exit 1; }
if "$release"; then
  {
    for target in x86_64-linux-gnu x86_64-linux-musl aarch64-linux-gnu aarch64-linux-musl arm64-apple-darwin; do
      printf 'libailo-%s-%s.tar.gz\n' "$version" "$target"
    done
    printf 'ailo-%s-x86_64-linux-musl.tar.gz\nlibailo-%s.tar.gz\nlua-ailo-%s.tar.gz\nlua-ailo-%s-1.rockspec\nlua-ailo-%s-1.src.rock\n' \
      "$version" "$version" "$version" "$version" "$version"
  } | LC_ALL=C sort > "$work/release"
  cmp -s "$work/release" "$work/expected" || { printf 'artifact-verify: release requires the complete artifact matrix\n' >&2; exit 1; }
fi
find "$directory" -maxdepth 1 -type f \( -name 'ailo-*.tar.gz' -o -name 'libailo-*.tar.gz' -o -name 'lua-ailo-*.tar.gz' -o -name 'lua-ailo-*.rockspec' -o -name 'lua-ailo-*.src.rock' \) -printf '%f\n' | LC_ALL=C sort > "$work/actual"
diff -u "$work/expected" "$work/actual" || { printf 'artifact-verify: stale or unlisted artifact\n' >&2; exit 1; }
(cd "$directory" && sha256sum --strict -c "${manifest##*/}")
source_mode=()
lua_mode=()
if "$release"; then
  while IFS= read -r file; do
    case "$file" in
      ailo-*.tar.gz|libailo-*-linux-*.tar.gz|libailo-*-apple-darwin.tar.gz)
        tar -xOzf "$directory/$file" "${file%.tar.gz}/share/ailo/package.txt" >"$work/$file.txt" || exit 1
        [[ $(rg '^development=' "$work/$file.txt") == development=false ]] || {
          printf 'artifact-verify: development or unmarked runtime package %s\n' "$file" >&2
          exit 1
        }
        ;;
    esac
  done < "$work/expected"
  signed_commit=$(git -C "$root" rev-parse HEAD)
  signed_version=$("$root/scripts/release_version.sh" --require-release)
  [[ "$version" == "$signed_version" && $(git -C "$root" rev-parse HEAD) == "$signed_commit" ]] || {
    printf 'artifact-verify: version disagrees with the signed release\n' >&2
    exit 1
  }
  for metadata in "$work/"*.tar.gz.txt; do
    [[ $(rg '^source_commit=' "$metadata") == "source_commit=$signed_commit" ]] || {
      file=${metadata##*/}
      printf 'artifact-verify: %s was built from a different source commit\n' "${file%.txt}" >&2
      exit 1
    }
  done
  source_mode+=(--release)
  lua_mode+=(--source-commit "$signed_commit")
fi
while IFS= read -r file; do
  if [[ "$file" == ailo-* ]]; then
    "$root/scripts/verify_server_archive.sh" "$directory/$file"
  elif [[ "$file" == lua-ailo-* ]]; then
    "$root/scripts/verify_lua_artifact.sh" "${lua_mode[@]}" "$directory/$file"
  elif [[ "$file" == "libailo-$version.tar.gz" ]]; then
    "$root/scripts/verify_source_archive.sh" "${source_mode[@]}" "$directory/$file"
  else
    "$root/scripts/verify_sdk_archive.sh" "$directory/$file"
  fi
done < "$work/expected"
if "$release" && [[ $(git -C "$root" rev-parse HEAD) != "$signed_commit" ]]; then
  printf 'artifact-verify: the signed release commit changed during verification\n' >&2
  exit 1
fi
printf 'Checksum-listed artifact set verified\n'
