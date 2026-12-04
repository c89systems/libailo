#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
development=false
output=
while [[ $# -gt 0 ]]; do
  case "$1" in
    --development) development=true; shift ;;
    --output-directory) [[ $# -ge 2 ]] || exit 2; output=$2; shift 2 ;;
    *) printf 'Usage: run_release_matrix.sh [--development --output-directory build/path]\n' >&2; exit 2 ;;
  esac
done
if "$development"; then
  [[ -n "$output" ]] || { printf 'release-matrix: explicit development output required\n' >&2; exit 2; }
  output=$(realpath -m -- "$output")
  [[ "$output" == "$root/build/"* ]] || { printf 'release-matrix: development output must be under build/\n' >&2; exit 2; }
  version=$("$root/scripts/release_version.sh")
else
  version=$("$root/scripts/release_version.sh" --require-release)
  make -C "$root" clean
  output="$root/dist"
fi
mkdir -p "$output" "$root/build/packaging"
stage=$(mktemp -d "$root/build/packaging/release-matrix.XXXXXXXX")
trap 'cmake -E rm -r "$stage"' EXIT
list="$stage/expected-artifacts"
for target in x86_64-linux-gnu x86_64-linux-musl aarch64-linux-gnu aarch64-linux-musl arm64-apple-darwin; do
  opts=(--preset "$target-release" --matrix-stage --output-directory "$stage")
  if "$development"; then opts+=(--development); fi
  if [[ "$target" == x86_64-linux-musl ]]; then opts+=(--with-server); fi
  "$root/scripts/package.sh" "${opts[@]}"
  case "$target" in
    x86_64-linux-gnu)
      ctest --test-dir "$root/build/$target-release" --output-on-failure -j1
      "$root/scripts/lua.sh" test "$target-release"
      ;;
    x86_64-linux-musl)
      ctest --test-dir "$root/build/$target-release" --output-on-failure -j1
      bash "$root/tests/test_release_serving.sh" "$stage/ailo-$version-$target.tar.gz" \
        "$root/build/$target-release" \
        "$root/.cache/deps-build/$target/parakeet/source/tests/fixtures/two_speakers.wav"
      ;;
    *) "$root/scripts/test_install_tree.sh" "$target-release" ;;
  esac
  printf 'libailo-%s-%s.tar.gz\n' "$version" "$target" >> "$list"
  if [[ "$target" == x86_64-linux-musl ]]; then
    printf 'ailo-%s-%s.tar.gz\n' "$version" "$target" >> "$list"
  fi
done
# Existing four-target QEMU scalar/bridge coverage is mandatory, never a skip.
"$root/scripts/test_scalar_matrix.sh"
if "$development"; then
  "$root/scripts/package_source.sh" --development --output "$stage/libailo-$version.tar.gz"
  "$root/scripts/package_lua.sh" --development --output-directory "$stage"
else
  "$root/scripts/package_source.sh" --output "$stage/libailo-$version.tar.gz"
  "$root/scripts/package_lua.sh" --output-directory "$stage"
fi
"$root/scripts/test_release_from_source.sh" "$stage/libailo-$version.tar.gz"
printf 'libailo-%s.tar.gz\nlua-ailo-%s.tar.gz\nlua-ailo-%s-1.rockspec\nlua-ailo-%s-1.src.rock\n' "$version" "$version" "$version" "$version" >> "$list"
manifest="libailo-$version-CHECKSUMS"
"$root/scripts/package_checksums.sh" "$stage" "$version" "$list"
verify=()
if ! "$development"; then verify+=(--release); fi
"$root/scripts/verify_release_artifacts.sh" "${verify[@]}" "$stage/$manifest"

shopt -s nullglob
for prior in "$output/"ailo-*.tar.gz "$output/"libailo-*.tar.gz "$output/"lua-ailo-*.tar.gz \
    "$output/"lua-ailo-*.rockspec "$output/"lua-ailo-*.src.rock "$output/"libailo-*-CHECKSUMS; do
  name=${prior##*/}
  if [[ ! -f "$prior" || -L "$prior" ]] ||
      { [[ "$name" != "$manifest" ]] && ! rg -Fxq -- "$name" "$list"; }; then
    printf 'release-matrix: stale or invalid output %s\n' "$prior" >&2
    exit 1
  fi
done
while IFS= read -r name; do
  mv -fT -- "$stage/$name" "$output/$name"
done <"$list"
mv -fT -- "$stage/$manifest" "$output/$manifest"
printf 'Four Linux SDKs, the Apple Silicon SDK, and the static musl server verified\n'
