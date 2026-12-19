# SPDX-License-Identifier: GPL-3.0-only
"""Install immutable per-build bind sources on a standard, fresh Compose host."""

import hashlib
import json
import os
import re
import subprocess as sp
import sys
import tempfile
from pathlib import Path

TARGETS = ("/usr/lib/ladspa/deepdiastemaserver.so", "/usr/local/bin/rdu-control-016")


def require(ok, msg):
    if not ok:
        raise ValueError(msg)


def layout(labels):
    base = Path(labels.get("com.docker.compose.project.working_dir", ""))
    service = labels.get("com.docker.compose.service", "")
    require(
        base.is_absolute() and base.is_dir() and base.resolve() == base,
        "Dossier Compose introuvable.",
    )
    require(re.fullmatch("[a-zA-Z0-9_-]+", service), "Service Compose indéterminé.")
    main = base / "docker-compose.yml"
    require(
        labels.get("com.docker.compose.project.config_files") == str(main) and main.is_file(),
        "Configuration Compose personnalisée. Fusion manuelle requise.",
    )
    for f in (
        "compose.yml",
        "compose.yaml",
        "docker-compose.yaml",
        "docker-compose.override.yml",
        "docker-compose.override.yaml",
        "compose.override.yml",
        "compose.override.yaml",
    ):
        require(
            not os.path.lexists(base / f),
            "Configuration existante préservée. Fusion manuelle requise.",
        )
    require(os.access(base, os.W_OK), "Dossier Compose non accessible en écriture.")
    return main, service


def config(main, extra=None):
    cmd = ["docker", "compose", "-f", str(main)]
    if extra:
        cmd += ["-f", str(extra)]
    return json.loads(sp.check_output(cmd + ["config", "--format", "json"], cwd=main.parent))


def mounts(model, service):
    return {v["target"]: v for v in model["services"][service].get("volumes", [])}


def check(main, service):
    existing = mounts(config(main), service)
    for dest in TARGETS:
        require(
            not any(dest == p or dest.startswith(p.rstrip("/") + "/") for p in existing),
            "Montage en conflit, configuration inchangée.",
        )


def publish(main, service, build):
    check(main, service)
    base = main.parent
    root = base / "deep-diastema-018"
    root.mkdir(mode=0o755, exist_ok=True)
    require(not root.is_symlink() and root.is_dir(), "Stockage non valide.")
    root.chmod(0o755)
    volumes = []
    for dest in TARGETS:
        data = (build / Path(dest).name).read_bytes()
        require(data.startswith(b"\x7fELF"), "Binaire manquant.")
        path = root / (hashlib.sha256(data).hexdigest() + "-" + Path(dest).name)
        if not path.exists():
            with tempfile.NamedTemporaryFile(dir=root, delete=False) as t:
                t.write(data)
            tmp = Path(t.name)
            try:
                tmp.chmod(0o555)
                os.link(tmp, path)
            finally:
                tmp.unlink()
        require(
            not path.is_symlink() and path.read_bytes() == data, "Binaire persistant différent."
        )
        rescue = Path.home() / ".local/share/deep-diastema-016/rescue"
        rescue.mkdir(mode=0o700, parents=True, exist_ok=True)
        require(
            not rescue.is_symlink() and rescue.resolve() == rescue, "Stockage de secours invalide."
        )
        backup = rescue / path.name
        if not backup.exists():
            with backup.open("xb") as f:
                f.write(data)
            backup.chmod(0o400)
        require(not backup.is_symlink() and backup.read_bytes() == data, "Sauvegarde différente.")
        volumes.append(
            {
                "type": "bind",
                "source": str(path),
                "target": dest,
                "read_only": True,
                "bind": {"create_host_path": False},
            }
        )
    # JSON is a YAML subset. Never merge by editing an existing override.
    dest = base / "docker-compose.override.yml"
    with tempfile.NamedTemporaryFile(dir=base, mode="w", suffix=".yml", delete=False) as f:
        json.dump({"services": {service: {"volumes": volumes}}}, f, indent=2)
    tmp = Path(f.name)
    try:
        combined = mounts(config(main, tmp), service)
        for v in volumes:
            actual = combined[v["target"]]
            require(
                all(actual.get(k) == v[k] for k in ("type", "source", "read_only"))
                and actual.get("bind", {}).get("create_host_path", False) is False,
                "Montage Compose non validé.",
            )
        os.link(tmp, dest)
    finally:
        tmp.unlink()
    print("Montages préparés pour la prochaine recréation de", service, "dans", dest)


if __name__ == "__main__":
    try:
        cid = sys.argv[1]
        info = json.loads(
            sp.check_output(["docker", "inspect", "--type", "container", "azuracast"])
        )[0]
        require(info["Id"] == cid, "Conteneur modifié.")
        main, service = layout(info["Config"]["Labels"])
        if sys.argv[2] == "check":
            check(main, service)
        elif sys.argv[2] == "publish":
            publish(main, service, Path("out"))
        else:
            raise ValueError("Opération inconnue.")
    except (OSError, ValueError, KeyError, sp.CalledProcessError) as err:
        raise SystemExit("Persistance Docker interrompue · " + str(err))
