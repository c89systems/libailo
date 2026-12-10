#!/usr/bin/env bash
# Copyright 2026 C89 Systems AB. SPDX-License-Identifier: MIT.
set -euo pipefail
binary=$1 wav=$2 build=$3
shift 3
work=$(mktemp -d "$build/transcribe.XXXXXXXX")
trap 'cmake -E rm -r -- "$work"' EXIT
opts=(--offline "$@")

"$binary" --help | rg -q 'transcribe.*alias: tx'
"$binary" tx --help | rg -q 'Default PipeWire playback monitor'
if "$binary" tx --mic --mix >"$work/out" 2>"$work/log"; then
  printf 'Transcribe accepted two input sources\n' >&2
  exit 1
fi
[[ ! -s "$work/out" ]]
rg -q 'Invalid transcription arguments' "$work/log"

"$binary" tx "$wav" "${opts[@]}" --log-level trace >"$work/raw.json" 2>"$work/log"
rg -q 'Starting transcription' "$work/log"
rg -q 'Speech receiver opened' "$work/log"
jq -er '
  select(length > 3 and all(.[]; .timestamp_clock == "audio"
    and (.timestamp_ms >= 0 and .timestamp_ms == (.timestamp_ms | floor)))
    and ([.[].speaker_label] | index("P1") and index("P2"))
    and any(.[]; .type == "Final"))
  | reduce .[] as $event (""; if $event.text then
      . + (if length == 0 or $event.join_previous then "" else " " end) + $event.text
    else . end)' "$work/raw.json" >"$work/flattened"
rg -iq 'quilter.*phoebe' "$work/flattened"

"$binary" transcribe "$wav" "${opts[@]}" --format text -o "$work/record.txt" >"$work/out" 2>"$work/log"
[[ ! -s "$work/out" ]]
rg -q '^\[00:[0-9:.]+\] \[P1\] ' "$work/record.txt"
rg -q '^\[00:[0-9:.]+\] \[P2\] ' "$work/record.txt"
strip_labels() {
  sed -E 's/^(\[(P[0-9]+|Overlap|Unknown speaker)\] )+//' | paste -sd ' ' -
}
sed -E 's/^\[[^]]+\] //' "$work/record.txt" | strip_labels >"$work/text-words"
cmp "$work/flattened" "$work/text-words"

"$binary" tx "$wav" "${opts[@]}" --format srt --output "$work/captions.srt" 2>"$work/log"
awk '
    function milliseconds(stamp, p) {
      split(stamp, p, /[:,]/)
      return (p[1] * 3600 + p[2] * 60 + p[3]) * 1000 + p[4]
    }
    BEGIN { RS=""; FS="\n" }
    { if ($1 != NR || NF < 3 || NF > 4 || $2 !~ /^[0-9:]+,[0-9]+ --> [0-9:]+,[0-9]+$/)
        exit 1
      split($2, time, " --> ")
      start = milliseconds(time[1]); end = milliseconds(time[2]);
      if (start < previous || end <= start) exit 1
      previous = end
      for (i = 3; i <= NF; i++) {
        if (length($i) > 42) exit 1
        print $i
      }
    }
    END { if (NR < 2) exit 1 }
  ' "$work/captions.srt" >"$work/srt-lines"
strip_labels <"$work/srt-lines" >"$work/srt-words"
cmp "$work/flattened" "$work/srt-words"

cp -- "$wav" "$work/input.wav"
ln -- "$work/input.wav" "$work/alias.wav"
if "$binary" tx "$work/input.wav" -o "$work/alias.wav" 2>"$work/log"; then
  printf 'Transcribe accepted an output aliasing the input audio\n' >&2
  exit 1
fi
rg -q 'Transcript output is also an input file' "$work/log"
cmp "$wav" "$work/input.wav"
printf 'Transcribed the same speech to timestamped JSON, text and SRT\n'
