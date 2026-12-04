#!/usr/bin/env bash
set -euo pipefail
# Canonical permissions make generated artifact bytes independent of umask.
umask 022
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
preset=
development=false
no_build=false
matrix_stage=false
server_mode=none
output_directory=
while [[ $# -gt 0 ]]; do
  case "$1" in
    --preset) [[ $# -ge 2 ]] || exit 2; preset=$2; shift 2 ;;
    --development) development=true; shift ;;
    --no-build) no_build=true; shift ;;
    --matrix-stage) matrix_stage=true; shift ;;
    --server|--with-server)
      [[ "$server_mode" == none ]] || { printf 'package: select one server packaging mode\n' >&2; exit 2; }
      server_mode=$1
      shift ;;
    --output-directory) [[ $# -ge 2 ]] || exit 2; output_directory=$2; shift 2 ;;
    *) printf 'Usage: package.sh [--server|--with-server] [--preset name] [--development --no-build --output-directory build/path]\n' >&2; exit 2 ;;
  esac
done
build_options=()
if [[ "$server_mode" != none ]]; then
  build_options+=(--server)
  preset=${preset:-x86_64-linux-musl-release}
else
  preset=${preset:-x86_64-linux-gnu-release}
fi
[[ "$preset" =~ ^[A-Za-z0-9_-]+$ ]] || { printf 'package: invalid preset\n' >&2; exit 2; }
if "$development"; then
  [[ -n "$output_directory" ]] || { printf 'package: development output directory must be explicit\n' >&2; exit 2; }
  version=$("$root/scripts/release_version.sh")
else
  if [[ ! "$preset" =~ ^((x86_64|aarch64)-linux-(gnu|musl)|arm64-apple-darwin)-release$ ||
        ( "$server_mode" != none && "$preset" != x86_64-linux-musl-release ) ]]; then
    printf 'package: release artifacts require the canonical target release preset\n' >&2
    exit 2
  fi
  release_head=$(git -C "$root" rev-parse HEAD)
  version=$("$root/scripts/release_version.sh" --require-release)
  output_directory=${output_directory:-"$root/dist"}
  "$no_build" && { printf 'package: --no-build is only a development verification surface\n' >&2; exit 2; }
fi
output_directory=$(realpath -m -- "$output_directory")
case "$output_directory" in "$root/build/"*|"$root/dist") ;; *) printf 'package: output must be repository build/ or dist/\n' >&2; exit 2 ;; esac
if "$development" && [[ "$output_directory" != "$root/build/"* ]]; then
  printf 'package: development artifacts cannot enter dist/\n' >&2; exit 2
fi
if "$matrix_stage" &&
    [[ "${output_directory%/*}" != "$root/build/packaging" ||
       "${output_directory##*/}" != release-matrix.???????? || ! -d "$output_directory" ]]; then
  printf 'package: matrix staging requires a private release-matrix directory\n' >&2
  exit 2
fi
if ! "$no_build"; then "$root/scripts/build.sh" --preset "$preset" "${build_options[@]}"; fi
binary="$root/build/$preset"
[[ -f "$binary/install/test-settings.txt" ]] || { printf 'package: configure/build the selected preset first\n' >&2; exit 2; }
target= strip_tool= built_version= built_commit=
while IFS='=' read -r key value; do
  case "$key" in
    target) target=$value ;;
    strip) strip_tool=$value ;;
    version) built_version=$value ;;
    source_commit) built_commit=$value ;;
  esac
done < "$binary/install/test-settings.txt"
[[ "$version" == "$built_version" && -x "$strip_tool" ]] || { printf 'package: stale configured version or missing selected strip tool; rebuild the preset\n' >&2; exit 2; }
if ! "$development"; then
  [[ "$preset" == "$target-release" ]] ||
    { printf 'package: configured target disagrees with the release preset\n' >&2; exit 2; }
  if [[ "$built_commit" != "$release_head" || $(git -C "$root" rev-parse HEAD) != "$release_head" ]]; then
    printf 'package: configured source does not match the signed release commit\n' >&2
    exit 2
  fi
  # The build prepares pinned llama headers for this target after the release clean.
  python3 "$root/scripts/generate_native.py" --check --require-complete \
    --llama-source "$root/.cache/deps-build/$target/llama/source"
