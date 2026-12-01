#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# -eq 0 ]] || { printf 'Usage: test_source_archive.sh\n' >&2; exit 2; }
mkdir -p "$root/build/tests"
work=$(mktemp -d "$root/build/tests/source.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
version=$("$root/scripts/release_version.sh")
name=libailo-$version
first=$work/first/$name.tar.gz
second=$work/second/$name.tar.gz
bad=$work/bad/$name.tar.gz
(umask 022; "$root/scripts/package_source.sh" --development --output "$first")
(umask 077; "$root/scripts/package_source.sh" --development --output "$second")
cmp "$first" "$second"
"$root/scripts/verify_source_archive.sh" "$first"
wrong_version=9.8.7
if [[ "$version" == "$wrong_version" ]]; then wrong_version=1.2.3; fi
cp "$first" "$work/libailo-$wrong_version.tar.gz"
if "$root/scripts/verify_source_archive.sh" "$work/libailo-$wrong_version.tar.gz" >"$work/result" 2>&1; then
  printf 'source-test: wrong archive version was accepted\n' >&2; exit 1
fi
rg -q 'filename disagrees' "$work/result"
mkdir "$work/bad"
tar -xzf "$first" -C "$work/bad"
source_root=$work/bad/$name
printf 'unexpected input\n' > "$source_root/unexpected.txt"
tar -czf "$bad" -C "$work/bad" "$name"
if "$root/scripts/verify_source_archive.sh" "$bad" >"$work/result" 2>&1; then
  printf 'source-test: extra unmanifested file was accepted\n' >&2; exit 1
fi
rg -q 'unexpected.txt' "$work/result"
cmake -E rm "$source_root/unexpected.txt"
mkdir "$source_root/build"
tar -czf "$bad" -C "$work/bad" "$name"
if "$root/scripts/verify_source_archive.sh" "$bad" >"$work/result" 2>&1; then
  printf 'source-test: empty generated directory was accepted\n' >&2; exit 1
fi
rg -q 'generated directory' "$work/result"
cmake -E rm -rf "$source_root/build"
ln -s README.md "$source_root/link"
tar -czf "$bad" -C "$work/bad" "$name"
if "$root/scripts/verify_source_archive.sh" "$bad" >"$work/result" 2>&1; then
  printf 'source-test: archive symlink was accepted\n' >&2; exit 1
fi
rg -q 'links/special archive entries' "$work/result"
cmake -E rm "$source_root/link"
printf 'corrupt\n' >> "$source_root/README.md"
tar -czf "$bad" -C "$work/bad" "$name"
if "$root/scripts/verify_source_archive.sh" "$bad" >"$work/result" 2>&1; then
  printf 'source-test: checksum-corrupt source was accepted\n' >&2; exit 1
fi
rg -q 'checksum' "$work/result"
printf 'Deterministic source staging and negative source archive fixtures: passed\n'
