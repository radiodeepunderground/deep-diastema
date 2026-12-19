# SPDX-License-Identifier: GPL-3.0-only
"""Remove only a recognized standalone DEEP overlay and its private dashboard."""

import fcntl
import json
import os
import subprocess as sp
import sys
import tempfile
import time
from pathlib import Path

import maintenance as svc
import rdu_profile
from maintenance import require, run


def check_overlay(base, service, raw):
    paths = {}
    volumes = []
    for item in json.loads(raw)["services"][service]["volumes"]:
        dest = item["target"]
        src = Path(item["source"])
        require(dest in svc.TARGETS and dest not in paths, "Montage étranger ou en double.")
        require(
            src.parent == base / "deep-diastema-018" and src.resolve() == src and src.is_file(),
            "Source de montage non reconnue.",
        )
        sha = svc.digest(src)
        require(src.name == sha + "-" + Path(dest).name, "Empreinte de composant différente.")
        paths[dest] = (src, sha)
        volumes.append(
            {
                "type": "bind",
                "source": str(src),
                "target": dest,
                "read_only": True,
                "bind": {"create_host_path": False},
            }
        )
    # Only the exact file produced by persist18.publish may be moved.
    expected = {"services": {service: {"volumes": volumes}}}
    require(
        len(paths) == len(svc.TARGETS) and raw == json.dumps(expected, indent=2).encode(),
        "Surcharge Docker personnalisée. Fichier préservé.",
    )
    return paths


def compose(base, project, *files):
    args = ["docker", "compose", "-p", project]
    for path in files:
        args += ["-f", str(base / path)]
    return args


def validate_models(full, plain, service, paths):
    mounts = full["services"][service]["volumes"]
    for target, (src, _) in paths.items():
        matches = [v for v in mounts if v["target"] == target]
        require(
            len(matches) == 1
            and matches[0].get("source") == str(src)
            and matches[0].get("read_only") is True,
            "Montages Docker incohérents.",
        )
        mounts.remove(matches[0])
    require(full == plain, "Une autre option Docker serait modifiée.")


def plan(host, network, *, installing=False):
    import discover

    endpoint = svc.STATE / "endpoint"
    require(endpoint.is_file() and not endpoint.is_symlink(), "Adresse de régie absente.")
    require(
        endpoint.read_text().split()[:1] == [f"https://{host}:8443/"],
        "Adresse différente de la régie installée.",
    )
    require(
        not os.getenv("COMPOSE_FILE") and not os.getenv("COMPOSE_PROJECT_NAME"),
        "Contexte Compose personnalisé.",
    )
    cid, _, slug, _, _, station = discover.config(host, network)
    az = svc.inspect_service("azuracast")
    ui = svc.inspect_service(svc.NAME)
    require(
        az["Id"] == cid and ui["Config"]["Labels"].get("rdu.station") == slug,
        "Station différente de la régie.",
    )
    volumes = {v["Destination"]: v for v in ui["Mounts"]}
    require(
        volumes["/station"]["Source"] == station
        and volumes["/station"]["RW"] is False
        and all(volumes["/" + k].get("Name") == svc.NAME + "-" + k for k in ("data", "keys")),
        "Volumes de régie non reconnus.",
    )
    labels = az["Config"]["Labels"]
    base = Path(labels["com.docker.compose.project.working_dir"])
    project = labels["com.docker.compose.project"]
    service = labels["com.docker.compose.service"]
    main = base / "docker-compose.yml"
    overlay = base / "docker-compose.override.yml"
    require(
        base.is_absolute()
        and base.resolve() == base
        and os.access(base, os.W_OK)
        and all(f.is_file() and not f.is_symlink() for f in (main, overlay)),
        "Dossier Compose standard accessible en écriture requis.",
    )
    require(
        labels["com.docker.compose.project.config_files"].split(",")
        in ([str(main)], [str(main), str(overlay)]),
        "Projet Docker personnalisé.",
    )
    raw = overlay.read_bytes()
    paths = check_overlay(base, service, raw)
    mounted = {v["Destination"]: v for v in az["Mounts"]}
    cmd = ["docker", "exec", "-u", "azuracast", cid]
    for dest, (src, sha) in paths.items():
        m = mounted.get(dest)
        if installing:
            require(m is None, "Montage DEEP déjà présent.")
            run(*cmd, "test", "!", "-e", dest)
            continue
        require(not m or (m["Source"] == str(src) and not m["RW"]), "Montage actif différent.")
        require(run(*cmd, "sha256sum", dest).split()[0] == sha, "Composant actif différent.")
    config = f"/var/azuracast/stations/{slug}/config/liquidsoap.liq"
    text = run(*cmd, "cat", config)
    active = "deepdiastema" in text.lower()
    require(
        "rdu_trim_mp3_" not in text
        and (
            (active and text.count(rdu_profile.station_block().strip()) == 1)
            or (not active and "rdu_mp3_gain" not in text)
        ),
        "Bloc personnalisé ou gains manuels. Configuration préservée.",
    )

    def model(*files):
        return json.loads(
            run(*compose(base, project, *files), "config", "--format", "json", cwd=base)
        )

    plain = model(main)
    validate_models(model(main, overlay), plain, service, paths)
    # A recreated container must keep the original persistent data.
    declared = set()
    for volume in plain["services"][service].get("volumes", []):
        target = volume["target"]
        declared.add(target)
        current = mounted.get(target, {})
        source = volume.get("source")
        if volume["type"] == "volume":
            name = plain.get("volumes", {}).get(source, {}).get("name")
            require(name and current.get("Name") == name, "Volume Docker différent.")
        elif volume["type"] == "bind":
            require(source and current.get("Source") == source, "Répertoire Docker différent.")
    require(
        all(v["Destination"] in declared for v in az["Mounts"] if v["RW"]),
        "Montage modifiable non déclaré. Arrêt.",
    )
    image = plain["services"][service]["image"]
    require(
        run("docker", "image", "inspect", "-f", "{{.Id}}", image) == az["Image"],
        "Image AzuraCast différente. Mise à jour implicite refusée.",
    )
    return {
        "base": base,
        "main": main,
        "overlay": overlay,
        "raw": raw,
        "project": project,
        "service": service,
        "cid": cid,
        "uid": ui["Id"],
        "image": az["Image"],
        "slug": slug,
        "station": station,
        "config": config,
        "model": plain,
        "active": active,
    }


