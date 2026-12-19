# SPDX-License-Identifier: GPL-3.0-only
"""Retire a verified DEEP installation, then erase only its own artifacts."""

import fcntl
import json
import os
import re
from pathlib import Path

import discover
import maintenance as svc
import uninstall
from maintenance import require, run

# Preserve removal support for the verified kits installed before automatic recreation.
BEFORE_AUTO_MOUNTS = {
    "deploy/server/cli_linux.py": "94a6aad2b09b4c96435d8fa0f626136b109d7a6a3568f6d01c5db75a88664f06",
    "deploy/server/install.sh": "38906e474e53e7f75c1c528f79df3076a7923b33121b0efb61d902ca9280c9a7",
    "deploy/server/persist18.py": "2b34893d91d88075e49709a0aae0405308e2a283c7f5901dfed27e53d9a3d9f1",
    "deploy/server/uninstall.py": "b926739e1e77cfba279beb9196412d30a1fed381a247f115adb48df82296db8e",
    "deploy/server/purge.py": "5896bade3b6773072def83fe567306d96d928030bcb1ed6f18f58a35c0ad92f1",
}
TAG = svc.NAME + ":local"
VOLUMES = [svc.NAME + suffix for suffix in ("-keys", "-data")]
OUTPUTS = [
    "activate.liq",
    "cert.log",
    "check",
    "deepdiastemaserver.so",
    "rdu-control-016",
    "rdu-watch-016",
    "returned.html",
    "settings.h",
    "private/bank.json",
    "private/cert.pem",
    "private/fingerprint",
    "site/LICENSE",
    "site/app.py",
    "site/index16.html",
    "site/Dockerfile",
    "site/server.py",
    "site/preset_bank.py",
]


def inventory(root, allowed):
    """Reject additional files, links and mount points before any deletion."""
    require(root.resolve() == root and root.is_dir(), "Dossier DEEP non reconnu.")
    files = {root / name for name in allowed}
    dirs = {parent for f in files for parent in f.parents if root in parent.parents}
    for path in [root, *root.rglob("*")]:
        require(not path.is_symlink() and not path.is_mount(), "Lien ou montage imprévu.")
        if path.is_dir():
            require(path == root or path in dirs, "Dossier supplémentaire. Purge refusée.")
        else:
            require(path in files and path.is_file(), "Fichier supplémentaire. Purge refusée.")
    require(all(p.is_file() for p in files), "Installation incomplète. Purge refusée.")
    return {p: svc.digest(p) for p in files}


def local_files(base, paths):
    home = Path.home() / "deep-diastema"
    require(home.resolve() == home and home.is_dir(), "Dossier de maintenance différent.")
    folders = list(home.glob("maintenance-*"))
    require(len(folders) == 1, "Dossier de maintenance absent ou ambigu.")
    folder = folders[0]
    kit = folder / "kit"
    sources = Path(__file__).resolve().parents[2]
    names = {p.relative_to(sources) for p in sources.rglob("*") if p.is_file()}
    # A kit installed before purge was added lacks just this module.
    if not (kit / "deploy/server/purge.py").exists():
        names.discard(Path("deploy/server/purge.py"))
    expected = [Path("kit") / n for n in names]
    expected.extend(Path("kit/out") / n for n in OUTPUTS)
    files = inventory(folder, expected)
    for name in names:
        sha = files[kit / name]
        require(sha in (svc.digest(sources / name), BEFORE_AUTO_MOUNTS.get(str(name))) or (
            str(name) == "deploy/server/cli_linux.py"
            and sha == "1b5cb5556ed8e1b5683b3952e261b53f86f35f7689fc406f1c7bf87ad91b72ac"
        ), "Kit de maintenance différent ou modifié.")
    binaries = [src.name for src, _ in paths.values()]
    files.update(inventory(base / "deep-diastema-018", binaries))
    state = ["endpoint", "detected", "installation.lock", "signature.liq", "fingerprint"]
    files.update(inventory(svc.STATE, state + ["rescue/" + b for b in binaries]))
    for src, digest in paths.values():
        require(files[svc.STATE / "rescue" / src.name] == files[kit / "out" / src.name[65:]]
                == digest, "Composants de maintenance différents.")
    require(files[svc.STATE / "fingerprint"] == files[kit / "out/private/fingerprint"],
            "Certificat de régie différent.")
    return files, (folder, base / "deep-diastema-018", svc.STATE)


def erase(root, files):
    expected = {p: sha for p, sha in files.items() if root in p.parents}
    require(expected and inventory(root, [p.relative_to(root) for p in expected]) == expected,
            "Contenu modifié. Purge interrompue.")
    for p in expected:
        p.unlink()
    for path in sorted(root.rglob("*"), key=lambda p: len(p.parts), reverse=True):
        path.rmdir()
    root.rmdir()


def docker_assets(slug, uid):
    image = json.loads(run("docker", "image", "inspect", TAG))[0]
    require(image["Config"]["Entrypoint"] == ["python3", "-B", "app.py"]
            and image["Config"]["WorkingDir"] == "/opt/deep/app", "Image non reconnue.")
    attempts = set()
    volumes = json.loads(run("docker", "volume", "inspect", *VOLUMES))
    require({v["Name"] for v in volumes} == set(VOLUMES), "Volumes manquants.")
    for v in volumes:
        labels = v.get("Labels") or {}
        require(v["Driver"] == "local" and not v.get("Options")
                and labels.get("rdu.station") == slug, "Volume non reconnu.")
        attempts.add(labels.get("deep.attempt", ""))
        users = run("docker", "ps", "-aq", "--no-trunc", "--filter", "volume=" + v["Name"])
        require(users == uid, "Volume partagé ou régie différente.")
    require(len(attempts) == 1 and re.fullmatch("[0-9a-f]{32}", next(iter(attempts))),
            "Identifiants de volumes différents.")
    if uid:
        ui = svc.inspect_service(svc.NAME)
        require(ui["Id"] == uid and ui["Image"] == image["Id"]
                and ui["Config"]["Labels"].get("deep.attempt") in attempts,
                "La régie et ses volumes ne correspondent pas.")
    return image["Id"], volumes


