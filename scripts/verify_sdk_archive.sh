#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# -eq 1 && -f "$1" ]] || { printf 'Usage: verify_sdk_archive.sh SDK.tar.gz\n' >&2; exit 2; }
archive=$(realpath -- "$1")
name=${archive##*/}
name=${name%.tar.gz}
[[ "$name" =~ ^libailo-([0-9]+\.[0-9]+\.[0-9]+)-(arm64-apple-darwin|(x86_64|aarch64)-linux-(gnu|musl))$ ]] || { printf 'sdk-verify: invalid SDK artifact name\n' >&2; exit 2; }
version=${BASH_REMATCH[1]}
target=${BASH_REMATCH[2]}
mkdir -p "$root/build/packaging"
work=$(mktemp -d "$root/build/packaging/verify-sdk.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
tar -tzf "$archive" > "$work/entries"
[[ -z $(LC_ALL=C sort "$work/entries" | uniq -d) ]] || { printf 'sdk-verify: duplicate archive entries\n' >&2; exit 1; }
while IFS= read -r file; do
  [[ "$file" == "$name/"* && ! "$file" =~ (^|/)\.\.?(/|$) ]] || { printf 'sdk-verify: escaping/multiple archive root\n' >&2; exit 1; }
  relative=${file#"$name/"}
  case "/${relative,,}" in
    /bin/ailo|*/libknurl*|*/libkore*|*/knurl/*|*/kore/*|*/knurl.pc|*/kore.pc|\
      */knurl*.cmake|*/kore*.cmake|*/server-dependencies.json|/share/doc/ailo-server/*)
      printf 'sdk-verify: unexpected server-only payload %s\n' "$relative" >&2
      exit 1 ;;
  esac
done < "$work/entries"
while IFS= read -r detail; do
  case "${detail:0:1}" in
    -|d) ;;
    l)
      destination=${detail##* -> }
      [[ "$destination" != /* && "$destination" != *..* ]] || { printf 'sdk-verify: escaping symlink before extraction\n' >&2; exit 1; }
      ;;
    *) printf 'sdk-verify: special/hardlinked archive entry\n' >&2; exit 1 ;;
  esac
done < <(tar -tvzf "$archive")
tar -xzf "$archive" -C "$work"
sdk="$work/$name"
[[ -f "$sdk/PACKAGE-MANIFEST.sha256" && -f "$sdk/PACKAGE-SYMLINKS.txt" ]] || { printf 'sdk-verify: missing payload ledger\n' >&2; exit 1; }
: > "$work/expected"
while IFS= read -r row; do
  [[ "$row" =~ ^[0-9a-f]{64}[[:space:]][[:space:]](.+)$ ]] || { printf 'sdk-verify: malformed payload ledger\n' >&2; exit 1; }
  file=${BASH_REMATCH[1]}
  [[ "$file" != /* && ! "$file" =~ (^|/)\.\.?(/|$) && "$file" != PACKAGE-MANIFEST.sha256 ]] || { printf 'sdk-verify: escaping payload ledger\n' >&2; exit 1; }
  printf '%s\n' "$file" >> "$work/expected"
done < "$sdk/PACKAGE-MANIFEST.sha256"
(cd "$sdk" && sha256sum --strict -c PACKAGE-MANIFEST.sha256 > "$work/checksums.log")
printf 'PACKAGE-MANIFEST.sha256\n' >> "$work/expected"
LC_ALL=C sort "$work/expected" -o "$work/expected"
(cd "$sdk" && find . -type f -printf '%P\n' | LC_ALL=C sort) > "$work/actual"
diff -u "$work/expected" "$work/actual"
(cd "$sdk" && find . -type l -printf '%P\t%l\n' | LC_ALL=C sort) > "$work/symlinks"
diff -u "$sdk/PACKAGE-SYMLINKS.txt" "$work/symlinks"
for file in include/ailo/version.h lib/libailo.a lib/ailo/native/libailo-media-codecs.a lib/ailo/native/libMNN.a lib/cmake/ailo/ailoConfig.cmake lib/pkgconfig/ailo.pc lib/pkgconfig/ailo-static.pc share/doc/ailo/LICENSE share/doc/ailo/docs/mnn-upstream-api.json share/ailo/dependencies.json share/ailo/package.txt share/ailo/facade-coverage.json; do
  [[ -f "$sdk/$file" ]] || { printf 'sdk-verify: missing required file %s\n' "$file" >&2; exit 1; }
done
while IFS= read -r -d '' header; do
  file=${header#"$root/"}
  [[ -f "$sdk/$file" ]] || { printf 'sdk-verify: missing required file %s\n' "$file" >&2; exit 1; }
done < <(find "$root/include/ailo" -type f -name '*.h' -print0)
while IFS= read -r -d '' file; do
  relative=${file#"$sdk/include/"}
  [[ "$relative" == ailo/* && "$relative" != *../* && ( -f "$root/include/$relative" || "$relative" == ailo/version.h ) ]] || { printf 'sdk-verify: unexpected public header\n' >&2; exit 1; }
done < <(find "$sdk/include" -type f -print0)
if [[ -n $(find "$sdk" \( -name ailo_transcribe_example -o -name ailo_synthesize_example -o -name ailo_remote_transcribe_example \) -print -quit) ]]; then
  printf 'sdk-verify: speech example binaries are build-only\n' >&2
  exit 1
fi
if [[ -e "$sdk/include/llama.h" || -e "$sdk/lib/libcurl.a" || -e "$sdk/lib/libcrypto.a" || -e "$sdk/.git" || -e "$sdk/build" || -e "$sdk/.cache" ]]; then
  printf 'sdk-verify: leaked private source/SDK payload\n' >&2; exit 1
fi
if [[ -n $(find "$sdk" \( -name '*.rockspec' -o -name '*.rock' -o -type d -name lua \) -print -quit) ]]; then
  printf 'sdk-verify: downstream Lua facade belongs in its separate source product\n' >&2; exit 1
fi
rg -q "^version=$version$" "$sdk/share/ailo/package.txt"
readme="$sdk/share/doc/ailo/README.md"
[[ -s "$readme" ]] || { printf 'sdk-verify: missing installed README\n' >&2; exit 1; }
while IFS= read -r -d '' page; do
  while IFS= read -r link; do
    case "$link" in *://*|\#*) continue ;; esac
    if ! destination=$(realpath -e -- "${page%/*}/${link%%#*}") ||
        [[ "$destination" != "$sdk/"* || ! -f "$destination" ]]; then
      printf 'sdk-verify: broken installed link %s in %s\n' "$link" "${page#"$sdk/"}" >&2
      exit 1
    fi
  done < <(rg --no-filename -o '\]\([^ )]+' "$page" | cut -c3-)
done < <(find "$sdk/share/doc/ailo" -type f -name '*.md' -print0)
rg -q "^target=$target$" "$sdk/share/ailo/package.txt"
development=$(sed -n 's/^development=//p' "$sdk/share/ailo/package.txt")
[[ "$development" == true || "$development" == false ]] ||
  { printf 'sdk-verify: missing or invalid development metadata\n' >&2; exit 1; }
if [[ "$development" == false && "$target" == *-linux-* ]]; then
  for library in ggml-vulkan vulkan drm drm_amdgpu vulkan_lite_runtime \
      vulkan_runtime vulkan_instance vulkan_wsi vulkan_radeon vulkan_intel; do
    file="lib/ailo/native/lib$library.a"
    [[ -s "$sdk/$file" && $(wc -c <"$sdk/$file") -gt 8 ]] ||
      { printf 'sdk-verify: release SDK is missing Vulkan payload %s\n' "$file" >&2; exit 1; }
  done
fi
rg -q "#define AILO_VERSION \"$version\"" "$sdk/include/ailo/version.h"
for file in share/doc/ailo/examples/transcribe_remote.c lib/ailo/native/libopus.a share/ailo/licenses/opus.txt \
    lib/ailo/native/libailo-glint.a share/ailo/licenses/glint.txt \
    lib/ailo/native/libailo-opusenc.a share/ailo/licenses/libopusenc-notices.txt \
    lib/ailo/native/libFLAC.a share/ailo/licenses/flac.txt \
    lib/ailo/native/libailo-parakeet.a share/ailo/licenses/parakeet.txt \
    share/doc/ailo/examples/transcribe.c \
    lib/ailo/native/libailo-vox.a share/ailo/licenses/vox.txt share/doc/ailo/examples/synthesize.c; do
  [[ -f "$sdk/$file" ]] || { printf 'sdk-verify: missing speech payload %s\n' "$file" >&2; exit 1; }
done
if [[ "$target" == arm64-apple-darwin ]]; then
  "$root/scripts/verify_darwin_sdk.sh" "$sdk"
  exit 0
fi
cc= sysroot= nm= readelf=
tools=$("$root/scripts/discover_target_tools.sh" "$target")
while IFS='=' read -r key value; do case "$key" in cc) cc=$value ;; sysroot) sysroot=$value ;; nm) nm=$value ;; readelf) readelf=$value ;; esac; done <<<"$tools"
[[ -x "$readelf" && -x "$nm" && -x "$cc" && -d "$sysroot" ]] || { printf 'sdk-verify: selected target tools are incomplete\n' >&2; exit 2; }
ggml_symbols=$("$nm" --undefined-only "$sdk/lib/ailo/native/libggml.a")
vulkan_registered=false
if rg -q '[[:space:]]U ggml_backend_vk_reg$' <<<"$ggml_symbols"; then
  vulkan_registered=true
fi
vulkan_payload=false
if [[ -f "$sdk/lib/ailo/native/libggml-vulkan.a" ]]; then
  vulkan_payload=true
fi
vulkan_declared=false
if rg -q '"name"\s*:\s*"Vulkan loader"' "$sdk/share/ailo/dependencies.json"; then
  vulkan_declared=true
fi
if [[ "$vulkan_payload" != "$vulkan_declared" || "$vulkan_registered" != "$vulkan_declared" ]]; then
  printf 'sdk-verify: static GGML registration or Vulkan payload disagrees with dependency metadata\n' >&2
  exit 1
fi
for file in lib/libailo.so.0 lib/libailo-parakeet.so.0 \
    lib/ailo/native/libailo-pipewire.a lib/libailo-pipewire.so.0 \
    share/ailo/licenses/pipewire.txt share/ailo/licenses/pipewire-chromiumos.txt share/ailo/licenses/pipewire-webkit.txt; do
  [[ -f "$sdk/$file" ]] || { printf 'sdk-verify: missing Linux payload %s\n' "$file" >&2; exit 1; }
done
[[ -L "$sdk/lib/libailo.so" &&
   "$sdk/lib/libailo.so" -ef "$sdk/lib/libailo.so.0" ]] ||
  { printf 'sdk-verify: lib/libailo.so must resolve to lib/libailo.so.0\n' >&2; exit 1; }
for library in libailo-parakeet.so.0 libailo-pipewire.so.0; do
  dynamic=$("$readelf" -d "$sdk/lib/$library")
  while IFS= read -r needed; do
    case "$needed" in
      libc.so|libc.so.6|libm.so.6|ld-linux-*.so.*) ;;
      *) printf 'sdk-verify: %s requires external %s\n' "$library" "$needed" >&2; exit 1 ;;
    esac
  done < <(sed -n '/(NEEDED)/s/.*\[\(.*\)\].*/\1/p' <<< "$dynamic")
done
header=$("$readelf" -h "$sdk/lib/libailo.so.0")
case "$target" in x86_64-*) machine='Advanced Micro Devices X86-64' ;; aarch64-*) machine=AArch64 ;; esac
printf '%s\n' "$header" | rg -q "Machine:.*$machine"
while IFS= read -r -d '' library; do
  case "$library" in *.a|*.so|*.so.*)
    machines=$("$readelf" -h "$library" | sed -n 's/^[[:space:]]*Machine:[[:space:]]*//p' | LC_ALL=C sort -u)
    # Header-only Mesa targets can install a canonical eight-byte empty archive.
    # readelf above validates the archive; it contains no ELF architecture.
    if [[ "$library" == "$sdk/lib/ailo/native/libintel_decoder_gen.a" &&
        -z "$machines" && $(wc -c < "$library") -eq 8 &&
        $(head -c 8 "$library") == '!<arch>' ]]; then
      continue
    fi
    [[ "$machines" == "$machine" ]] || { printf 'sdk-verify: mixed/wrong target archive: %s\n' "$library" >&2; exit 1; }
    ;;
  esac