def recreate(p, *files):
    cmd = compose(p["base"], p["project"], *files)
    sp.run(
        cmd
        + [
            "up",
            "-d",
            "--no-deps",
            "--no-build",
            "--force-recreate",
            "--pull",
            "never",
            p["service"],
        ],
        cwd=p["base"],
        check=True,
        stdout=sys.stderr,
        timeout=240,
    )


def confirm_recovery(p, *, installing=False):
    for _ in range(60):
        az = svc.inspect_service("azuracast")
        require(az["Id"] != p["cid"] and az["Image"] == p["image"], "Conteneur inattendu.")
        if az["State"]["Running"]:
            cmd = ["docker", "exec", az["Id"]]
            status = sp.run(
                cmd + ["supervisorctl", "status"],
                text=True,
                capture_output=True,
                timeout=10,
                check=False,
            ).stdout
            if any("_backend " in row and "RUNNING" in row for row in status.splitlines()):
                if installing:
                    return az["Id"]
                run(*cmd, "sh", "-ec", 'for f do test ! -e "$f"; done', "sh", *svc.TARGETS)
                text = run(*cmd, "cat", p["config"])
                require(
                    "deepdiastema" not in text.lower() and "rdu_mp3_gain" not in text,
                    "Une référence à DEEP subsiste.",
                )
                return
        time.sleep(2)
    raise ValueError("Reprise AutoDJ non confirmée.")


def remove(p):
    backup = Path(tempfile.mkdtemp(prefix=".deep-retire-", dir=p["base"])) / p["overlay"].name
    require(p["overlay"].read_bytes() == p["raw"], "Fichier Compose modifié.")
    print("Sauvegarde Docker", backup, flush=True)
    p["overlay"].rename(backup)
    try:
        require(backup.read_bytes() == p["raw"], "Conflit de configuration.")
        recreate(p, p["main"])
        confirm_recovery(p)
    except (Exception, KeyboardInterrupt):
        if not os.path.lexists(p["overlay"]):
            os.link(backup, p["overlay"])
            print("Montages restaurés. Tentative de reprise. DEEP peut rester désactivé.")
            recreate(p, p["main"], p["overlay"])
        raise
    print("AutoDJ relancé sans DEEP. Retrait de la régie.", flush=True)
    run("docker", "stop", "--time", "15", p["uid"])
    run("docker", "rm", p["uid"])
    print("DEEP retiré de la station et régie supprimée. Volumes et réglages conservés.")


def uninstall(host, network, switch, dry_run):
    lock_path = svc.STATE / "installation.lock"
    require(
        lock_path.is_file() and not lock_path.is_symlink(),
        "Installation DEEP absente ou compte différent.",
    )
    with lock_path.open("rb") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        p = plan(host, network)
        print("Station", p["slug"], "·", host, "· retrait de DEEP et de la régie.")
        print(
            "Coupure pendant la recréation du service AzuraCast. Sauvegarder la station avant retrait."
        )
        print("Volumes, presets, fichiers de secours et identifiants de régie conservés.")
        if dry_run:
            print("Simulation terminée sans modification.")
            return
        require(
            input("Confirmer le retrait en retapant le nom de la station > ").strip() == p["slug"],
            "Annulé.",
        )
        require(plan(host, network) == p, "État modifié. Relancer le contrôle.")
        switch(host, network, "off", confirmed=True)
        require(
            plan(host, network) == dict(p, active=False), "Montages conservés. Vérifier la station."
        )
        remove(p)
