#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# No station, Docker daemon or audio device required.
set -euo pipefail
cd "$(dirname "$0")/.."
bash tools/build.sh
bash tests/wav.sh
python3 -B tools/pack_linux.py
bash tests/terminal.sh
for suite in linux_cli auto_mounts uninstall purge check_server16 rdu_signature rdu_maintenance; do
    python3 -B "tests/$suite.py"
done
bash tests/install_recovery.sh
php -l deploy/server/switch_rdu.php
node tests/clip16.cjs
for test in web_live web_meters over18; do
    "${CXX:-c++}" -std=c++20 -Wall -Wextra -Wpedantic -O2 -pthread -DRDU_METERS -Idsp_core \
        "tests/$test.cpp" -o "build/$test"
done
build/web_live
build/web_meters | python3 -B tests/check_meters.py
build/over18
bash tests/server16.sh
