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

# A validly checksummed archive with unformatted source must fail before its
# test target runs. The disposable Makefile can expose an in-place formatter.
fixture=$work/smoke/libailo-0.0.0
smoke_archive=$work/smoke/libailo-0.0.0.tar.gz
mkdir -p "$fixture/cmake"
printf '0.0.0\n' >"$fixture/VERSION"
printf '%s\n' Makefile cmake/source-manifest.txt payload.c >"$fixture/cmake/source-manifest.txt"
cat >"$fixture/Makefile" <<'MAKE'
.PHONY: finalize-slice format format-check test
finalize-slice: format test format-check
format:
	@printf 'formatted\n' >payload.c
format-check:
	@rg -qx formatted payload.c || { printf 'fixture needs formatting\n' >&2; exit 1; }
test:
	@printf 'fixture tests ran\n'
MAKE
stage_smoke() {
  printf '%s\n' "$1" >"$fixture/payload.c"
  (
    cd "$fixture"
    while IFS= read -r file; do sha256sum -- "$file"; done <cmake/source-manifest.txt
    sha256sum VERSION
  ) >"$fixture/SOURCE-MANIFEST.sha256"
  tar -czf "$smoke_archive" -C "$work/smoke" libailo-0.0.0
}
stage_smoke unformatted
if "$root/scripts/test_release_from_source.sh" "$smoke_archive" >"$work/result" 2>&1; then
  printf 'source-test: smoke accepted unformatted archived bytes\n' >&2; exit 1
fi
rg -q 'fixture needs formatting' "$work/result"
if rg -q 'fixture tests ran' "$work/result"; then exit 1; fi
stage_smoke formatted
"$root/scripts/test_release_from_source.sh" "$smoke_archive" >"$work/result" 2>&1
rg -q 'fixture tests ran' "$work/result"
mkdir "$fixture/.github"
printf '%s\n' "$root/private" >"$fixture/.github/hidden.txt"
printf '%s\n' .github/hidden.txt >>"$fixture/cmake/source-manifest.txt"
stage_smoke formatted
if "$root/scripts/verify_source_archive.sh" "$smoke_archive" >"$work/result" 2>&1; then
  printf 'source-test: local path in manifest-listed hidden file was accepted\n' >&2; exit 1
fi
rg -q 'local path in source payload' "$work/result"

# Stage the same content after changing the checkout's group write bits.
checkout=$work/permissions
mkdir -p "$checkout/scripts" "$checkout/cmake"
cp "$root/scripts/"{stage_release_sources,version_parser}.sh "$checkout/scripts/"
printf '%s\n' data.txt tool.sh >"$checkout/cmake/source-manifest.txt"
printf 'data\n' >"$checkout/data.txt"
printf '#!/bin/sh\nexit 0\n' >"$checkout/tool.sh"
for directory in first second; do
  if [[ "$directory" == first ]]; then
    chmod 0644 "$checkout/data.txt"
    chmod 0755 "$checkout/tool.sh"
  else
    chmod 0664 "$checkout/data.txt"
    chmod 0775 "$checkout/tool.sh"
  fi
  stage="$checkout/build/$directory"
  "$checkout/scripts/stage_release_sources.sh" "$stage/libailo-0.0.0" 0.0.0
  tar --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner \
    -czf "$stage/package.tar.gz" -C "$stage" libailo-0.0.0
done
cmp "$checkout/build/first/package.tar.gz" "$checkout/build/second/package.tar.gz"
printf 'Deterministic source staging and negative source archive fixtures: passed\n'
