#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
source "$root/scripts/version_parser.sh"
mkdir -p "$root/build/tests"
work=$(mktemp -d "$root/build/tests/version.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
for value in 0.0.0 1.2.3 15.100.99; do
  ailo_valid_version "$value"
done
for value in 01.2.3 v1.2.3 1.2 1.2.3-rc1 '1.2.3 ' ''; do
  if ailo_valid_version "$value"; then printf 'version test: accepted invalid value %s\n' "$value" >&2; exit 1; fi
done
[[ $(printf 'v1.2.3|commit\n' | ailo_exact_tag_version) == 1.2.3 ]]
[[ $(printf 'not-semver|tag\nv1.2.3-rc1|tag\n' | ailo_exact_tag_version) == '' ]]
if printf 'v1.2.3|tag\n' | ailo_exact_tag_version >"$work/result" 2>"$work/error"; then exit 1; fi
rg -q 'annotated/signed' "$work/error"
if printf 'v1.2.3|commit\nv2.0.0|commit\n' | ailo_exact_tag_version >"$work/result" 2>"$work/error"; then exit 1; fi
rg -q 'multiple exact' "$work/error"
mkdir "$work/archive"
printf '2.3.4\n' >"$work/archive/VERSION"
[[ $("$root/scripts/release_version.sh" --source-root "$work/archive" --override '') == 2.3.4 ]]
[[ $("$root/scripts/release_version.sh" --source-root "$work/archive" --override 3.4.5) == 3.4.5 ]]
printf 'bad\n' >"$work/archive/VERSION"
if "$root/scripts/release_version.sh" --source-root "$work/archive" --override '' >"$work/result" 2>"$work/error"; then exit 1; fi
rg -q 'VERSION is invalid' "$work/error"
current=$("$root/scripts/release_version.sh" --override '')
expected=
if [[ -e "$root/.git" ]]; then
  expected=$(git -C "$root" for-each-ref --points-at=HEAD --format='%(refname:strip=2)|%(objecttype)' refs/tags | ailo_exact_tag_version)
  base_expected=${expected:-0.0.0}
else
  base_expected=$(cat "$root/VERSION")
fi
[[ "$current" == "$base_expected" ]]
[[ $(make -s -C "$root" print-release-version AILO_VERSION_OVERRIDE=9.8.7) == "${expected:-9.8.7}" ]]

# Exercise release identity in a disposable Git repository.
fixture="$work/release"
git init -q --initial-branch=trunk "$fixture"
git -C "$fixture" config user.name 'Release Fixture'
git -C "$fixture" config user.email 'fixture@example.invalid'
printf 'release payload\n' >"$fixture/payload"
git -C "$fixture" add payload
git -C "$fixture" -c commit.gpgsign=false commit -qm 'Unsigned release fixture'
git -C "$fixture" update-ref refs/remotes/origin/trunk HEAD
git -C "$fixture" symbolic-ref refs/remotes/origin/HEAD refs/remotes/origin/trunk
release_version() {
  "$root/scripts/release_version.sh" --source-root "$fixture" --override '' --require-release "$@"
}
reject_release() {
  if release_version "${@:2}" >"$work/result" 2>"$work/error"; then
    printf 'version test: release unexpectedly accepted\n' >&2
    exit 1
  fi
  [[ -z $(cat "$work/result") ]]
  if [[ -n "$1" ]]; then rg -q "$1" "$work/error"; fi
}
reject_release 'exact lightweight tag'
git -C "$fixture" tag v2.3.4
reject_release ''
git -C "$fixture" switch -qc feature
reject_release 'attached default branch'
git -C "$fixture" switch -q trunk
touch "$fixture/untracked"
reject_release 'clean worktree'
cmake -E rm -f "$fixture/untracked"
reject_release 'without a version override' --override 9.8.7
ssh-keygen -q -t ed25519 -N '' -f "$work/signing"
printf 'fixture@example.invalid %s\n' "$(cat "$work/signing.pub")" >"$work/allowed-signers"
git -C "$fixture" config gpg.format ssh
git -C "$fixture" config gpg.ssh.allowedSignersFile "$work/allowed-signers"
git -C "$fixture" config user.signingkey "$work/signing"
mkdir "$fixture/scripts" "$fixture/cmake" "$fixture/lua"
cp "$root/scripts/"{release_version,version_parser,verify_source_archive,verify_release_artifacts,verify_lua_artifact}.sh "$fixture/scripts/"
printf 'license\n' >"$fixture/LICENSE"
printf '%s\n' module.lua source-manifest.txt >"$fixture/lua/source-manifest.txt"
printf 'return 42\n' >"$fixture/lua/module.lua"
printf '/build/\n' >"$fixture/.gitignore"
printf '%s\n' .gitignore LICENSE cmake/source-manifest.txt payload lua/module.lua lua/source-manifest.txt \
  scripts/release_version.sh scripts/verify_lua_artifact.sh scripts/verify_release_artifacts.sh scripts/verify_source_archive.sh scripts/version_parser.sh \
  >"$fixture/cmake/source-manifest.txt"
git -C "$fixture" add .gitignore LICENSE cmake lua scripts
git -C "$fixture" commit -qS -m 'Signed release fixture'
git -C "$fixture" tag v2.3.5
[[ $(release_version 2>"$work/signature") == 2.3.5 ]]
test_archive=$work/libailo-2.3.5.tar.gz
payload=$work/libailo-2.3.5
mkdir "$payload"
git -C "$fixture" archive HEAD | tar -xf - -C "$payload"
printf '2.3.5\n' >"$payload/VERSION"
stage_archive() {
  (
    cd "$payload"
    while IFS= read -r file; do sha256sum -- "$file"; done <cmake/source-manifest.txt
    sha256sum VERSION
  ) >"$payload/SOURCE-MANIFEST.sha256"
  tar -czf "$test_archive" -C "$work" libailo-2.3.5
}
stage_archive
"$fixture/scripts/verify_source_archive.sh" --release "$test_archive"
chmod u-x "$payload/scripts/release_version.sh"
stage_archive
if "$fixture/scripts/verify_source_archive.sh" --release "$test_archive" >"$work/result" 2>"$work/error"; then
  printf 'version test: release accepted a changed executable bit\n' >&2
  exit 1
fi
rg -q 'executable mode differs from the signed commit' "$work/error"
chmod u+x "$payload/scripts/release_version.sh"
stage_archive

# Supply the complete inventory with internally consistent checksums, but
# give the server package the prior source identity.
matrix=$work/matrix
runtime=$work/runtime
mkdir "$matrix" "$runtime"
cp "$test_archive" "$matrix/"
signed_commit=$(git -C "$fixture" rev-parse HEAD)
prior_commit=$(git -C "$fixture" rev-parse HEAD^)
for product in ailo-2.3.5-x86_64-linux-musl libailo-2.3.5-{x86_64-linux-gnu,x86_64-linux-musl,aarch64-linux-gnu,aarch64-linux-musl,arm64-apple-darwin}; do
  commit=$signed_commit
  if [[ "$product" == ailo-* ]]; then commit=$prior_commit; fi
  mkdir -p "$runtime/$product/share/ailo"
  printf 'development=false\nsource_commit=%s\n' "$commit" >"$runtime/$product/share/ailo/package.txt"
  tar -czf "$matrix/$product.tar.gz" -C "$runtime" "$product"
done
touch "$matrix/"lua-ailo-2.3.5{.tar.gz,-1.rockspec,-1.src.rock}
manifest=$matrix/libailo-2.3.5-CHECKSUMS
(cd "$matrix" && sha256sum -- *) >"$work/matrix-checksums"
mv "$work/matrix-checksums" "$manifest"
if "$fixture/scripts/verify_release_artifacts.sh" --release "$manifest" >"$work/result" 2>"$work/error"; then
  printf 'version test: release accepted a runtime from an older commit\n' >&2
  exit 1
fi
rg -q 'ailo-2.3.5-x86_64-linux-musl.tar.gz was built from a different source commit' "$work/error"

printf 'unrelated bytes\n' >"$payload/payload"
stage_archive
"$fixture/scripts/verify_source_archive.sh" "$test_archive"
if "$fixture/scripts/verify_source_archive.sh" --release "$test_archive" >"$work/result" 2>"$work/error"; then
  printf 'version test: release accepted source bytes outside the signed commit\n' >&2
  exit 1
fi
rg -q 'payload differs from the signed commit' "$work/error"

lua_payload=$work/lua-ailo-2.3.5
lua_archive=$work/lua-ailo-2.3.5.tar.gz
mkdir "$lua_payload"
cp "$fixture/lua/"{module.lua,source-manifest.txt} "$fixture/LICENSE" "$lua_payload/"
printf '2.3.5\n' >"$lua_payload/VERSION"
stage_lua() {
  (cd "$lua_payload" && sha256sum LICENSE VERSION module.lua source-manifest.txt >SOURCE-MANIFEST.sha256)
  tar -czf "$lua_archive" -C "$work" lua-ailo-2.3.5
}
stage_lua
"$fixture/scripts/verify_lua_artifact.sh" --source-commit "$signed_commit" "$lua_archive"
printf 'return 43\n' >"$lua_payload/module.lua"
stage_lua
"$fixture/scripts/verify_lua_artifact.sh" "$lua_archive"
if "$fixture/scripts/verify_lua_artifact.sh" --source-commit "$signed_commit" "$lua_archive" >"$work/result" 2>"$work/error"; then
  printf 'version test: release accepted Lua binding bytes outside the signed commit\n' >&2
  exit 1
fi
rg -q 'module.lua differs from the signed commit' "$work/error"
printf 'Version resolution, signed release identity, and archived source identity: passed\n'
