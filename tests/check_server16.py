# SPDX-License-Identifier: GPL-3.0-only
"""Static package and single-station discovery checks without a Docker daemon."""

import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "deploy/server"))
import discover

cid = "a" * 64


def fake(*args):
    if args[0] == "hostname":
        return "10.23.42.55"
    if args[1] == "inspect":
        return json.dumps(
            [
                {
                    "State": {"Running": True},
                    "Name": "/azuracast",
                    "Id": cid,
                    "Image": "image",
                    "Mounts": [
                        {
                            "RW": True,
                            "Type": "volume",
                            "Destination": "/var/azuracast/stations",
                            "Source": "/var/lib/docker/volumes/stations/_data",
                        }
                    ],
                }
            ]
        )
    tail = args[5:]
    return {"id": "1000", "liquidsoap": "Liquidsoap 2.4.7", "sh": stations, "realpath": tail[-1]}[
        tail[0]
    ]


discover.run = fake
from types import SimpleNamespace

discover.os = SimpleNamespace(uname=lambda: SimpleNamespace(machine="x86_64"))
stations = "test_station"
config = discover.config("10.23.42.55", "10.23.42.0/24", stations)
assert config[-1].endswith("/stations/_data/test_station/config/.deep16")
for ip, net, stations in [
    ("10.23.42.55", "10.23.42.0/24", "one\ntwo"),
    ("10.23.42.55", "0.0.0.0/0", "rdu"),
    ("10.23.42.55", "10.23.42.0/24", "../bad"),
]:
    try:
        discover.config(ip, net)
    except SystemExit:
        continue
    raise AssertionError("unsafe selection")
with tempfile.TemporaryDirectory() as d:
    path = Path(d) / "opt/deep/app"
    path.mkdir(parents=True)
    for name in ["server.py", "preset_bank.py", "index16.html", "app.py"]:
        shutil.copy(
            root / "deploy" / ("server" if name in ["index16.html", "app.py"] else "web") / name,
            path,
        )
    subprocess.run(
        [sys.executable, "-B", "-c", 'import app;app.configure(app.Path.cwd(),app.Path("data"))'],
        cwd=path,
        check=True,
    )
print("Station detection, ambiguity, address restriction, container layout OK")
