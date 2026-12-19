# SPDX-License-Identifier: GPL-3.0-only
"""Offline RDU installation tests. No network or Docker daemon required."""

import json
import math
import os
import re
import subprocess as sp
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(root / "deploy/server"), str(root / "deploy/web")]
import app
import check_rdu
import rdu_profile as profile

field = profile.station_block()
assert "lazer_pct=0.0" in field and "ceiling_dbtp=-2.7" in field
assert field.count("radio = ladspa.deepdiastemaserver(") == 1
for rate, db in [(256, -0.5), (128, -1.6)]:
    coefficient = re.search(r'b="' + str(rate) + r'k"[^\n]*then ([0-9.]+)', field)[1]
    assert abs(20 * math.log10(float(coefficient)) - db) < 1e-8
assert "override=null" in field and "else 1.0 end" in field
base = "".join(
    f'radio_enc_mp3_{k} = ffmpeg.encode.audio(\n    %ffmpeg(%audio(codec="libmp3lame", ac=2, ar=44100, b="{k}k")),\n    radio\n)\n'
    for k in (256, 128)
)
assert check_rdu.proposed(base, field) == field + base
for source in [
    "radio = normalize(target = 0., radio)\n" + base,
    "radio = compress.exponential(radio, mu = 1.0)\n" + base,
    base + base,
    base.replace("128k", "96k"),
    "radio = stereotool(radio)\n" + base,
    "# startcustomconfig(custom_config)\n" + base,
    field + base,
    "radio = ladspa.master_me(radio)\n" + base,
]:
    try:
        check_rdu.proposed(source, field)
    except ValueError:
        pass
    else:
        raise AssertionError("unsafe preflight")
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    (path / "bank.json").write_text(profile.bank())
    app.configure(root / "deploy/server", path)
    bank = json.loads((path / "bank.json").read_text())
    assert (
        len(bank) == 1 and bank[0]["name"] == profile.NAME and bank[0]["values"] == profile.VALUES
    )
    params = dict(re.findall(r"^  (\w+)=([^,]+),$", field, re.MULTILINE))
    assert len(params) == len(app.core.ports) == 35
    for (name, lo, hi), value in zip(app.core.ports, profile.VALUES):
        assert float({"true": "1", "false": "0"}.get(params[name], params[name])) == value
    # Exercise the portable startup reader with the station profile.
    binary = path / "startup_check"
    src = r"""
#include "live.hpp"
#include <iostream>
#include <cassert>
int main() {
    rdu::Frame frame{}, stored{};
    std::string status;
    unsigned session,revision;
    assert(std::cin >> status >> session >> revision);
    assert(status=="ok" && rdu::Startup::parse(std::cin,frame));
    if(!rdu::Startup::load(stored)) assert(rdu::Startup::save(frame,true));
    assert(rdu::Startup::load(stored));
    auto processor=std::make_unique<rdu::LiveProcessor>();
    assert(processor->prepare(44100) && processor->overridden && processor->active==stored);
}
"""
    sp.run(
        [
            "c++",
            "-std=c++20",
            "-DRDU_STARTUP",
            "-DRDU_METERS",
            "-DRDU_SERVER",
            '-DRDU_CONFIG_DIR="/unused"',
            "-I" + str(root / "dsp_core"),
            "-I" + str(root / "plugins/ladspa"),
            "-x",
            "c++",
            "-",
            "-o",
            str(binary),
        ],
        input=src,
        text=True,
        check=True,
    )
    env = dict(os.environ, RDU_DIASTEMA_TEST_DIR=tmp)
    sp.run([str(binary)], input=profile.seed(), text=True, env=env, check=True)
    startup = path / "startup-016"
    saved = startup.read_text()
    assert saved.startswith("RDU015 ") and len(saved.split()) == 36
    assert all(abs(float(a) - b) < 1e-5 for a, b in zip(saved.split()[1:], profile.VALUES))
    sp.run(
        [str(binary)], input=profile.seed().replace("-2.7", "-2.0"), text=True, env=env, check=True
    )
    assert saved == startup.read_text()
print("OK RDU · 35 controls, MP3 factors, station checks, bank and startup")
