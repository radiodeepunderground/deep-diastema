#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
if [[ $# -lt 2 || $# -gt 8 ]]; then echo "render.sh input.wav output.wav [width bassHz inputDb outputDb guard bypass]" >&2; exit 2; fi
root=$(cd "$(dirname "$0")/.." && pwd)
[[ -f "$1" && ! -e "$2" && "$2" == *.wav ]] || { echo "Entrée absente ou sortie invalide/existante" >&2; exit 2; }
probe(){ ffprobe -v error -select_streams a:0 -show_entries stream="$1" -of csv=p=0 -i "$2"; }
[[ $(probe channels "$1") == 2 ]] || { echo "Stéréo requise" >&2; exit 2; }
rate=$(probe sample_rate "$1")
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
ffmpeg -nostdin -v error -xerror -i "$1" -map 0:a:0 -f f32le - | \
 "$root/build/deep_pcm" "$rate" "${3:-100}" "${4:-0}" "${5:-0}" "${6:-0}" "${7:-1}" "${8:-0}" | \
 ffmpeg -nostdin -v error -f f32le -ar "$rate" -ac 2 -i - -c:a pcm_f32le "$tmp/out.wav"
cp -n "$tmp/out.wav" "$2"
