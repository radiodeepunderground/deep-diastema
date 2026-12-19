# SPDX-License-Identifier: GPL-3.0-only
"""Exercise installation gates and recovery without a Docker daemon."""

import sys
import tempfile
from pathlib import Path
from unittest.mock import call, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "deploy/server"))
import persist18 as mounts


def rejected(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError("Unsafe recreation accepted")


with tempfile.TemporaryDirectory() as work:
    base = Path(work).resolve()
    main = base / "docker-compose.yml"
    main.write_text("original")
    overlay = base / "docker-compose.override.yml"
    raw = b"dedicated"
    labels = {"com.docker.compose.project": "lab", "com.docker.compose.config-hash": "hash"}
    info = {"Id": "before", "Image": "image", "State": {"Running": True},
            "Config": {"Labels": labels}}
    plain = {"services": {"web": {"image": "local"}}}
    p = {
        "cid": "before",
        "image": "image",
        "main": main,
        "service": "web",
        "raw": raw,
        "active": False,
        "model": plain,
        "overlay": overlay,
    }
    targets = {dest: (base / Path(dest).name, "digest") for dest in mounts.TARGETS}
    binds = [
        {"Destination": dest, "Type": "bind", "RW": False, "Source": str(src)}
        for dest, (src, _) in targets.items()
    ]
    mounts.check_mounted({"Mounts": binds}, targets)
    for bad in (binds[:1], binds + binds, [binds[0], dict(binds[1], RW=True)],
                [binds[0], dict(binds[1], Source="other")]):
        rejected(mounts.check_mounted, {"Mounts": bad}, targets)

    with patch.object(mounts.svc, "run") as run, patch.object(mounts, "config", return_value=plain):
        run.return_value = "web other"
        rejected(mounts.preflight, info, main, "web")
        run.side_effect = ["web hash", "other-image"]
        rejected(mounts.preflight, info, main, "web")

    def publish(*args):
        overlay.write_bytes(raw)
        return overlay, raw

    args = (info, main, "web", "host", "lan")
    with (
        patch.object(mounts.sp, "run", side_effect=mounts.sp.TimeoutExpired("docker", 3)) as observer,
        patch.object(mounts, "publish", side_effect=publish),
        patch.object(mounts, "preflight"),
        patch.object(mounts, "config", return_value=plain),
        patch.object(mounts.svc, "run", return_value="image"),
        patch.object(mounts.svc, "inspect_service") as inspect,
        patch.object(mounts.uninstall, "plan") as plan,
        patch.object(mounts.uninstall, "check_overlay", return_value=targets),
        patch.object(mounts.uninstall, "recreate") as recreate,
        patch.object(mounts.uninstall, "confirm_recovery", return_value="after") as wait,
    ):
        plan.return_value = dict(p, cid="unexpected")
        rejected(mounts.activate, *args)
        assert not overlay.exists() and not recreate.called and not observer.called
        plan.return_value = p
        inspect.side_effect = [info, {"Mounts": binds[:1]}]
        rejected(mounts.activate, *args)
        assert not overlay.exists() and main.read_text() == "original"
        assert recreate.call_args_list == [call(p, main, overlay), call(p, main)]
        assert wait.call_args_list == [call(p, installing=True), call(p)]
        recreate.reset_mock()
        inspect.side_effect = [info, {"Mounts": binds}]
        plan.side_effect = [p, dict(p, cid="after")]
        assert mounts.activate(*args) == "after"
        recreate.assert_called_once_with(p, main, overlay)
        assert observer.call_count == 2
        assert observer.call_args.args[0][:4] == ["docker", "exec", "-d", "before"]
        assert overlay.read_bytes() == raw

print("OK Compose drift, image, target, two read-only mounts, rollback and new ID")
