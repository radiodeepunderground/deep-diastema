#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
flags=(-DRDU_STARTUP -DRDU_METERS -DRDU_SERVER '-DRDU_CONFIG_DIR="/tmp/diastema-test"' -Wall -Wextra -O2 -std=c++20 -pthread -Idsp_core)
c++ "${flags[@]}" tests/web_live.cpp -o build/web_live16
c++ "${flags[@]}" tests/web_startup.cpp -o build/start16
tmp=$(mktemp -d)
trap 'rmdir "$tmp"' EXIT
build/start16 "$tmp"
python3 -B tests/server16.py
node -e "new (require('vm').Script)(require('fs').readFileSync('deploy/server/index16.html','utf8').split('<script>')[1].split('</script>')[0])"
