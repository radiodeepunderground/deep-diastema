#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
ffmpeg -v error -f lavfi -i 'anoisesrc=seed=42:duration=1:sample_rate=48000:amplitude=0.25' -af 'pan=stereo|c0=c0|c1=0.4*c0' -c:a pcm_f32le "$tmp/ref.wav"
bash tools/render.sh "$tmp/ref.wav" "$tmp/neutral.wav"
bash tools/render.sh "$tmp/ref.wav" "$tmp/wide.wav" 130 100
for f in ref neutral wide; do
 ffmpeg -v error -i "$tmp/$f.wav" -f f32le "$tmp/$f.raw"
done
cmp "$tmp/ref.raw" "$tmp/neutral.raw"
! cmp -s "$tmp/ref.raw" "$tmp/wide.raw" || exit 1
test "$(wc -c < "$tmp/wide.raw")" -eq 384000
echo 'WAV: neutral bit-identical, wide different, 48000 stereo frames'
