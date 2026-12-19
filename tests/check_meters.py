# SPDX-License-Identifier: GPL-3.0-only
import json
import sys

quiet, mono, anti, limited = map(json.loads, sys.stdin)
assert all(quiet[k] is None for k in ("corr", "m", "s", "tp", "i"))
assert mono["corr"] == 1 and anti["corr"] == -1
assert all(abs(mono[k] + 20) < 0.05 for k in ("left", "right", "tp", "m", "s"))
assert abs(mono["i"] + 20) < 0.25
assert len(mono["scope"]) == 1681 and len(mono["fft"]) == 96
assert max(range(96), key=mono["fft"].__getitem__) in (53, 54, 55)
assert 5.8 < limited["gr"] < 6.2 and limited["tp"] <= -6
print("Metering OK · silence, mono, phase, LUFS, TP, FFT, GR")
