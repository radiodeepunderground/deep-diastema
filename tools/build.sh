#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
flags=(-std=c++20 -Wall -Wextra -Wpedantic -O2 -pthread -Idsp_core)
"${CXX:-c++}" "${flags[@]}" tools/pcm.cpp -o build/deep_pcm

tests=(spatial bridge analyzer meters tone bass dynamics lazer presence restore stress ladspa transitions)
for test in "${tests[@]}"; do
    "${CXX:-c++}" "${flags[@]}" "tests/$test.cpp" -o "build/${test}_tests"
    "build/${test}_tests"
done
