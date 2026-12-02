#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# -eq 1 && "$1" =~ ^[A-Za-z0-9_-]+$ ]] || { printf 'Usage: test_install_tree.sh preset\n' >&2; exit 2; }
binary="$root/build/$1"
[[ -f "$binary/install/test-settings.txt" ]] || { printf 'install-tree: configure/build the preset first\n' >&2; exit 2; }
target= cc= sysroot= nm= readelf= strip_tool= toolchain=
while IFS='=' read -r key value; do
  case "$key" in target) target=$value ;; cc) cc=$value ;; sysroot) sysroot=$value ;; nm) nm=$value ;; readelf) readelf=$value ;; strip) strip_tool=$value ;; toolchain) toolchain=$value ;; esac
done < "$binary/install/test-settings.txt"
[[ "$target" =~ ^(arm64-apple-darwin|(x86_64|aarch64)-linux-(gnu|musl))$ ]] || { printf 'install-tree: unsupported target %s\n' "$target" >&2; exit 2; }
mkdir -p "$root/build/install-tests"
work=$(mktemp -d "$root/build/install-tests/$1.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
cmake --install "$binary" --prefix "$work/original" --component ailo >"$work/install.log"
if [[ "$target" == arm64-apple-darwin ]]; then
  args=()
  if [[ $(uname -s) == Darwin ]]; then
    fixture="$binary/model-fixtures/tiny-llama.gguf"
    if [[ ! -f "$fixture" ]]; then
      cmake "-DAILO_FIXTURE_WRITER=$binary/ailo_model_fixture" "-DAILO_MODEL_FIXTURE=$fixture" \
        -P "$root/tests/test_model_fixture.cmake"
    fi
    args+=("$fixture")
  fi
  "$root/scripts/test_darwin_consumers.sh" "$work/original" "${args[@]}"
  mv "$work/original" "$work/relocated sdk"
  "$root/scripts/test_darwin_consumers.sh" "$work/relocated sdk" "${args[@]}"
  exit 0
fi
mv "$work/original" "$work/relocated sdk"
prefix="$work/relocated sdk"
while IFS= read -r -d '' file; do
  case "$file" in *.a) "$strip_tool" --enable-deterministic-archives --strip-debug "$file" ;; *.so|*.so.*) "$strip_tool" --strip-unneeded "$file" ;; esac
