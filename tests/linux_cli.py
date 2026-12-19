# SPDX-License-Identifier: GPL-3.0-only
"""Offline standalone package and first-install flow tests."""

import base64
import io
import subprocess as sp
import sys
import tempfile
import zipfile
from pathlib import Path
from unittest.mock import patch

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "deploy/server"))
import cli_linux as cli

script = root / "build" / "deep.sh"
sp.run(["bash", "-n", script], check=True)
assert sp.check_output(["bash", script, "config"]) == cli.profile.station_block().encode()
raw = script.read_bytes()
header, body = raw.split(b"\n#DEEP_PAYLOAD\n")
data = base64.b64decode(b"".join(line[1:] for line in body.splitlines()))
with zipfile.ZipFile(io.BytesIO(data)) as archive:
    assert archive.testzip() is None
    assert not any(
        n.endswith((".log", ".key", ".pem", ".wav", ".mp3", ".env")) for n in archive.namelist()
    )
    assert "plugins/ladspa/plugin.cpp" in archive.namelist()
    assert "deploy/server/install.sh" in archive.namelist()
    assert "deploy/server/cli_linux.py" in archive.namelist()
    assert "deploy/server/uninstall.py" in archive.namelist()
    assert "deploy/server/purge.py" in archive.namelist()
    assert "LICENSE" in archive.namelist()
    for header in ("analyzer", "bridge", "meters"):
        assert f"dsp_core/{header}.hpp" in archive.namelist()
    for name in archive.namelist():
        assert name == "LICENSE" or name.startswith(
            ("deploy/server/", "deploy/web/", "plugins/ladspa/", "dsp_core/", "tests/")
        )
        assert archive.read(name) == (root / name).read_bytes()


def refused(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError("unsafe operation")


with tempfile.TemporaryDirectory() as tmp:
    folder = Path(tmp).resolve()
    broken = folder / "bad.sh"
    broken.write_bytes(raw[:-12] + b"AAAA\n")
    assert sp.run(["bash", broken, "config"], check=False, capture_output=True).returncode != 0
    ep = folder / "endpoint"
    ip = "10.23.42.55"
    local = [ip, "172.17.0.1"]
    refused(cli.target, None, local, ep)
    refused(cli.target, "10.23.42.33", local, ep)
    refused(cli.target, "10.23.42.56", local, ep)
    refused(cli.target, ip + "/16", local, ep)
    ep.write_text("https://" + ip + ":8443/ 10.23.42.0/24")
    assert cli.target(None, local, ep) == (ip, "10.23.42.0/24")
    ep.write_text("https://" + ip + ":8443/ 10.23.42.32/27")
    assert cli.target(None, local, ep) == (ip, "10.23.42.32/27")
    ep.write_text("https://" + ip + ":8443/ 10.23.42.0/27")
    refused(cli.target, None, local, ep)
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        archive.extractall(folder / "src")

    def fake(*args):
        return ip if args[0] == "hostname" else "azuracast"

    with (
        patch.object(cli, "HERE", folder / "src/deploy/server"),
        patch.object(cli, "BUNDLE_ROOT", folder / "src", create=True),
        patch.object(cli.service, "STATE", folder / "state"),
        patch.object(cli.service, "run", side_effect=fake),
        patch.object(cli.discover, "config", return_value=("cid", "image", "test_station")),
        patch.object(cli.shutil, "which", return_value="ok"),
        patch.object(Path, "home", return_value=folder),
        patch.object(cli.sp, "run") as invoke,
        patch("builtins.input", side_effect=["no", ip, ip, ip]),
        patch("builtins.print"),
    ):
        refused(cli.install, ip, "10.23.42.0/24")
        invoke.assert_not_called()
        home = folder / "deep-diastema"
        assert not home.exists()
        home.symlink_to(folder / "src", target_is_directory=True)
        refused(cli.install, ip, "10.23.42.0/24")
        home.unlink()
        home.mkdir()
        home.chmod(0o755)
        refused(cli.install, ip, "10.23.42.0/24")
        invoke.assert_not_called()
        home.chmod(0o700)
        cli.install(ip, "10.23.42.0/24")
        invoke.assert_called_once()
        cmd = invoke.call_args.args[0]
        opts = invoke.call_args.kwargs
        assert opts["cwd"].parent.parent == home
        assert opts["cwd"].parent.name.startswith("maintenance-")
        assert cmd == ["bash", "deploy/server/install.sh", ip, "10.23.42.0/24", "test_station"]
        assert (opts["cwd"] / cmd[1]).read_bytes() == (root / cmd[1]).read_bytes()
print(
    "OK Linux · archive, intégrité, bloc RDU, IP locale, refus de cible absente, installation simulée"
)

# Ensure the two shortcuts use the exact same block, refuse an occupied field
# and never restart anything on cancellation or on a protected target.
import json

with (
    patch.object(cli.discover, "config", return_value=("cid", "image", "test_station")),
    patch.object(
        cli.service,
        "inspect_service",
        return_value={"Config": {"Labels": {"rdu.station": "test_station"}}},
    ),
    patch.object(
        cli.service,
        "run",
        return_value="# startcustomconfig(custom_config)\nradio = ladspa.stereotool(radio)",
    ),
    patch("builtins.input", return_value="no"),
    patch.object(cli.sp, "run") as invoke,
):
    refused(cli.switch, ip, "10.23.42.0/24", "on")
    refused(cli.switch, ip, "10.23.42.0/24", "off")
    invoke.assert_not_called()
with (
    patch.object(cli.discover, "config", return_value=("cid", "image", "test_station")),
    patch.object(
        cli.service,
        "inspect_service",
        return_value={"Config": {"Labels": {"rdu.station": "test_station"}}},
    ),
    patch.object(
        cli.service,
        "run",
        side_effect=[
            cli.profile.station_block(),
            "lazer_pct",
            cli.profile.seed().strip() + " saved",
        ],
    ),
    patch("builtins.input", return_value=ip),
    patch.object(cli.sp, "run", return_value=sp.CompletedProcess([], 0, "", "")) as invoke,
):
    for mode in ("on", "off"):
        cli.switch(ip, "10.23.42.0/24", mode)
        assert json.loads(invoke.call_args.kwargs["input"]) == [
            mode,
            "test_station",
            cli.profile.station_block(),
        ]
print("OK activation, retrait, annulation et refus de superposition")