done < <(find "$sdk/lib" -type f -print0)
dep="$root/.cache/deps/$target"
prefixes=("$sdk")
for dependency in cpkt cpktmisc lockdc lonejson pslog liblql; do
  prefixes+=("$dep/$dependency/install")
done
prefix_path=$(IFS=';'; printf '%s' "${prefixes[*]}")
if ! cmake -S "$root/tests/install-consumer" -B "$work/consumer" -G Ninja \
    "-DCMAKE_TOOLCHAIN_FILE=$root/cmake/AiloToolchain.cmake" "-DAILO_TARGET_ID=$target" \
    "-DCMAKE_PREFIX_PATH=$prefix_path" -DAILO_CONSUMER_KIND=static \
    "-DAILO_POLICY_ROOT=$root" "-DAILO_TEST_DEPENDENCY_ROOT=$dep" \
    "-DAILO_TEST_PREFIX=$sdk" >"$work/consumer.log" 2>&1 ||
    ! cmake --build "$work/consumer" --parallel 1 --target routes_consumer >>"$work/consumer.log" 2>&1; then
  tail -50 "$work/consumer.log" >&2
  printf 'sdk-verify: cannot link a C89 consumer against the extracted static SDK\n' >&2
  exit 1
fi
consumer="$work/consumer/routes_consumer"
needed=$("$readelf" -d "$consumer" | sed -n '/(NEEDED)/s/.*\[\(.*\)\].*/\1/p')
headers=$("$readelf" -l "$consumer")
if rg -q '^lib(ailo|stdc\+\+)' <<<"$needed" ||
    [[ "$target" == *-musl && ( -n "$needed" || "$headers" == *INTERP* ) ]]; then
  printf 'sdk-verify: static consumer used a shared library or runtime loader\n' >&2
  exit 1
fi
"$root/scripts/verify_install_privacy.sh" "$sdk" "$readelf"
"$root/scripts/verify_exports.sh" --library "$sdk/lib/libailo.so.0" --nm "$nm" --cc "$cc" --sysroot "$sysroot" --work "$work/exports" --runtime-directory "$root/.cache/deps/$target/cpkt/install/lib" --runtime-directory "$root/.cache/deps/$target/lonejson/install/lib" --runtime-directory "$root/.cache/deps/$target/cpktmisc/install/lib" --runtime-directory "$root/.cache/deps/$target/pslog/install/lib" --runtime-directory "$root/.cache/deps/$target/lockdc/install/lib" --runtime-directory "$root/.cache/deps/$target/liblql/install/lib" --runtime-directory "$sdk/lib/ailo/native"
printf 'Checksummed extracted SDK %s: layout, target ABI, static link, privacy and exact exports passed\n' "$target"
