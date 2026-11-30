#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
preset=debug
configure_only=false
test_knurl=OFF
build_server=OFF
while [[ $# -gt 0 ]]; do
  case "$1" in
    --preset) [[ $# -ge 2 ]] || { printf 'build: --preset requires a value\n' >&2; exit 2; }; preset=$2; shift 2 ;;
    --configure-only) configure_only=true; shift ;;
    --test-knurl) test_knurl=ON; shift ;;
    --server) build_server=ON; shift ;;
    *) printf 'Usage: scripts/build.sh [--preset name] [--configure-only] [--test-knurl] [--server]\n' >&2; exit 2 ;;
  esac
done
jobs=${AILO_JOBS:-2}
[[ "$jobs" =~ ^[1-9][0-9]*$ ]] || { printf 'build: AILO_JOBS must be a positive integer\n' >&2; exit 2; }
[[ "$preset" =~ ^[a-zA-Z0-9_-]+$ ]] || { printf 'build: invalid preset name\n' >&2; exit 2; }
mkdir -p "$root/build/presets"
result="$root/build/presets/$preset.txt"
cmake -DAILO_PRESET="$preset" -DAILO_PRESET_RESULT="$result" -P "$root/cmake/AiloPreset.cmake"
target=x86_64-linux-gnu
vulkan=ON
while IFS='=' read -r key value; do
  case "$key" in target) target=$value ;; vulkan) vulkan=$value ;; esac
done < "$result"
if [[ ( "$test_knurl" == ON || "$build_server" == ON ) && "$target" != x86_64-linux-musl ]]; then
  printf 'build: --server and --test-knurl require the x86_64-linux-musl target\n' >&2
  exit 2
fi
cd -- "$root"
if [[ "$target" != arm64-apple-darwin || $(uname -s) != Darwin ]]; then
  "$root/scripts/cpkt-toolchains.sh" ensure "$target" >/dev/null
else
  "$root/scripts/require-host-bash.sh"
fi
if [[ "$vulkan" == ON ]]; then
  "$root/scripts/cpkt-toolchains.sh" ensure x86_64-linux-gnu >/dev/null
fi
dependencies=(--component cpkt --component cpktmisc --component lonejson --component pslog
  --component liblql --component lockdc --component llama --component mnn
  --component opus --component libopusenc --component flac --component glint
  --component parakeet --component vox)
if [[ "$target" != arm64-apple-darwin ]]; then
  dependencies+=(--component pipewire)
fi
"$root/scripts/deps.sh" --target "$target" "${dependencies[@]}"
if [[ "$test_knurl" == ON || "$build_server" == ON ]]; then
  knurl_args=("-DAILO_TARGET_ID=$target" -DAILO_DEPENDENCY=libknurl
    "-DAILO_DEPENDENCY_LOCK=$root/cmake/server-dependencies.json")
  if [[ -n "${CPKT_DEPENDENCY_CACHE:-}" ]]; then
    knurl_args+=("-DCPKT_DEPENDENCY_CACHE=$CPKT_DEPENDENCY_CACHE")
  fi
  cmake "${knurl_args[@]}" -P "$root/cmake/AiloDependencies.cmake"
fi
if [[ "$target" != arm64-apple-darwin ]]; then
  bash "$root/scripts/build-pipewire.sh" "$target" "$jobs"
fi
helper="$root/.cache/deps-build/$target/llama/build/ggml/src/ggml-vulkan/vulkan-shaders-gen-prefix"
cache="$helper/src/vulkan-shaders-gen-build/CMakeCache.txt"
if [[ -f "$cache" ]] && rg -q '^CMAKE_C(X{2})?_COMPILER:(FILEPATH|STRING)=/usr/' "$cache"; then
  cmake -E rm -rf "$helper"
fi

if [[ "$vulkan" == ON ]]; then
  "$root/scripts/build-gpu-deps.sh" --target "$target" --component vulkan-loader
fi
cmake --preset "$preset" "-DAILO_VERSION_OVERRIDE:STRING=${AILO_VERSION_OVERRIDE:-}" \
  "-DAILO_TEST_KNURL:BOOL=$test_knurl" "-DAILO_BUILD_SERVER:BOOL=$build_server"
if ! "$configure_only"; then
  cmake --build --preset "$preset" --parallel "$jobs"
fi
