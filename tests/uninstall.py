# SPDX-License-Identifier: GPL-3.0-only
"""Offline removal tests. Neither Docker nor a station is contacted."""

import copy
import hashlib
import json
import sys
import tempfile
from pathlib import Path
from unittest.mock import Mock, patch

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "deploy/server"))
import cli_linux as cli
import uninstall as u


def refuses(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError("Unsafe removal accepted")


with tempfile.TemporaryDirectory() as work:
    base = Path(work).resolve()
    src = base / "deep-diastema-018"
    src.mkdir()
    main = base / "docker-compose.yml"
    main.write_text("test")
    overlay = base / "docker-compose.override.yml"
    mounts = []
    hashes = {}
    for dest in u.svc.TARGETS:
        content = dest.encode()
        sha = hashlib.sha256(content).hexdigest()
        binary = src / (sha + "-" + Path(dest).name)
        binary.write_bytes(content)
        hashes[dest] = sha
        mounts.append(
            {
                "type": "bind",
                "source": str(binary),
                "target": dest,
                "read_only": True,
                "bind": {"create_host_path": False},
            }
        )
    doc = {"services": {"web": {"volumes": mounts}}}
    raw = json.dumps(doc, indent=2).encode()
    overlay.write_bytes(raw)
    paths = u.check_overlay(base, "web", raw)
    extra = copy.deepcopy(doc)
    extra["services"]["web"]["environment"] = {"OTHER": "1"}
    refuses(u.check_overlay, base, "web", json.dumps(extra, indent=2).encode())
    binary.write_bytes(b"bad")
    refuses(u.check_overlay, base, "web", raw)
    binary.write_bytes(content)
    lock = base / "installation.lock"
    lock.touch()
    plain = {
        "services": {
            "web": {
                "image": "test",
                "volumes": [{"type": "volume", "source": "data", "target": "/stations"}],
            }
        },
        "volumes": {"data": {"name": "project_data"}},
    }
    full = copy.deepcopy(plain)
    full["services"]["web"]["volumes"].extend(mounts)
    u.validate_models(copy.deepcopy(full), plain, "web", paths)
    extra = copy.deepcopy(full)
    extra["services"]["web"]["image"] = "changed"
    refuses(u.validate_models, extra, plain, "web", paths)
    labels = {
        "com.docker.compose.project.working_dir": str(base),
        "com.docker.compose.project": "azuracast",
        "com.docker.compose.service": "web",
        "com.docker.compose.project.config_files": str(main) + "," + str(overlay),
    }
    az = {
        "Id": "cid",
        "Image": "i",
        "Config": {"Labels": labels},
        "Mounts": [{"Destination": "/stations", "Name": "project_data", "RW": True}],
    }
    ui = {
        "Id": "uid",
        "Config": {"Labels": {"rdu.station": "demo"}},
        "Mounts": [
            {"Destination": "/station", "Source": "vol", "RW": False},
            {"Destination": "/data", "Name": u.svc.NAME + "-data"},
            {"Destination": "/keys", "Name": u.svc.NAME + "-keys"},
        ],
    }
    log = []
    switch = Mock()

    def fake(*args, **kw):
        if args[:2] == ("docker", "compose"):
            return json.dumps(full if str(overlay) in args else plain)
        if args[1] == "image":
            return "i"
        if args[-2] == "sha256sum":
            return hashes[args[-1]]
        if args[-2] == "cat":
            return "" if switch.called else u.rdu_profile.station_block()
        log.append(args)
        return ""

    with (
        patch.object(u.svc, "STATE", base),
        patch("discover.config", return_value=("cid", "", "demo", "", "", "vol")),
        patch.object(
            u.svc, "inspect_service", side_effect=lambda n: az if n == "azuracast" else ui
        ),
        patch.object(u, "run", side_effect=fake),
        patch.object(u, "recreate") as restart,
        patch.object(u, "confirm_recovery") as verify,
    ):
        endpoint = base / "endpoint"
        refuses(u.uninstall, "host", "lan", switch, True)
        endpoint.write_text("https://other:8443/ lan")
        refuses(u.uninstall, "host", "lan", switch, False)
        endpoint.write_text("https://host:8443/ lan")
        u.uninstall("host", "lan", switch, True)
        with patch("builtins.input", return_value="wrong"):
            refuses(u.uninstall, "host", "lan", switch, False)
        assert not log and not switch.called and not restart.called
        with patch("builtins.input", return_value="demo"):
            verify.side_effect = ValueError("simulated failure")
            refuses(u.uninstall, "host", "lan", switch, False)
            assert overlay.read_bytes() == raw and restart.call_count == 2 and not log
            verify.side_effect = None
            switch.reset_mock()
            u.uninstall("host", "lan", switch, False)
            switch.assert_called_once_with("host", "lan", "off", confirmed=True)
            assert log == [("docker", "stop", "--time", "15", "uid"), ("docker", "rm", "uid")]
            assert not overlay.exists() and main.read_text() == "test"
            assert all(p.read_bytes() == dest.encode() for dest, (p, _) in paths.items())
with (
    patch.object(cli, "local_host", return_value=("host", "net")),
    patch.object(u, "uninstall") as call,
):
    cli.main(["uninstall", "--dry-run"])
    call.assert_called_once_with("host", "net", cli.switch, True)
print("OK removal, dry run, cancellation, rollback, persistence and Compose guards")
