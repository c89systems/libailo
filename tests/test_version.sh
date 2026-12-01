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
git -C "$fixture" commit -qS --allow-empty -m 'Signed release fixture'
git -C "$fixture" tag v2.3.5
[[ $(release_version 2>"$work/signature") == 2.3.5 ]]
printf 'Version resolution and signed, clean release identity: passed\n'
