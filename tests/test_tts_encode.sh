#!/usr/bin/env bash
set -euo pipefail
[[ $# == 4 ]]
driver=$1
work=$(mktemp -d "$2/tts-codecs.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
ffmpeg=$3
ffprobe=$4
"$driver" "$work"

for format in wav flac mp3 aac opus; do
  case "$format" in
    wav) codec=pcm_s16le; rate=24000 ;;
    opus) codec=opus; rate=48000 ;;
    *) codec=$format; rate=24000 ;;
  esac
  actual=$("$ffprobe" -v error -select_streams a:0 \
    -show_entries stream=codec_name,sample_rate,channels -of csv=p=0 \
    "$work/fixture.$format")
  [[ $actual == "$codec,$rate,1" ]] || {
    printf '%s: unexpected stream info %s\n' "$format" "$actual" >&2
    exit 1
  }
  options=(-xerror)
  # WAVE over a nonseekable stream uses the same unknown sizes as ffmpeg's
  # own WAV muxer on stdout. FFmpeg reports a short last packet at EOF even
  # for its own streamed WAV. The decoded PCM below must match byte for byte.
  if [[ $format == wav ]]; then options=(); fi
  "$ffmpeg" -nostdin -v error "${options[@]}" -i "$work/fixture.$format" \
    -ar 24000 -acodec pcm_s16le -f s16le "$work/$format.raw"
  case "$format" in
    wav|flac) cmp "$work/fixture.pcm" "$work/$format.raw" ;;
    opus)
      [[ $(wc -c <"$work/$format.raw") == 96074 ]]
      ;;
    *)
      size=$(wc -c <"$work/$format.raw")
      [[ $size -ge 96074 && $size -lt 103000 ]]
      ;;
  esac
  # Independent decoders must recover the signal through the tail, including
  # after the final fragmented push. Check the last 200 ms before codec delay.
  od -An -v -td2 -j 86000 -N 9600 "$work/$format.raw" |
    awk '{ for (i=1; i<=NF; i++) { energy+=$i*$i; count++ } }
         END { if (count != 4800 || energy/count < 1500000) exit 1 }'
done
printf 'Decoded all five framed formats, with exact PCM for WAV and FLAC\n'
