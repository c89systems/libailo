#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# -ge 1 && $# -le 2 && -d "$1/lib" ]] || { printf 'Usage: test_darwin_consumers.sh SDK [fixture.gguf]\n' >&2; exit 2; }
sdk=$(CDPATH= cd -- "$1" && pwd)
fixture=${2:-}
dep="$root/.cache/deps/arm64-apple-darwin"
mkdir -p "$root/build/install-tests"
work=$(mktemp -d "$root/build/install-tests/darwin.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
prefixes=("$sdk")
pcdirs=("$sdk/lib/pkgconfig")
for component in cpkt cpktmisc lonejson pslog liblql lockdc; do
  prefixes+=("$dep/$component/install")
  pcdirs+=("$dep/$component/install/lib/pkgconfig")
done
prefix_path=$(IFS=';'; printf '%s' "${prefixes[*]}")
pc_path=$(IFS=:; printf '%s' "${pcdirs[*]}")
if rg -l -F -e "$root" -e "$HOME" "$sdk/lib/cmake" "$sdk/lib/pkgconfig" "$sdk/share/ailo/dependencies.json"; then
  printf 'darwin-consumers: installed metadata contains a local path\n' >&2
  exit 1
fi
for mode in static shared pkg-static pkg-shared; do
  for cxx in OFF ON; do
    consumer="$work/$mode-$cxx"
    PKG_CONFIG_PATH= PKG_CONFIG_LIBDIR="$pc_path" cmake -S "$root/tests/install-consumer" -B "$consumer" -G Ninja \
      "-DCMAKE_TOOLCHAIN_FILE=$root/cmake/AiloToolchain.cmake" -DAILO_TARGET_ID=arm64-apple-darwin \
      "-DCMAKE_PREFIX_PATH=$prefix_path" "-DAILO_CONSUMER_KIND=$mode" "-DAILO_CONSUMER_CXX=$cxx" \
      "-DAILO_POLICY_ROOT=$root" "-DAILO_TEST_DEPENDENCY_ROOT=$dep" "-DAILO_TEST_PREFIX=$sdk"
    cmake --build "$consumer" --parallel 1
    if [[ -n "$fixture" ]]; then
      "$consumer/consumer" "$fixture"
      "$consumer/model_consumer" "$fixture"
    fi
  done
done
