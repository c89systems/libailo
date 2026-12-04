#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# -ge 1 && $# -le 2 && "$1" =~ ^[A-Za-z0-9_-]+$ && ( $# -eq 1 || "$2" == --with-server ) ]] ||
  { printf 'Usage: test_packages.sh native-preset [--with-server]\n' >&2; exit 2; }
preset=$1
shift
mode=("$@")
mkdir -p "$root/build/tests" "$root/build/packaging"
work=$(mktemp -d "$root/build/tests/packages.XXXXXXXX")
stage=$(mktemp -d "$root/build/packaging/release-matrix.XXXXXXXX")
stale_preset="stale-server-${work##*.}"
trap 'cmake -E rm -rf "$work" "$stage" "$root/build/$stale_preset"' EXIT
repack() {
  local parent=$1 name=$2 archive=$3
  (cd "$parent/$name" && find . -type f ! -name PACKAGE-MANIFEST.sha256 -printf '%P\0' |
    LC_ALL=C sort -z | xargs -0 sha256sum) >"$parent/$name/PACKAGE-MANIFEST.sha256"
  tar -I 'gzip -1n' -cf "$archive" -C "$parent" "$name"
}
package_command() {
  env -u PRESET -u MAKEFLAGS -u MFLAGS -u MAKEOVERRIDES \
    make -C "$root" --no-print-directory -n package "$@"
}
package_command | rg -q '^scripts/package.sh[[:space:]]*$'
package_command PRESET=aarch64-linux-musl-release |
  rg -Fxq 'scripts/package.sh --preset "aarch64-linux-musl-release"'
if "$root/scripts/package.sh" --preset cpu --output-directory "$work/cpu-release" >"$work/result" 2>&1; then
  printf 'package-test: noncanonical CPU preset was accepted for release\n' >&2; exit 1
fi
rg -Fq 'require the canonical target release preset' "$work/result"
[[ ! -e "$work/cpu-release" ]]
if "$root/scripts/package.sh" --development --no-build --matrix-stage \
    --preset "$preset" --output-directory "$work/wrong-stage" >"$work/result" 2>&1; then
  printf 'package-test: matrix packaging accepted a public output directory\n' >&2; exit 1
fi
rg -Fq 'matrix staging requires a private release-matrix directory' "$work/result"
[[ ! -e "$work/wrong-stage" ]]
mkdir "$work/first"
(umask 022; "$root/scripts/package.sh" --development --no-build --preset "$preset" \
  --output-directory "$work/first" "${mode[@]}") >"$work/standalone.log" 2>&1 ||
  { cat "$work/standalone.log"; exit 1; }
(umask 077; "$root/scripts/package.sh" --development --no-build --matrix-stage \
  --preset "$preset" --output-directory "$stage" "${mode[@]}") >"$work/staged.log" 2>&1 ||
  { cat "$work/staged.log"; exit 1; }
