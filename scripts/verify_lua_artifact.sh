#!/usr/bin/env bash
set -euo pipefail
root=$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
source_commit=
commit_args=()
if [[ ${1:-} == --source-commit ]]; then
  [[ ${2:-} =~ ^([0-9a-f]{40}|[0-9a-f]{64})$ ]] || exit 2
  source_commit=$2
  commit_args+=("$1" "$2")
  shift 2
fi
[[ $# -eq 1 && -f "$1" && ! -L "$1" ]] || { printf 'Usage: verify_lua_artifact.sh [--source-commit SHA] artifact\n' >&2; exit 2; }
artifact=$(realpath "$1")
base=${artifact##*/}
[[ "$base" =~ ^lua-ailo-([0-9]+\.[0-9]+\.[0-9]+)(\.tar\.gz|-1\.rockspec|-1\.src\.rock)$ ]] || exit 2
version=${BASH_REMATCH[1]}
name="lua-ailo-$version"
mkdir -p "$root/build/lua-packaging"
work=$(mktemp -d "$root/build/lua-packaging/verify.XXXXXXXX")
trap 'cmake -E rm -rf "$work"' EXIT
case "$base" in
  *.src.rock)
    printf '%s\n' "$name-1.rockspec" "$name.tar.gz" | LC_ALL=C sort > "$work/expected"
    unzip -Z -1 "$artifact" | LC_ALL=C sort > "$work/actual"
    diff -u "$work/expected" "$work/actual"
    for file in "$name-1.rockspec" "$name.tar.gz"; do
      unzip -p "$artifact" "$file" > "$work/$file"
      "$root/scripts/verify_lua_artifact.sh" "${commit_args[@]}" "$work/$file"
      if [[ -f "${artifact%/*}/$file" ]]; then cmp "$work/$file" "${artifact%/*}/$file"; fi
    done
    ;;
  *.rockspec)
    if [[ -n "$source_commit" ]]; then
      git -C "$root" cat-file blob "$source_commit:lua/lua-ailo.rockspec.in" |
        sed "s/@VERSION@/$version/g" >"$work/expected"
    else
      sed "s/@VERSION@/$version/g" "$root/lua/lua-ailo.rockspec.in" >"$work/expected"
    fi
    cmp "$work/expected" "$artifact"
    luarocks lint "$artifact"
    ;;
  *.tar.gz)
    tar -tzf "$artifact" > "$work/entries"
    [[ -z $(LC_ALL=C sort "$work/entries" | uniq -d) ]] || exit 1
    while IFS= read -r row; do case "${row:0:1}" in -|d) ;; *) exit 1 ;; esac; done < <(tar -tvzf "$artifact")
    while IFS= read -r entry; do
      [[ "$entry" == "$name/"* && ! "$entry" =~ (^|/)\.\.?(/|$) ]] || exit 1
    done < "$work/entries"
    tar -xzf "$artifact" -C "$work"
    payload="$work/$name"
    [[ $(cat "$payload/VERSION") == "$version" ]] || exit 1
    sources="$root/lua/source-manifest.txt"
    if [[ -n "$source_commit" ]]; then
      sources="$work/sources"
      git -C "$root" cat-file blob "$source_commit:lua/source-manifest.txt" >"$sources"
    fi
    { cat "$sources"; printf 'LICENSE\nVERSION\nSOURCE-MANIFEST.sha256\n'; } | LC_ALL=C sort > "$work/expected"
    (cd "$payload" && rg --files --hidden --no-ignore | LC_ALL=C sort) > "$work/actual"
    diff -u "$work/expected" "$work/actual"
    { cat "$sources"; printf 'LICENSE\nVERSION\n'; } | LC_ALL=C sort > "$work/ledger-expected"
    : > "$work/ledger-actual"
    while IFS= read -r row; do
      [[ "$row" =~ ^[0-9a-f]{64}[[:space:]][[:space:]](.+)$ ]] || exit 1
      file=${BASH_REMATCH[1]}
      [[ "$file" != /* && ! "$file" =~ (^|/)\.\.?(/|$) ]] || exit 1
      printf '%s\n' "$file" >> "$work/ledger-actual"
    done < "$payload/SOURCE-MANIFEST.sha256"
    LC_ALL=C sort "$work/ledger-actual" -o "$work/ledger-actual"
    diff -u "$work/ledger-expected" "$work/ledger-actual"
    (cd "$payload" && sha256sum --strict -c SOURCE-MANIFEST.sha256 > "$work/checksums")
    status=0
    rg --hidden --no-ignore -a -l -F -e "$root" -e "$HOME" -e 'file://' "$payload" || status=$?
    [[ "$status" == 1 ]] || { printf 'lua-verify: local path in source bytes\n' >&2; exit 1; }
    if [[ -n "$source_commit" ]]; then
      while IFS= read -r file; do
        path="lua/$file"
        if [[ "$file" == LICENSE ]]; then path=LICENSE; fi
        if ! git -C "$root" cat-file blob "$source_commit:$path" | cmp -s -- "$payload/$file" -; then
          printf 'lua-verify: %s differs from the signed commit\n' "$file" >&2
          exit 1
        fi
        case "$(git -C "$root" ls-tree --format='%(objectmode)' "$source_commit" -- "$path")" in
          100644) executable=0 ;;
          100755) executable=$((0100)) ;;
          *) printf 'lua-verify: invalid signed file mode for %s\n' "$file" >&2; exit 1 ;;
        esac
        mode=$(stat -c %a -- "$payload/$file")
        if (( (8#$mode & 0100) != executable )); then
          printf 'lua-verify: executable mode differs from the signed commit for %s\n' "$file" >&2
          exit 1
        fi
      done < <(cat "$sources"; printf 'LICENSE\n')
    fi
    ;;
esac
printf 'Lua final artifact verified: %s\n' "$base"