fi
if [[ "$target" == arm64-apple-darwin && $(uname -s) != Linux ]]; then
  printf 'package: build Darwin SDK archives locally with Linux-host osxcross\n' >&2
  exit 2
fi
if [[ "$server_mode" != none && "$target" != x86_64-linux-musl ]]; then
  printf 'package: the ailo server requires x86_64-linux-musl\n' >&2
  exit 2
fi
if [[ "$server_mode" != none ]] &&
    ! cmp -s "$root/cmake/server-dependencies.json" "$binary/install/server-dependencies.json"; then
  printf 'package: stale server dependency inputs; rebuild the selected preset with --server\n' >&2
  exit 2
fi
mkdir -p "$root/build/packaging" "$output_directory"
work=$(mktemp -d "$root/build/packaging/products.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
epoch=${SOURCE_DATE_EPOCH:-0}
[[ "$epoch" =~ ^[0-9]+$ ]] || { printf 'package: invalid SOURCE_DATE_EPOCH\n' >&2; exit 2; }
archives=()
pack() {
  local product=$1 component=$2 name prefix file server_input expected_server_info
  name="$product-$version-$target"
  prefix="$work/$name"
  cmake --install "$binary" --prefix "$prefix" --component "$component" >"$work/$product-install.log"
  if [[ "$component" == ailo-server ]]; then
    [[ -x "$prefix/bin/ailo" ]] ||
      { printf 'package: build the selected preset with --server first\n' >&2; exit 2; }
    server_input=$(sha256sum -- "$prefix/share/ailo/server-dependencies.json")
    expected_server_info=$(printf 'target=%s\nserver_dependencies_sha256=%s' "$target" "${server_input%% *}")
    if [[ $("$prefix/bin/ailo" --build-info) != "$expected_server_info" ]]; then
      printf 'package: server executable does not match configured build inputs; rebuild the preset\n' >&2
      exit 2
    fi
    "$strip_tool" --strip-unneeded "$prefix/bin/ailo"
  else
    while IFS= read -r -d '' file; do
      case "$target:$file" in
        arm64-apple-darwin:*.a|arm64-apple-darwin:*.dylib) "$strip_tool" -S "$file" ;;
        *:*.a) "$strip_tool" --enable-deterministic-archives --strip-debug "$file" ;;
        *:*.so|*:*.so.*) "$strip_tool" --strip-unneeded "$file" ;;
      esac
    done < <(find "$prefix/lib" -type f -print0)
    cp "$root/docs/facade-coverage.json" "$prefix/share/ailo/facade-coverage.json"
  fi
  printf 'version=%s\ntarget=%s\ndevelopment=%s\n' "$version" "$target" "$development" > "$prefix/share/ailo/package.txt"
  if ! "$development"; then
    printf 'source_commit=%s\n' "$built_commit" >>"$prefix/share/ailo/package.txt"
  fi
  (
    cd -- "$prefix"
    find . -type l -printf '%P\t%l\n' | LC_ALL=C sort > PACKAGE-SYMLINKS.txt
    find . -type f ! -name PACKAGE-MANIFEST.sha256 -printf '%P\n' | LC_ALL=C sort | while IFS= read -r file; do sha256sum -- "$file"; done
  ) > "$prefix/PACKAGE-MANIFEST.sha256"
  tar --sort=name --mtime="@$epoch" --owner=0 --group=0 --numeric-owner -C "$work" -cf - "$name" | gzip -n > "$work/$name.tar.gz"
  # The matrix verifies its private, checksum-listed set before moving any
  # staged archive to the public output directory.
  if ! "$matrix_stage"; then
    if [[ "$component" == ailo-server ]]; then
      "$root/scripts/verify_server_archive.sh" "$work/$name.tar.gz" >&2
    elif ! "$development"; then
      "$root/scripts/verify_sdk_archive.sh" "$work/$name.tar.gz" >&2
    fi
  fi
  archives+=("$name.tar.gz")
}
case "$server_mode" in
  none) pack libailo ailo ;;
  --server) pack ailo ailo-server ;;
  --with-server)
    pack libailo ailo
    pack ailo ailo-server
    ;;
esac
for archive in "${archives[@]}"; do
  mv -- "$work/$archive" "$output_directory/$archive"
  printf '%s\n' "$output_directory/$archive"
done