version=$("$root/scripts/release_version.sh")
target=$(sed -n 's/^target=//p' "$root/build/$preset/install/test-settings.txt")
name="libailo-$version-$target.tar.gz"
artifacts=("$name")
stale_source=$name
if [[ ${#mode[@]} -gt 0 ]]; then
  configure=(env SOURCE_DATE_EPOCH=0 cmake -S "$root" -B "$work/isa" -G Ninja
    "-DCMAKE_TOOLCHAIN_FILE=$root/cmake/AiloToolchain.cmake"
    "-DAILO_DEPENDENCY_LOCK=$root/cmake/server-dependencies.json"
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DAILO_TARGET_ID=x86_64-linux-musl
    -DAILO_BUILD_TESTS=OFF -DAILO_VULKAN=OFF)
  for server_enabled in ON OFF; do
    "${configure[@]}" -DAILO_BUILD_SERVER="$server_enabled" >"$work/configure.log" 2>&1 ||
      { cat "$work/configure.log"; exit 1; }
    jq -e --arg enabled "$server_enabled" '
      [.[] | select(.file | endswith("/ggml-cpu/arch/x86/quants.c"))] as $units |
      ($units | length) == 1 and
      (($units[0].command | contains(" -mavx2 ")) == ($enabled == "ON"))
    ' "$work/isa/compile_commands.json" >/dev/null
  done
  server="ailo-$version-x86_64-linux-musl.tar.gz"
  server_dir=${server%.tar.gz}
  artifacts=("$server" "$name")
  stale_source=$server
  rg -Fq "Verified static server archive $server" "$work/standalone.log"
  if command -v qemu-x86_64 >/dev/null; then
    mkdir "$work/server-baseline"
    tar -xzf "$work/first/$server" -C "$work/server-baseline"
    [[ $(qemu-x86_64 -cpu Nehalem "$work/server-baseline/$server_dir/bin/ailo" --version) == "$version" ]]
    status=0
    qemu-x86_64 -cpu qemu64 "$work/server-baseline/$server_dir/bin/ailo" serve \
      >"$work/baseline-result" 2>&1 || status=$?
    [[ "$status" == 2 ]]
    rg -Fxq 'ailo serve requires SSE4.2, AVX, AVX2, BMI2, FMA and F16C' \
      "$work/baseline-result"
  fi
  mkdir -p "$root/build/$stale_preset/install"
  settings="$root/build/$preset/install/test-settings.txt"
  cp "$settings" "$root/build/$stale_preset/install/test-settings.txt"
  printf '{"libknurl":{"version":"v0.0.0"}}\n' >"$root/build/$stale_preset/install/server-dependencies.json"
  if "$root/scripts/package.sh" --development --no-build --server --preset "$stale_preset" \
      --output-directory "$work/stale" >"$work/result" 2>&1; then
    printf 'package-test: stale configured server dependency inputs were accepted\n' >&2; exit 1
  fi
  rg -Fq 'stale server dependency inputs' "$work/result"
  [[ ! -e "$work/stale" ]]
  if rg -Fq "Verified static server archive $server" "$work/staged.log"; then
    printf 'package-test: matrix packaging repeated the final server verification\n' >&2; exit 1
  fi
  printf '%s\n' "$name" >"$work/sdk-only"
  if "$root/scripts/package_checksums.sh" "$work/first" "$version" "$work/sdk-only" >"$work/result" 2>&1; then
    printf 'package-test: an unlisted server archive was accepted\n' >&2; exit 1
  fi
  rg -q 'stale or unlisted' "$work/result"
  mkdir "$work/server-privacy"
  tar -xzf "$work/first/$server" -C "$work/server-privacy"
  payload="$work/server-privacy/$server_dir"
  printf '\n/home/fixture-builder/project/server.cpp\n' >>"$payload/share/doc/ailo-server/README.md"
  printf '\0/home/fixture-builder/project/server.cpp\0' >>"$payload/bin/ailo"
  repack "$work/server-privacy" "$server_dir" "$work/server-privacy/$server"
  if "$root/scripts/verify_server_archive.sh" "$work/server-privacy/$server" >"$work/result" 2>&1; then
    printf 'package-test: server containing workstation paths was accepted\n' >&2; exit 1
  fi
  rg -q 'foreign workstation path' "$work/result"
  rg -q '/bin/ailo$' "$work/result"
  rg -q '/share/doc/ailo-server/README.md$' "$work/result"

  mkdir "$work/server-probe" "$work/sdk-leak"
  tar -xzf "$work/first/$server" -C "$work/server-probe"
  cc=$(sed -n 's/^cc=//p' "$settings")
  sysroot=$(sed -n 's/^sysroot=//p' "$settings")
  printf '#include <stdio.h>\nint main(void) { return puts("%s") == EOF; }\n' "$version" |
    "$cc" --sysroot="$sysroot" -static -s -xc - -o "$work/server-probe/$server_dir/bin/ailo"
  repack "$work/server-probe" "$server_dir" "$work/server-probe/$server"
  if "$root/scripts/verify_server_archive.sh" "$work/server-probe/$server" >"$work/result" 2>&1; then
    printf 'package-test: an unrelated static version probe was accepted as the server\n' >&2; exit 1
  fi
  rg -Fq 'executable does not match the musl build inputs' "$work/result"

  sdk_dir=${name%.tar.gz}
  tar -xzf "$work/first/$name" -C "$work/sdk-leak"
  printf 'fixture Knurl library\n' >"$work/sdk-leak/$sdk_dir/lib/libknurl.a"
  repack "$work/sdk-leak" "$sdk_dir" "$work/sdk-leak/$name"
  if "$root/scripts/verify_sdk_archive.sh" "$work/sdk-leak/$name" >"$work/result" 2>&1; then
    printf 'package-test: server-only dependency was accepted in the SDK\n' >&2; exit 1
  fi
  rg -Fq 'unexpected server-only payload lib/libknurl.a' "$work/result"
fi
for artifact in "${artifacts[@]}"; do cmp "$work/first/$artifact" "$stage/$artifact"; done
printf '%s\n' "${artifacts[@]}" > "$work/artifacts"
"$root/scripts/package_checksums.sh" "$stage" "$version" "$work/artifacts"
"$root/scripts/verify_release_artifacts.sh" "$stage/libailo-$version-CHECKSUMS"
"$root/scripts/package_checksums.sh" "$work/first" "$version" "$work/artifacts"
manifest="$work/first/libailo-$version-CHECKSUMS"
if "$root/scripts/release_upload_files.sh" "$manifest" >"$work/upload-set" 2>"$work/result"; then
  printf 'package-test: incomplete release upload was accepted\n' >&2; exit 1
fi
rg -q 'complete artifact matrix' "$work/result"
[[ ! -s "$work/upload-set" ]]
if [[ ${#mode[@]} -gt 0 ]]; then
  mkdir "$work/matrix"
  cp "$work/first/$server" "$work/matrix/$server"
  (
    cd "$work/matrix"
    for candidate in x86_64-linux-gnu x86_64-linux-musl aarch64-linux-gnu aarch64-linux-musl arm64-apple-darwin; do
      : >"libailo-$version-$candidate.tar.gz"
    done
    for candidate in "libailo-$version.tar.gz" "lua-ailo-$version.tar.gz" \
      "lua-ailo-$version-1.rockspec" "lua-ailo-$version-1.src.rock"; do
      : >"$candidate"
    done
    sha256sum -- * >"libailo-$version-CHECKSUMS"
  )
  if "$root/scripts/release_upload_files.sh" "$work/matrix/libailo-$version-CHECKSUMS" \
      >"$work/upload-set" 2>"$work/result"; then
    printf 'package-test: development server archive accepted for release upload\n' >&2; exit 1
  fi
  rg -q 'development or unmarked runtime package' "$work/result"
  [[ ! -s "$work/upload-set" ]]
fi
cp "$work/first/$name" "$work/original.tar.gz"
printf 'corrupt\n' >> "$work/first/$name"
if "$root/scripts/verify_release_artifacts.sh" "$manifest" >"$work/result" 2>&1; then
  printf 'package-test: corrupt artifact checksum was accepted\n' >&2; exit 1
fi
rg -q 'checksum' "$work/result"
cp "$work/original.tar.gz" "$work/first/$name"
stale="${stale_source/$version/99.99.99}"
cp "$work/first/$stale_source" "$work/first/$stale"
if "$root/scripts/package_checksums.sh" "$work/first" "$version" "$work/artifacts" >"$work/result" 2>&1; then
  printf 'package-test: stale artifact was accepted\n' >&2; exit 1
fi
rg -q 'stale or unlisted' "$work/result"
cmake -E rm "$work/first/$stale"
cat "$manifest" "$manifest" > "$work/duplicate"
cp "$work/duplicate" "$manifest"
if "$root/scripts/verify_release_artifacts.sh" "$manifest" >"$work/result" 2>&1; then
  printf 'package-test: duplicate manifest entry was accepted\n' >&2; exit 1
fi
rg -q 'duplicate artifact' "$work/result"
"$root/scripts/package_checksums.sh" "$work/first" "$version" "$work/artifacts"
mkdir "$work/changed"
tar -xzf "$work/original.tar.gz" -C "$work/changed"
sdk="$work/changed/${name%.tar.gz}"
if [[ "$target" == *-linux-* ]]; then
  mv "$sdk/lib/libailo.so" "$work/linker-link"
  cp "$sdk/PACKAGE-SYMLINKS.txt" "$work/symlink-ledger"
  (cd "$sdk" && find . -type l -printf '%P\t%l\n' | LC_ALL=C sort) >"$sdk/PACKAGE-SYMLINKS.txt"
  (cd "$sdk" && find . -type f ! -name PACKAGE-MANIFEST.sha256 -printf '%P\0' |
    LC_ALL=C sort -z | xargs -0 sha256sum) >"$sdk/PACKAGE-MANIFEST.sha256"
  tar -I 'gzip -1n' -cf "$work/changed/$name" -C "$work/changed" "${name%.tar.gz}"
  if "$root/scripts/verify_sdk_archive.sh" "$work/changed/$name" >"$work/result" 2>&1; then
    printf 'package-test: SDK missing the shared linker symlink was accepted\n' >&2; exit 1
  fi
  rg -Fq 'lib/libailo.so must resolve to lib/libailo.so.0' "$work/result"
  mv "$work/linker-link" "$sdk/lib/libailo.so"
  mv "$work/symlink-ledger" "$sdk/PACKAGE-SYMLINKS.txt"
  mv "$sdk/lib/libailo.a" "$work/static-facade"
  printf '!<arch>\n' >"$sdk/lib/libailo.a"
  (cd "$sdk" && find . -type f ! -name PACKAGE-MANIFEST.sha256 -printf '%P\0' |
    LC_ALL=C sort -z | xargs -0 sha256sum) >"$sdk/PACKAGE-MANIFEST.sha256"
  tar -I 'gzip -1n' -cf "$work/changed/$name" -C "$work/changed" "${name%.tar.gz}"
  if "$root/scripts/verify_sdk_archive.sh" "$work/changed/$name" >"$work/result" 2>&1; then
    printf 'package-test: SDK with an empty static facade was accepted\n' >&2; exit 1
  fi
  rg -q 'mixed/wrong target archive: .*/lib/libailo\.a$' "$work/result"
  mv "$work/static-facade" "$sdk/lib/libailo.a"
fi
# Real binary/ABI/privacy checks passed above. These rejection cases exercise
# header presence and payload checksums; keep their ledger-valid fixtures small.
while IFS= read -r -d '' file; do
  case "$file" in *.a|*.so|*.so.*) : > "$file" ;; esac
done < <(find "$sdk/lib" -type f -print0)
(cd "$sdk" && find . -type f ! -name PACKAGE-MANIFEST.sha256 -printf '%P\0' | LC_ALL=C sort -z | xargs -0 sha256sum) > "$work/complete-ledger"
cp "$work/complete-ledger" "$sdk/PACKAGE-MANIFEST.sha256"
doc="$sdk/share/doc/ailo/docs/client.md"
cp "$doc" "$work/original-client.md"
printf '\n[Broken header](../include/ailo/continuation.h)\n' >>"$doc"
(cd "$sdk" && find . -type f ! -name PACKAGE-MANIFEST.sha256 -printf '%P\0' |
  LC_ALL=C sort -z | xargs -0 sha256sum) >"$sdk/PACKAGE-MANIFEST.sha256"
tar -I 'gzip -1n' -cf "$work/changed/$name" -C "$work/changed" "${name%.tar.gz}"
if "$root/scripts/verify_sdk_archive.sh" "$work/changed/$name" >"$work/result" 2>&1; then
  printf 'package-test: SDK with a broken link in a nested page was accepted\n' >&2; exit 1
fi
rg -Fq 'broken installed link ../include/ailo/continuation.h in share/doc/ailo/docs/client.md' "$work/result"
mv "$work/original-client.md" "$doc"
cp "$work/complete-ledger" "$sdk/PACKAGE-MANIFEST.sha256"
if [[ "$target" == *-linux-* ]]; then
  package="$sdk/share/ailo/package.txt"
  mv "$package" "$work/development-metadata"
  sed 's/^development=true$/development=false/' "$work/development-metadata" >"$package"
  (cd "$sdk" && find . -type f ! -name PACKAGE-MANIFEST.sha256 -printf '%P\0' |
    LC_ALL=C sort -z | xargs -0 sha256sum) >"$sdk/PACKAGE-MANIFEST.sha256"
  tar -I 'gzip -1n' -cf "$work/changed/$name" -C "$work/changed" "${name%.tar.gz}"
  if "$root/scripts/verify_sdk_archive.sh" "$work/changed/$name" >"$work/result" 2>&1; then
    printf 'package-test: Linux release SDK lacking Vulkan payload was accepted\n' >&2; exit 1
  fi
  rg -Fq 'release SDK is missing Vulkan payload' "$work/result"
  mv "$work/development-metadata" "$package"
fi
for header in cache continuation compaction media mnn vision_yolo26 openai; do
  mv "$sdk/include/ailo/$header.h" "$work/$header-header"
  rg -v -F "  include/ailo/$header.h" "$work/complete-ledger" > "$sdk/PACKAGE-MANIFEST.sha256"
  tar -I 'gzip -1n' -cf "$work/changed/$name" -C "$work/changed" "${name%.tar.gz}"
  if "$root/scripts/verify_sdk_archive.sh" "$work/changed/$name" >"$work/result" 2>&1; then
    printf 'package-test: SDK missing the %s header was accepted\n' "$header" >&2; exit 1
  fi
  rg -q -F "missing required file include/ailo/$header.h" "$work/result"
  mv "$work/$header-header" "$sdk/include/ailo/$header.h"
done
cp "$work/complete-ledger" "$sdk/PACKAGE-MANIFEST.sha256"
printf 'corrupt\n' >> "$sdk/share/doc/ailo/LICENSE"
tar -I 'gzip -1n' -cf "$work/changed/$name" -C "$work/changed" "${name%.tar.gz}"
if "$root/scripts/verify_sdk_archive.sh" "$work/changed/$name" >"$work/result" 2>&1; then
  printf 'package-test: corrupt inner payload was accepted\n' >&2; exit 1
fi
rg -q 'checksum' "$work/result"
printf 'Deterministic archives, explicit checksum set and negative artifact/payload cases: passed\n'