done < <(find "$prefix/lib" -type f -print0)
# Scan extracted bytes, not only the install staging directory.
(cd "$work" && cmake -E tar czf sdk.tar.gz --format=gnutar 'relocated sdk')
mkdir "$work/extracted"
(cd "$work/extracted" && cmake -E tar xf "$work/sdk.tar.gz")
prefix="$work/extracted/relocated sdk"
"$root/scripts/verify_install_privacy.sh" "$prefix" "$readelf"
dep="$root/.cache/deps/$target"
execution=()
if [[ "$target" == aarch64-* ]]; then
  command -v qemu-aarch64 >/dev/null
  loaders=()
  for file in "$sysroot"/lib/ld-linux*.so* "$sysroot"/lib/ld-musl*.so*; do
    [[ ! -f "$file" ]] || loaders+=("$file")
  done
  [[ ${#loaders[@]} == 1 ]] || { printf 'install-tree: expected one pinned ELF loader\n' >&2; exit 1; }
  runtime_path="$sysroot/lib:$sysroot/usr/lib:$sysroot/usr/lib64:$prefix/lib:$prefix/lib/ailo/native"
  collection_root=$(realpath -- "$(dirname -- "$(dirname -- "$cc")")")
  for library in libstdc++.so.6 libgcc_s.so.1; do
    file=$("$cc" "-print-file-name=$library")
    [[ -f "$file" ]] || { printf 'install-tree: missing compiler runtime %s\n' "$library" >&2; exit 1; }
    file=$(realpath -- "$file")
    [[ "$file" == "$collection_root/"* ]] || { printf 'install-tree: compiler runtime escaped its collection\n' >&2; exit 1; }
    runtime_path+=":$(dirname -- "$file")"
  done
  for component in cpkt cpktmisc lonejson pslog lockdc liblql; do
    runtime_path+=":$dep/$component/install/lib"
  done
fi
execution_for() {
  execution=()
  if [[ "$target" == aarch64-* ]]; then
    execution=(qemu-aarch64 -L /)
    local headers
    headers=$("$readelf" -l "$1")
    if [[ "$headers" == *INTERP* ]]; then
      # Loading explicitly avoids redirecting open("/") into the toolchain.
      if [[ "$target" == aarch64-linux-gnu ]]; then
        [[ -f "$binary/qemu-tests/libailo_qemu_glibc_guards.so" ]] || {
          printf 'install-tree: build the QEMU glibc guard test preload first\n' >&2; exit 1;
        }
        execution+=(-E GLIBC_TUNABLES=glibc.pthread.stack_cache_size=0
          "${loaders[0]}" --preload "$binary/qemu-tests/libailo_qemu_glibc_guards.so"
          --library-path "$runtime_path")
      else
        execution+=("${loaders[0]}" --library-path "$runtime_path")
      fi
    fi
  fi
}
fixture="$binary/model-fixtures/tiny-llama.gguf"
execution_for "$binary/ailo_model_fixture"
fixture_runner=$(IFS=';'; printf '%s' "${execution[*]}")
cmake "-DAILO_FIXTURE_WRITER=$binary/ailo_model_fixture" \
  "-DAILO_FIXTURE_RUNNER=$fixture_runner" "-DAILO_MODEL_FIXTURE=$fixture" \
  -P "$root/tests/test_model_fixture.cmake"
if rg -a -l -F -e "$root" -e "$HOME" "$prefix/lib/cmake" "$prefix/lib/pkgconfig" "$prefix/share/ailo/dependencies.json"; then
  printf 'install-tree: installed metadata contains a local path\n' >&2
  exit 1
fi
for header in "$prefix/include/ailo/"*.h; do
  [[ -f "$root/include/ailo/${header##*/}" || "${header##*/}" == version.h ]] || { printf 'install-tree: leaked header %s\n' "$header" >&2; exit 1; }
done
if cmake -S "$root/tests/install-consumer" -B "$work/missing-sdk" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DAILO_TARGET_ID="$target" \
    "-Dailo_DIR=$prefix/lib/cmake/ailo" "-Dailo_EXTERNAL_ROOT=$work/missing" \
    -DAILO_CONSUMER_KIND=static "-DAILO_POLICY_ROOT=$root" \
    "-DAILO_TEST_DEPENDENCY_ROOT=$dep" "-DAILO_TEST_PREFIX=$prefix" >"$work/missing.log" 2>&1; then
  printf 'install-tree: missing external SDK was silently accepted\n' >&2
  exit 1
fi
rg -q 'cpkt >= 0.8.0' "$work/missing.log"
[[ ! -d "$prefix/include/ggml" && ! -f "$prefix/include/llama.h" ]] || { printf 'install-tree: native headers leaked\n' >&2; exit 1; }
wrong_misc="$work/wrong-cpktmisc"
mkdir -p "$wrong_misc/lib/cmake/CpktMisc" "$wrong_misc/lib/cmake/CpktFfi" "$wrong_misc/share/cpkt/packages"
printf '%s\n' '{"target_id":"wrong-target"}' >"$wrong_misc/share/cpkt/packages/misc.json"
printf '%s\n' 'message(FATAL_ERROR "Wrong-target CpktMisc config was loaded")' >"$wrong_misc/lib/cmake/CpktMisc/CpktMiscConfig.cmake"
printf '%s\n' 'message(FATAL_ERROR "Wrong-target CpktFfi config was loaded")' >"$wrong_misc/lib/cmake/CpktFfi/CpktFfiConfig.cmake"
cp "$dep/cpktmisc/install/lib/cmake/CpktFfi/CpktFfiConfigVersion.cmake" "$wrong_misc/lib/cmake/CpktFfi/"
old_core="$work/older-cpkt"
wrong_core="$work/wrong-cpkt"
other_ssl="$work/foreign-openssl/lib/cmake/OpenSSL"
mkdir -p "$old_core/lib/cmake/CpktCore" "$old_core/share/cpkt/packages" \
  "$wrong_core/lib/cmake/CpktCore" "$wrong_core/share/cpkt/packages" "$other_ssl"
printf '{"target_id":"%s","release_version":"0.7.0"}\n' "$target" >"$old_core/share/cpkt/packages/core.json"
printf '%s\n' 'set(PACKAGE_VERSION "0.7.0")' 'set(PACKAGE_VERSION_COMPATIBLE FALSE)' >"$old_core/lib/cmake/CpktCore/CpktCoreConfigVersion.cmake"
printf '%s\n' 'message(FATAL_ERROR "Unsupported older cpkt config was loaded")' >"$old_core/lib/cmake/CpktCore/CpktCoreConfig.cmake"
printf '%s\n' '{"target_id":"wrong-target","release_version":"0.8.0"}' >"$wrong_core/share/cpkt/packages/core.json"
cp "$dep/cpkt/install/lib/cmake/CpktCore/CpktCoreConfigVersion.cmake" "$wrong_core/lib/cmake/CpktCore/"
printf '%s\n' 'message(FATAL_ERROR "Wrong-target cpkt Core config was loaded")' >"$wrong_core/lib/cmake/CpktCore/CpktCoreConfig.cmake"
cp "$dep/cpkt/install/lib/cmake/OpenSSL/OpenSSLConfigVersion.cmake" "$other_ssl/"
ln -s "$dep/cpktmisc/install" "$work/cpktmisc-link"
bad_pslog="$work/incompatible-pslog"
# Keep genuine version and target metadata, but make the static archive
# unusable. The test works without installing a second architecture's SDK.
mkdir -p "$bad_pslog/lib"
cp -r "$dep/pslog/install/lib/cmake" "$bad_pslog/lib/"
ln -s "$dep/pslog/install/include" "$bad_pslog/include"
printf '!<arch>\n' >"$bad_pslog/lib/libpslog.a"
cat >"$other_ssl/OpenSSLConfig.cmake" <<'EOF'
add_library(OpenSSL::Crypto UNKNOWN IMPORTED)
set_target_properties(OpenSSL::Crypto PROPERTIES
  IMPORTED_LOCATION "${CMAKE_CURRENT_LIST_DIR}/../../libcrypto${CMAKE_SHARED_LIBRARY_SUFFIX}")
EOF
modes=(static shared shared-without-CpktCore shared-without-ZLIB shared-without-CpktMisc
  shared-without-compatible-CpktMisc shared-without-compatible-OpenSSL
  shared-without-compatible-archives static-required-incompatible-archives
  static-required-mixed static-optional-mixed static-optional-core static-optional-openssl
  static-optional-root static-optional-dir static-optional-symlink pkg-static pkg-shared)
case "$target" in
  *-musl) other_target="${target%-musl}-gnu" ;;
  *-gnu) other_target="${target%-gnu}-musl" ;;
esac
other_lockdc="$root/.cache/deps/$other_target/lockdc/install"
# When both release SDKs are prepared, put the wrong libc before the right
# one. Both have the same ELF machine and a compatible package version.
if [[ -f "$other_lockdc/lib/liblockdc.a" ]]; then
  modes+=(static-required-incompatible-libc shared-without-compatible-libc)
fi
for mode in "${modes[@]}"; do
  for language in OFF ON; do
    if [[ "$language" == ON && ( "$mode" == shared-without-* || "$mode" == static-optional-* || "$mode" == static-required-* ) ]]; then
      continue
    fi
    consumer="$work/$mode-$language"
    prefixes="$prefix;$dep/lonejson/install;$dep/cpktmisc/install;$dep/pslog/install;$dep/lockdc/install;$dep/liblql/install"
    discovery=()
    if [[ "$mode" == static && "$language" == OFF ]]; then
      discovery+=("-Dailo_EXTERNAL_ROOT=$dep/cpkt/install")
    else
      prefixes+=";$dep/cpkt/install"
    fi
    if [[ "$mode" == shared-without-compatible-CpktMisc ]]; then
      discovery+=("-DCpktMisc_DIR=$wrong_misc/lib/cmake/CpktMisc")
    elif [[ "$mode" == *compatible-archives ]]; then
      discovery+=("-Dpslog_DIR=$bad_pslog/lib/cmake/pslog")
    elif [[ "$mode" == *compatible-libc ]]; then
      prefixes="$other_lockdc;$prefixes"
    elif [[ "$mode" == shared-without-* && "$mode" != shared-without-compatible-* ]]; then
      discovery+=("-DCMAKE_DISABLE_FIND_PACKAGE_${mode#shared-without-}=ON")
    elif [[ "$mode" == static-*-mixed ]]; then
      prefixes="$wrong_core;$wrong_misc;$prefixes"
    elif [[ "$mode" == static-optional-core ]]; then
      prefixes="$old_core;$prefixes"
    elif [[ "$mode" == static-optional-openssl ]]; then
      discovery+=("-DOpenSSL_DIR=$other_ssl")
    elif [[ "$mode" == static-optional-root ]]; then
      discovery+=("-DCpktMisc_ROOT=$dep/cpktmisc/install")
      prefixes="$wrong_misc;$prefixes"
    elif [[ "$mode" == static-optional-dir ]]; then
      discovery+=("-DCpktMisc_DIR=$dep/cpktmisc/install/lib/cmake/CpktMisc")
      prefixes="$wrong_misc;$prefixes"
    elif [[ "$mode" == static-optional-symlink ]]; then
      prefixes="$work/cpktmisc-link;$prefixes"
    fi
    configure=(cmake -S "$root/tests/install-consumer" -B "$consumer" -G Ninja \
      -DCMAKE_TOOLCHAIN_FILE="$toolchain" -DAILO_TARGET_ID="$target" \
      -DCMAKE_BUILD_TYPE=Debug "-DCMAKE_PREFIX_PATH=$prefixes" "${discovery[@]}" \
      "-DAILO_CONSUMER_KIND=$mode" "-DAILO_CONSUMER_CXX=$language" \
      "-DAILO_POLICY_ROOT=$root" "-DAILO_TEST_DEPENDENCY_ROOT=$dep" "-DAILO_TEST_PREFIX=$prefix")
    if [[ "$mode" == static-required-incompatible-* ]]; then
      if "${configure[@]}" >"$work/incompatible.log" 2>&1; then
        printf 'install-tree: unusable static archive was silently accepted\n' >&2
        exit 1
      fi
      rg -Fq "ailo::static requires dependency archives for $target" "$work/incompatible.log"
      if [[ "$mode" == static-required-incompatible-libc ]]; then
        rg -Fq "lockdc::static has an incompatible libc ABI" "$work/incompatible.log"
        printf 'Mixed %s and %s lockdc SDKs rejected for required static discovery\n' "$other_target" "$target"
      else
        rg -Fq "pslog::pslog_static has an incompatible archive" "$work/incompatible.log"
      fi
      continue
    fi
    cmake -E env "PKG_CONFIG_PATH=$prefix/lib/pkgconfig:$dep/cpkt/install/lib/pkgconfig:$dep/lonejson/install/lib/pkgconfig:$dep/cpktmisc/install/lib/pkgconfig:$dep/pslog/install/lib/pkgconfig:$dep/lockdc/install/lib/pkgconfig:$dep/liblql/install/lib/pkgconfig" "${configure[@]}"
    cmake --build "$consumer" --parallel 1
    execution_for "$consumer/consumer"
    "${execution[@]}" "$consumer/consumer" "$fixture"
    execution_for "$consumer/model_consumer"
    "${execution[@]}" "$consumer/model_consumer" "$fixture" >"$consumer/model.log" 2>&1 || { tail -25 "$consumer/model.log" >&2; exit 1; }
    rg -q 'C89 CPU GGUF inference.*passed' "$consumer/model.log"
    executables=(consumer model_consumer)
    if [[ "$language" == OFF ]]; then
      execution_for "$consumer/routes_consumer"
      XDG_STATE_HOME="$consumer/state" XDG_CONFIG_HOME="$consumer/config" \
        XDG_CACHE_HOME="$consumer/cache" "${execution[@]}" "$consumer/routes_consumer" "$fixture"
      executables+=(routes_consumer)
    fi
    if [[ "$mode" == static* || "$mode" == pkg-static ]]; then
      if "$readelf" -d "$consumer/consumer" | rg -q 'NEEDED.*(libailo|libstdc\+\+)'; then
        printf 'install-tree: static consumer used a shared facade/C++ runtime\n' >&2
        exit 1
      fi
      if [[ "$target" == *-musl ]]; then
        for executable in "${executables[@]}"; do
          if "$readelf" -l "$consumer/$executable" | rg -q INTERP ||
              "$readelf" -d "$consumer/$executable" | rg -q NEEDED; then
            printf 'install-tree: static musl consumer requires a loader/shared library\n' >&2
            exit 1
          fi
        done
      fi
    fi
  done
done
while IFS= read -r path; do
  IFS=: read -r -a entries <<< "$path"
  for entry in "${entries[@]}"; do
    if [[ "$entry" != '$ORIGIN' && "$entry" != '$ORIGIN/'* ]]; then
      printf 'install-tree: non-relocatable runtime path: %s\n' "$entry" >&2
      exit 1
    fi
  done
done < <("$readelf" -d "$prefix/lib/libailo.so.0" | sed -n '/(RPATH)\|(RUNPATH)/s/.*\[\(.*\)\].*/\1/p')
"$root/scripts/verify_exports.sh" --library "$prefix/lib/libailo.so.0" --nm "$nm" \
  --cc "$cc" \
  --sysroot "$sysroot" \
  --work "$work/exports" --runtime-directory "$dep/cpkt/install/lib" --runtime-directory "$dep/lonejson/install/lib" --runtime-directory "$dep/cpktmisc/install/lib" --runtime-directory "$dep/pslog/install/lib" --runtime-directory "$dep/lockdc/install/lib" --runtime-directory "$dep/liblql/install/lib" --runtime-directory "$prefix/lib/ailo/native"
printf 'Relocated CMake/pkg-config C-only and C++ consumers, composed routes, header privacy and exports: passed\n'