def station_data(cid, slug, active, delete=False):
    # Work inside the verified station container, never traverse Docker's host data.
    require(not delete or not active, "DEEP encore actif.")
    path = f"/var/azuracast/stations/{slug}/config/.deep16"
    run("docker", "exec", "-u", "azuracast", cid, "sh", "-ec", """
        test "$(realpath "$1")" = "$1"
        cd "$1"
        test -f startup-016
        for f in * .[!.]* ..?*; do
            test ! -L "$f"
            test -e "$f" || continue
            case "$f" in
                control.sock) test -S "$f" ;;
                startup-016|control.sock.lock) test -f "$f" ;;
                autodj-original.json) test "$2" = True && test -f "$f" || exit 1 ;;
                *) exit 1 ;;
            esac
        done
        if test "$3" = True; then
            rm -f startup-016 control.sock.lock control.sock
            cd ..
            rmdir .deep16
        fi
    """, "sh", path, str(active), str(delete))


def inspect(host, network):
    cid, _, slug, _, _, station = discover.config(host, network)
    az = svc.inspect_service("azuracast")
    labels = az["Config"]["Labels"]
    base = Path(labels["com.docker.compose.project.working_dir"])
    service = labels["com.docker.compose.service"]
    require(az["Id"] == cid and base.is_absolute() and base.resolve() == base
            and os.access(base, os.W_OK), "Projet Docker différent.")
    detected = (svc.STATE / "detected").read_text().splitlines()
    require(len(detected) == 6 and detected[2] == slug and detected[5] == station
            and (svc.STATE / "endpoint").read_text().split() == [f"https://{host}:8443/", network],
            "Compte, station ou adresse différents.")
    overlay = base / "docker-compose.override.yml"
    retired = list(base.glob(".deep-retire-*"))
    if os.path.lexists(overlay):
        require(not retired, "Sauvegarde déjà présente. Vérifier le projet.")
        p = uninstall.plan(host, network)
        require(p["cid"] == cid and p["slug"] == slug, "Station modifiée.")
        raw = p["raw"]
    else:
        require(len(retired) == 1, "Sauvegarde de désinstallation absente ou ambiguë.")
        inventory(retired[0], [overlay.name])
        raw = (retired[0] / overlay.name).read_bytes()
        require(not run("docker", "ps", "-aq", "--filter", f"name=^/{svc.NAME}$"),
                "Régie encore présente.")
        cmd = ["docker", "exec", cid]
        run(*cmd, "sh", "-ec", 'for f do test ! -e "$f"; done', "sh", *svc.TARGETS)
        text = run(*cmd, "cat", f"/var/azuracast/stations/{slug}/config/liquidsoap.liq")
        require(not re.search("deepdiastema|rdu_mp3_gain|rdu_trim_mp3_", text, re.IGNORECASE)
                and "_backend" in run(*cmd, "sh", "-c",
                    "supervisorctl status | grep '_backend .*RUNNING'"), "Vérifier AutoDJ.")
        p = None
    paths = uninstall.check_overlay(base, service, raw)
    files, roots = local_files(base, paths)
    assets = docker_assets(slug, p["uid"] if p else "")
    station_data(cid, slug, bool(p and p["active"]))
    return (slug, station, base, raw, files, roots, assets), p, cid, retired


def purge(host, network, switch, dry_run):
    lock_path = svc.STATE / "installation.lock"
    require(lock_path.is_file() and lock_path.resolve() == lock_path, "Installation DEEP absente.")
    with lock_path.open("rb") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        current = inspect(host, network)
        identity, p, _, _ = current
        slug, _, _, raw, files, roots, assets = identity
        print("Station", slug, "·", host, "· PURGE IRRÉVERSIBLE")
        if p:
            print("Interruption des flux pendant la désinstallation de DEEP.")
        print("Suppression des presets, clés, volumes de régie, image locale et sauvegardes DEEP.")
        print("Le script deep.sh reste disponible pour réinstaller.")
        if dry_run:
            print("Simulation terminée sans modification.")
            return
        token = "PURGE " + slug
        require(input(f"Pour tout effacer, saisir {token} > ").strip() == token, "Annulé.")
        require(inspect(host, network) == current, "État modifié. Purge annulée.")
        if p:
            switch(host, network, "off", confirmed=True)
            require(uninstall.plan(host, network) == dict(p, active=False), "Montages modifiés.")
            uninstall.remove(p)
        final, active, cid, retired = inspect(host, network)
        require(not active and final == identity, "État différent après désinstallation.")
        backup = retired[0] / "docker-compose.override.yml"
        require(backup.read_bytes() == raw, "Sauvegarde modifiée.")
        station_data(cid, slug, False, delete=True)
        run("docker", "volume", "rm", *VOLUMES)
        require(run("docker", "image", "inspect", "-f", "{{.Id}}", TAG) == assets[0],
                "Image modifiée.")
        run("docker", "image", "rm", "--no-prune", TAG)
        backup.unlink()
        retired[0].rmdir()
        for root in roots:
            erase(root, files)
        print("Purge DEEP terminée. Réinstallation possible avec bash deep.sh install.")
