# SPDX-License-Identifier: GPL-3.0-only
"""Exercise the destructive boundary without a Docker daemon."""

import json
import sys
import tempfile
from pathlib import Path
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "deploy/server"))
import cli_linux as cli
import purge as p


def refuses(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError("Unexpected deletion permission")


with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp).resolve()
    root = base / "maintenance-demo"
    root.mkdir()
    target = root / "kit"
    target.mkdir()
    file = target / "test"
    file.write_bytes(b"hello")
    files = p.inventory(root, ["kit/test"])
    foreign = root / "other"
    foreign.touch()
    refuses(p.erase, root, files)
    foreign.unlink()
    outside = base / "unrelated"
    outside.write_bytes(b"hello")
    file.unlink()
    file.symlink_to(outside)
    refuses(p.erase, root, files)
    file.unlink()
    file.write_bytes(b"changed")
    refuses(p.erase, root, files)
    file.write_bytes(b"hello")
    p.erase(root, files)
    assert not root.exists() and outside.read_bytes() == b"hello"

    (base / "installation.lock").touch()
    identity = ("demo", "", base, b"", {}, (), ())
    current = (identity, {"active": True}, "cid", [])
    switch = Mock()
    with patch.object(p.svc, "STATE", base), patch.object(p, "inspect", return_value=current) as plan:
        p.purge("host", "lan", switch, True)
        with patch("builtins.input", return_value="demo"):
            refuses(p.purge, "host", "lan", switch, False)
        with patch("builtins.input", return_value="PURGE demo"):
            plan.side_effect = [current, (identity, None, "another", [])]
            refuses(p.purge, "host", "lan", switch, False)
        switch.assert_not_called()


image = {"Id": "id", "Config": {"Entrypoint": ["python3", "-B", "app.py"],
                                "WorkingDir": "/opt/deep/app"}}
vols = [{"Name": v, "Labels": {"rdu.station": "demo", "deep.attempt": "a" * 32},
         "Driver": "local"} for v in p.VOLUMES]
with patch.object(p, "run") as run:
    run.side_effect = [json.dumps([image]), json.dumps(vols), "shared"]
    refuses(p.docker_assets, "demo", "")
    vols[0]["Labels"]["deep.attempt"] = "b" * 32
    run.side_effect = [json.dumps([image]), json.dumps(vols), "", ""]
    refuses(p.docker_assets, "demo", "")
    vols[0]["Labels"]["rdu.station"] = "other"
    run.side_effect = [json.dumps([image]), json.dumps(vols)]
    refuses(p.docker_assets, "demo", "")

with patch.object(cli, "local_host", return_value=("host", "lan")), patch.object(p, "purge") as call:
    cli.main(["purge", "--dry-run"])
    call.assert_called_once_with("host", "lan", cli.switch, True)
print("OK purge inventory, links, cancellation, stale plan, volume ownership and CLI")
