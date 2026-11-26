#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
[[ $# -eq 2 && "$1" =~ ^(x86_64|aarch64)-linux-(gnu|musl)$ && "$2" =~ ^[1-9][0-9]*$ ]] || {
  printf 'Usage: build-pipewire.sh target-id jobs\n' >&2
  exit 2
}
target=$1
jobs=$2
base="$root/.cache/deps-build/$target/pipewire"
cd -- "$base"

toolchain=$("$root/scripts/cpkt-toolchains.sh" discover "$target")
if ! command -v meson >/dev/null; then
  printf 'PipeWire capture requires the host meson build tool.\n' >&2
  exit 1
fi

tool() {
  local value
  value=$(sed -n "s/^$1=//p" <<< "$toolchain")
  [[ -n "$value" && -x "$value" ]] || { printf 'Missing pinned %s\n' "$1" >&2; return 1; }
  quote "$value"
}

quote() {
  local value=${1//\\/\\\\}
  printf "'%s'" "${value//\'/\\\'}"
}

cpu=${target%%-*}
cc=$(tool cc)
cxx=$(tool cxx)
ar=$(tool ar)
strip=$(tool strip)
cross=$(mktemp "$base/cross.XXXXXXXX.ini")
trap 'rm -f -- "$cross"' EXIT
cat > "$cross" <<EOF
[binaries]
c = $cc
cpp = $cxx
ar = $ar
strip = $strip
pkg-config = 'pkg-config'

[host_machine]
system = 'linux'
cpu_family = '$cpu'
cpu = '$cpu'
endian = 'little'

[properties]
needs_exe_wrapper = true
pkg_config_libdir = $(quote "$base/no-system-pkgconfig")

[built-in options]
c_args = [$(quote "-ffile-prefix-map=$base=ailo-pipewire")]
EOF

setup=(setup)
if ! cmp -s "$cross" cross.ini; then
  mv -- "$cross" cross.ini
  [[ ! -f build/meson-private/coredata.dat ]] || setup+=(--wipe)
elif [[ -f build/meson-private/coredata.dat ]]; then
  setup+=(--reconfigure)
fi
target_env=(env -u CFLAGS -u CXXFLAGS -u CPPFLAGS -u LDFLAGS -u CPATH
  -u C_INCLUDE_PATH -u CPLUS_INCLUDE_PATH -u LIBRARY_PATH
  PKG_CONFIG_PATH= PKG_CONFIG_LIBDIR= PKG_CONFIG_SYSROOT_DIR=)
if [[ ! -f build/build.ninja || cross.ini -nt build/build.ninja ||
      "$root/scripts/build-pipewire.sh" -nt build/build.ninja ]]; then
  "${target_env[@]}" meson "${setup[@]}" build source --cross-file cross.ini \
    --buildtype release --wrap-mode nodownload -Dauto_features=disabled \
    -Dtests=disabled -Dexamples=disabled -Dpipewire-jack=disabled -Dpipewire-v4l2=disabled \
    -Dcontrol=disabled -Daudiomixer=disabled -Daudiotestsrc=disabled \
    -Ddbus=disabled -Dflatpak=disabled -Dvideoconvert=disabled -Dvideotestsrc=disabled \
    '-Dsession-managers=[]'
fi
"${target_env[@]}" meson compile -C build -j "$jobs" \
  ailo-pipewire:static_library ailo-pipewire:shared_library
