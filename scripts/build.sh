#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
preset=debug
configure_only=false
while [[ $# -gt 0 ]]; do
  case "$1" in
    --preset) [[ $# -ge 2 ]] || { printf 'build: --preset requires a value\n' >&2; exit 2; }; preset=$2; shift 2 ;;
    --configure-only) configure_only=true; shift ;;
    *) printf 'Usage: scripts/build.sh [--preset name] [--configure-only]\n' >&2; exit 2 ;;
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
examples=ON
while IFS='=' read -r key value; do
  case "$key" in target) target=$value ;; vulkan) vulkan=$value ;; examples) examples=$value ;; esac
done < "$result"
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
  --component liblql --component lockdc --component llama --component mnn --component parakeet)
if [[ "$examples" == ON ]]; then
  dependencies+=(--component vox)
fi
if [[ "$target" != arm64-apple-darwin ]]; then
  dependencies+=(--component pipewire)
fi
"$root/scripts/deps.sh" --target "$target" "${dependencies[@]}"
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
cmake --preset "$preset" "-DAILO_VERSION_OVERRIDE:STRING=${AILO_VERSION_OVERRIDE:-}"
if ! "$configure_only"; then
  cmake --build --preset "$preset" --parallel "$jobs"
fi
