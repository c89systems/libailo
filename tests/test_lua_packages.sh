#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
mkdir -p "$root/build/lua-packaging"
work=$(mktemp -d "$root/build/lua-packaging/tests.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
version=$("$root/scripts/release_version.sh")
name="lua-ailo-$version"
reject() {
  if "$@" > "$work/rejection.log" 2>&1; then printf 'lua-package-test: accepted invalid artifact\n' >&2; exit 1; fi
}
(umask 022; "$root/scripts/package_lua.sh" --development --output-directory "$work/one")
private="$work/private"
mkdir -p "$private/scripts"
cp -R "$root/lua" "$private/"
cp "$root/LICENSE" "$private/"
cp "$root/scripts/"{package_lua,release_version,verify_lua_artifact,version_parser}.sh "$private/scripts/"
printf '%s\n' "$version" >"$private/VERSION"
chmod 0600 "$private/LICENSE" "$private/lua/README.md"
chmod 0700 "$private/lua/tests/rocks.sh"
(umask 077; "$private/scripts/package_lua.sh" --development --output-directory "$private/build/products")
mv "$private/build/products" "$work/two"
for suffix in .tar.gz -1.rockspec -1.src.rock; do cmp "$work/one/$name$suffix" "$work/two/$name$suffix"; done
printf '%s\n' "$name.tar.gz" "$name-1.rockspec" "$name-1.src.rock" > "$work/list"
"$root/scripts/package_checksums.sh" "$work/one" "$version" "$work/list"
"$root/scripts/verify_release_artifacts.sh" "$work/one/libailo-$version-CHECKSUMS"
cp "$work/one/$name-1.rockspec" "$work/one/lua-ailo-99.99.99-1.rockspec"
reject "$root/scripts/package_checksums.sh" "$work/one" "$version" "$work/list"
mkdir "$work/bad"
tar -xzf "$work/two/$name.tar.gz" -C "$work/bad"
[[ $(stat -c %a "$work/bad/$name/README.md") == 644 &&
   $(stat -c %a "$work/bad/$name/LICENSE") == 644 &&
   $(stat -c %a "$work/bad/$name/tests/rocks.sh") == 755 ]]
git -C "$private" init --quiet
git -C "$private" add -- LICENSE lua
git -C "$private" -c user.name='Archive fixture' -c user.email=fixture@example.invalid \
  -c core.hooksPath=/dev/null -c commit.gpgsign=false \
  commit --quiet -m 'test(lua): record archive fixtures'
commit=$(git -C "$private" rev-parse HEAD)
"$private/scripts/verify_lua_artifact.sh" --source-commit "$commit" "$work/two/$name.tar.gz"
chmod 0644 "$work/bad/$name/tests/rocks.sh"
tar -czf "$work/bad/$name.tar.gz" -C "$work/bad" "$name"
reject "$private/scripts/verify_lua_artifact.sh" --source-commit "$commit" "$work/bad/$name.tar.gz"
rg -Fq 'executable mode differs from the signed commit for tests/rocks.sh' "$work/rejection.log"
chmod 0755 "$work/bad/$name/tests/rocks.sh"
printf 'forbidden\n' > "$work/bad/$name/hidden-private.a"
tar -czf "$work/bad/$name.tar.gz" -C "$work/bad" "$name"
reject "$root/scripts/verify_lua_artifact.sh" "$work/bad/$name.tar.gz"
cp "$work/two/$name-1.rockspec" "$work/bad/"
(cd "$work/bad" && zip -X -q "$name-1.src.rock" "$name-1.rockspec" "$name.tar.gz")
reject "$root/scripts/verify_lua_artifact.sh" "$work/bad/$name-1.src.rock"
printf '\n-- file:///private/developer\n' >> "$work/bad/$name-1.rockspec"
reject "$root/scripts/verify_lua_artifact.sh" "$work/bad/$name-1.rockspec"
printf 'Lua deterministic source/rock products, complete checksums and nested negative scans: passed\n'
