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

import maintenance as svc
import uninstall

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
    return dest, json.dumps({"services": {service: {"volumes": volumes}}}, indent=2).encode()


def preflight(info, main, service):
    labels = info["Config"]["Labels"]
    project = labels["com.docker.compose.project"]
    require(not main.is_symlink() and not os.getenv("COMPOSE_FILE")
            and not os.getenv("COMPOSE_PROJECT_NAME"), "Projet Compose personnalisé.")
    cmd = uninstall.compose(main.parent, project, main)
    fingerprint = svc.run(*cmd, "config", "--hash", service, cwd=main.parent).split()
    require(fingerprint == [service, labels["com.docker.compose.config-hash"]],
            "Configuration Compose modifiée depuis le démarrage. Recréation refusée.")
    image = config(main)["services"][service]["image"]
    require(svc.run("docker", "image", "inspect", "-f", "{{.Id}}", image) == info["Image"],
            "Image différente. Mise à jour implicite refusée.")
    svc.run("docker", "exec", info["Id"], "sh", "-ec",
            'for f do test ! -e "$f" && test ! -L "$f" || exit 1; done', "sh", *TARGETS)


def check_mounted(info, paths):
    for dest, (src, _) in paths.items():
        matches = [v for v in info["Mounts"] if v["Destination"] == dest]
        require(len(matches) == 1 and matches[0]["Type"] == "bind"
                and matches[0]["Source"] == str(src) and matches[0]["RW"] is False,
                "Montage DEEP absent ou modifiable.")


def observe_shutdown(cid):
    # Supervisor may wait for its next event-loop tick between process groups.
    # Read state on the old container only. Never signal or stop a service.
    observer = """
import socket, time, xmlrpc.client
from supervisor.xmlrpc import Faults, SupervisorTransport

socket.setdefaulttimeout(0.5)
transport = SupervisorTransport(None, None, "unix:///var/run/supervisor.sock")
proxy = xmlrpc.client.ServerProxy("http://localhost", transport=transport)
deadline = time.monotonic() + 10
while time.monotonic() < deadline:
    try:
        proxy.supervisor.getState()
    except xmlrpc.client.Fault as exc:
        if exc.faultCode != Faults.SHUTDOWN_STATE:
            break
    except (OSError, xmlrpc.client.Error):
        break
    time.sleep(0.1)
"""
    try:
        sp.run(["docker", "exec", "-d", cid, "/usr/bin/timeout", "12",
                "/usr/bin/python3", "-I", "-c", observer],
               capture_output=True, timeout=3, check=True)
    except (OSError, sp.SubprocessError):
        print("Observation facultative indisponible. Arrêt standard.", file=sys.stderr)


def activate(info, main, service, host, network):
    # The original AutoDJ settings are still active throughout this transaction.
    original = main.read_bytes()
    overlay, raw = publish(main, service, Path("out"))
    attempted = False
    try:
        p = uninstall.plan(host, network, installing=True)
        require(not p["active"] and p["cid"] == info["Id"] and p["main"] == main
                and p["overlay"] == overlay and p["raw"] == raw and p["service"] == service,
                "La cible a changé avant recréation.")
        paths = uninstall.check_overlay(main.parent, service, raw)
        current = svc.inspect_service("azuracast")
        require(current["Id"] == info["Id"] and current["State"]["Running"],
                "Conteneur modifié pendant la préparation.")
        preflight(current, main, service)
        require(main.read_bytes() == original and overlay.read_bytes() == raw,
                "Fichiers Compose modifiés.")
        observe_shutdown(info["Id"])
        attempted = True
        uninstall.recreate(p, main, overlay)
        cid = uninstall.confirm_recovery(p, installing=True)
        check_mounted(svc.inspect_service("azuracast"), paths)
        require(uninstall.plan(host, network) == dict(p, cid=cid),
                "Station ou configuration différente après recréation.")
        return cid
    except (Exception, KeyboardInterrupt):
        require(not overlay.is_symlink() and overlay.read_bytes() == raw,
                "Surcharge modifiée. Vérification manuelle requise.")
        overlay.unlink()
        if attempted:
            require(main.read_bytes() == original and config(main) == p["model"],
                    "Compose modifié. Reprise automatique refusée.")
            image = p["model"]["services"][service]["image"]
            require(svc.run("docker", "image", "inspect", "-f", "{{.Id}}", image) == p["image"],
                    "Image modifiée. Reprise automatique refusée.")
            print("Échec des montages. Retour au service précédent.", file=sys.stderr)
            uninstall.recreate(p, main)
            uninstall.confirm_recovery(p)
            print("Reprise AutoDJ sans DEEP confirmée.", file=sys.stderr)
        raise


if __name__ == "__main__":
    try:
        cid = sys.argv[1]
        info = json.loads(
            sp.check_output(["docker", "inspect", "--type", "container", "azuracast"])
        )[0]
        require(info["Id"] == cid, "Conteneur modifié.")
        main, service = layout(info["Config"]["Labels"])
        preflight(info, main, service)
        if sys.argv[2] == "check":
            check(main, service)
        elif sys.argv[2] == "publish":
            print(activate(info, main, service, sys.argv[3], sys.argv[4]))
        else:
            raise ValueError("Opération inconnue.")
    except (OSError, ValueError, KeyError, sp.SubprocessError) as err:
        raise SystemExit("Persistance Docker interrompue · " + str(err))
