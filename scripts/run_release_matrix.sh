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
  if [[ ! -e "$root/.git" || -n ${AILO_VERSION_OVERRIDE:-} ]]; then
    printf 'release-matrix: use a tagged Git checkout without a version override\n' >&2
    exit 2
  fi
  default_ref=$(git -C "$root" symbolic-ref --quiet --short refs/remotes/origin/HEAD || :)
  branch=$(git -C "$root" symbolic-ref --quiet --short HEAD || :)
  if [[ "$default_ref" != origin/* || "$branch" != "${default_ref#origin/}" ]]; then
    printf 'release-matrix: use the attached default branch\n' >&2
    exit 2
  fi
  status=$(git -C "$root" status --porcelain --untracked-files=normal)
  if [[ -n "$status" ]]; then
    printf 'release-matrix: use a clean worktree\n' >&2
    exit 2
  fi
  version=$("$root/scripts/release_version.sh" --require-release)
  git -C "$root" verify-commit HEAD
  python3 "$root/scripts/generate_native.py" --check --require-complete
  make -C "$root" clean
  output="$root/dist"
fi
mkdir -p "$output" "$root/build/packaging"
list=$(mktemp "$root/build/packaging/matrix.XXXXXXXX")
trap 'cmake -E rm -f "$list"' EXIT
for target in x86_64-linux-gnu x86_64-linux-musl aarch64-linux-gnu aarch64-linux-musl arm64-apple-darwin; do
  opts=(--preset "$target-release" --output-directory "$output")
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
  "$root/scripts/package_source.sh" --development --output "$output/libailo-$version.tar.gz"
  "$root/scripts/package_lua.sh" --development --output-directory "$output"
else
  "$root/scripts/package_source.sh" --output "$output/libailo-$version.tar.gz"
  "$root/scripts/package_lua.sh" --output-directory "$output"
fi
"$root/scripts/test_release_from_source.sh" "$output/libailo-$version.tar.gz"
printf 'libailo-%s.tar.gz\nlua-ailo-%s.tar.gz\nlua-ailo-%s-1.rockspec\nlua-ailo-%s-1.src.rock\n' "$version" "$version" "$version" "$version" >> "$list"
"$root/scripts/package_checksums.sh" "$output" "$version" "$list"
verify=()
if ! "$development"; then verify+=(--release); fi
"$root/scripts/verify_release_artifacts.sh" "${verify[@]}" "$output/libailo-$version-CHECKSUMS"
printf 'Four Linux SDKs, the Apple Silicon SDK, and the static musl server verified\n'
