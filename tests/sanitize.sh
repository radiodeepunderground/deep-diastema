#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/checks
for test in spatial bridge analyzer meters tone bass dynamics lazer presence restore stress ladspa transitions; do
    "${CXX:-c++}" -std=c++20 -pthread -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Idsp_core "tests/$test.cpp" -o "build/checks/$test"
    "build/checks/$test"
done
