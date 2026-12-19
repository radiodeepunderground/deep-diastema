# SPDX-License-Identifier: GPL-3.0-only
"""Read-only unless explicitly applying a previously displayed repair plan."""

import hashlib
import http.client
import json
import os
import re
import ssl
import subprocess as sp
import tempfile
import time
from pathlib import Path

NAME = "deep-diastema-016"
TARGETS = ("/usr/lib/ladspa/deepdiastemaserver.so", "/usr/local/bin/rdu-control-016")
STATE = Path.home() / ".local/share" / NAME


def require(ok, message):
    if not ok:
        raise ValueError(message)


def run(*args, data=None, cwd=None):
    return sp.run(
        args, input=data or "", text=True, capture_output=True, check=True, timeout=35, cwd=cwd
    ).stdout.strip()


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verified(path, sha):
    return path.is_file() and not path.is_symlink() and digest(path) == sha


def restore_missing(path, backup, sha, mode=0o555):
    require(
        not os.path.lexists(path) and path.resolve() == path and verified(backup, sha),
        "Fichier existant ou source de secours non conforme.",
    )
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        temp = Path(f.name)
    try:
        temp.write_bytes(backup.read_bytes())
        require(verified(temp, sha), "Copie non conforme.")
        temp.chmod(mode)
        os.link(temp, path)  # Atomic, exclusive, never replace a concurrent edit.
    finally:
        temp.unlink()


def same(a, b):
    return len(a) == len(b) == 35 and all(abs(x - y) < 1e-5 for x, y in zip(a, b))


def gains(text, wrapper):
    custom = text.count(wrapper.strip()) == 1 and text.index(wrapper.strip()) < text.find(
        "radio_enc_mp3_"
    )
    result = []
    for rate, db in [(256, -0.5), (128, -1.6)]:
        start = "radio_enc_mp3_" + str(rate) + " = ffmpeg.encode.audio("
        if text.count(start) != 1:
            result.append("absent")
            continue
        block = text.split(start, 1)[1].split("\n)", 1)[0]
        direct = re.fullmatch(
            r'amplify\(id="rdu_trim_mp3_' + str(rate) + r'", override=null, ([0-9.]+), radio\)',
            block.strip().splitlines()[-1].strip(),
        )
        if 'codec="libmp3lame"' not in block or f'b="{rate}k"' not in block:
            result.append("format inconnu")
        elif custom and block.strip().endswith("\n    radio"):
            result.append("bloc RDU")
        elif (
            direct
            and "def replaces ffmpeg.encode.audio" not in text
            and abs(float(direct[1]) - 10 ** (db / 20)) < 1e-9
        ):
            result.append("direct")
        else:
            result.append("à vérifier")
    return result


def inspect_service(name):
    return json.loads(run("docker", "inspect", "--type", "container", name))[0]


def references(source, base, dest):
    leaf = Path(dest).name
    require(source.is_absolute() and source.resolve() == source, "Chemin de montage inattendu.")
    if source.parent == base / "deep-diastema-018":
        sha = source.name[:64]
        require(
            re.fullmatch("[a-f0-9]{64}", sha) and source.name == sha + "-" + leaf,
            "Nom de binaire invalide.",
        )
        return sha, STATE / "rescue" / source.name
    raise ValueError("Format de montage inconnu.")


def https(host):
    expected = (STATE / "fingerprint").read_text().strip().split("=")[-1].replace(":", "").lower()
    conn = http.client.HTTPSConnection(
        host, 8443, timeout=4, context=ssl._create_unverified_context()
    )
    try:
        conn.connect()
        require(
            hashlib.sha256(conn.sock.getpeercert(binary_form=True)).hexdigest() == expected,
            "Certificat différent.",
        )
        conn.request("GET", "/")
        return conn.getresponse().status == 401
    finally:
        conn.close()


def audit(host, profile, wrapper, labels):
    issues = []
    actions = []

    def report(ok, title):
        print(("OK  " if ok else "À vérifier · ") + title)
        if not ok:
            issues.append(title)

    require(host in run("hostname", "-I").split(), "Adresse absente de cet hôte.")
    url = (STATE / "endpoint").read_text().split()[0]
    require(url == f"https://{host}:8443/", "Régie différente.")
    print("Adresse de la régie DEEP dans votre navigateur ·", url)

    require(
        not os.environ.get("DOCKER_HOST")
        and not os.environ.get("DOCKER_CONTEXT")
        and run("docker", "context", "show") == "default",
        "Contexte Docker local requis.",
    )
    az = inspect_service("azuracast")
    ui = inspect_service(NAME)
    azid, uid = az["Id"], ui["Id"]
    slug = ui["Config"]["Labels"]["rdu.station"]
    require(re.fullmatch("[a-zA-Z0-9_-]{1,36}", slug), "Station inattendue.")
    folder = "/var/azuracast/stations/" + slug + "/config"
    volumes = {v["Destination"]: v for v in ui["Mounts"]}
    station = max(
        (v for v in az["Mounts"] if (folder + "/").startswith(v["Destination"].rstrip("/") + "/")),
        key=lambda v: len(v["Destination"]),
        default=None,
    )
    require(station is not None, "Volume de station absent.")
    expected = station["Source"].rstrip("/") + folder[len(station["Destination"]) :] + "/.deep16"
    require(
        volumes["/station"]["Source"] == expected
        and not volumes["/station"]["RW"]
        and all(
            volumes["/" + k].get("Name") == NAME + "-" + v
            for k, v in [("data", "data"), ("keys", "keys")]
        ),
        "Volumes de la régie différents.",
    )
    print("Station", slug, "·", host)
    metadata = az["Config"]["Labels"]
    base = Path(metadata["com.docker.compose.project.working_dir"])
    service = metadata["com.docker.compose.service"]
    require(base.is_absolute() and base.resolve() == base, "Projet Compose inattendu.")
    mounted = {v["Destination"]: v for v in az["Mounts"]}
    model = json.loads(run("docker", "compose", "config", "--format", "json", cwd=base))
    configured = {v["target"]: v for v in model["services"][service].get("volumes", [])}
    active = az["State"]["Running"]
    report(active, "AzuraCast en fonctionnement")

    def execute(*args, data=None):
        return run("docker", "exec", "-i", "-u", "azuracast", azid, *args, data=data)

    trusted = True
    for dest in TARGETS:
        item = configured.get(dest, {})
        label = Path(dest).name
        if item.get("type") != "bind" or not item.get("read_only"):
            report(False, label + " · montage Compose absent ou modifiable")
            trusted = False
            continue
        src = Path(item["source"])
        sha, backup = references(src, base, dest)
        report(verified(backup, sha), label + " · copie de secours conforme")
        if not verified(src, sha):
            report(False, label + " · fichier absent ou différent")
            trusted = False
            if not os.path.lexists(src) and verified(backup, sha):
                actions.append(("restore", str(src), str(backup), sha))
            continue
        m = mounted.get(dest, {})
        valid = m.get("Source") == str(src) and m.get("RW") is False
        if valid and active:
            try:
                valid = execute("sha256sum", dest).split()[0] == sha
            except (sp.CalledProcessError, IndexError):
                valid = False
        report(valid, label + " · empreinte et montage en lecture seule")
        trusted = trusted and valid
    web = ui["State"]["Running"]
    if not web and ui["State"]["Status"] == "exited" and trusted and active:
        actions.append(("start", uid))
    report(web, "Service de régie en fonctionnement")
    if web:
        try:
            ok = https(host)
        except (OSError, ValueError, http.client.HTTPException):
            ok = False
        report(ok, "HTTPS · certificat connu et accès protégé")
    if active:
        version = execute("liquidsoap", "--version").splitlines()[0]
        report(version.startswith("Liquidsoap 2.4."), version + " · branche testée 2.4")
        config = execute("cat", folder + "/liquidsoap.liq")
        for rate, db, kind in zip((256, 128), ("-0,5", "-1,6"), gains(config, wrapper)):
            report(kind in ("direct", "bloc RDU"), f"MP3 {rate} · {db} dB · {kind}")
            if kind == "direct":
                print("    Gain dans le fichier généré, à contrôler après régénération.")
        if trusted:
            try:
                report(
                    "lazer_pct" in execute("liquidsoap", "-h", "ladspa.deepdiastemaserver"),
                    "Module reconnu par Liquidsoap",
                )
                raw = execute(TARGETS[1], data="get\n").split()
                require(len(raw) == 39 and raw[0] == "ok", "Réponse moteur invalide.")
                live = list(map(float, raw[3:-1]))
                require(len(labels) == len(live) == 35, "Contrôles inattendus.")
                report(
                    live[5] == 0 and live[12] == 1 and abs(live[13] + 2.7) < 1e-5,
                    f"DEEP · bypass {live[5]:g} · limiteur {live[12]:g} · plafond {live[13]:g} dBTP",
                )
                if web:
                    bank = json.loads(
                        run(
                            "docker",
                            "exec",
                            "-u",
                            ui["Config"]["User"],
                            uid,
                            "cat",
                            "/data/bank.json",
                        )
                    )
                    matches = [
                        r["values"]
                        for r in bank
                        if r["name"] == profile["name"] and not r["archived"]
                    ]
                    report(len(matches) == 1, profile["name"] + " dans la banque")
                    if len(matches) == 1:
                        report(
                            same(live, matches[0]),
                            "Correspondance du direct avec le preset enregistré",
                        )
                startup = execute("cat", folder + "/.deep16/startup-016").split()
                require(len(startup) == 36 and startup[0] == "RDU015", "Démarrage illisible.")
                boot = list(map(float, startup[1:]))
                report(
                    raw[-1] == "saved" and same(live, boot),
                    "Correspondance du direct avec le démarrage",
                )
                report(same(live, profile["values"]), "Comparaison des 35 valeurs au profil du kit")
                for i, (x, y, z) in enumerate(zip(live, boot, profile["values"])):
                    if max(x, y, z) - min(x, y, z) > 1e-5:
                        description = {
                            "output_gain_db": "Sortie (dB)",
                            "ceiling_dbtp": "Plafond (dBTP)",
                        }.get(labels[i], labels[i])
                        print(f"    {description} · direct {x:g} / démarrage {y:g} / kit {z:g}")
            except (OSError, ValueError, sp.SubprocessError, KeyError, IndexError, TypeError):
                report(False, "Lecture du moteur, de la banque ou du démarrage incomplète")
    return issues, actions, azid, uid


def apply(actions):
    for action, *args in actions:
        if action == "restore":
            restore_missing(Path(args[0]), Path(args[1]), args[2])
            print("Fichier restauré ·", Path(args[0]).name)
        elif action == "start":
            run("docker", "start", args[0])
            time.sleep(2)
            print("Régie relancée")
        else:
            raise ValueError("Opération inconnue.")


def main(host, mode, token, profile, wrapper, labels):
    try:
        issues, actions, azid, uid = audit(host, profile, wrapper, labels)
        stamp = hashlib.sha256(json.dumps([actions, azid, uid]).encode()).hexdigest()
        if mode == "interactive" and actions:
            for action, *args in actions:
                print(
                    "Proposition ·",
                    "restaurer " + Path(args[0]).name
                    if action == "restore"
                    else "relancer la régie",
                )
            if input("Pour appliquer, retaper l’adresse du serveur > ").strip() != host:
                raise SystemExit("Annulé. Aucun changement.")
            return main(host, "apply", stamp, profile, wrapper, labels)
        if mode == "apply":
            require(token == stamp and actions, "État modifié, relancer le diagnostic.")
            apply(actions)
            print("Contrôle après réparation")
            issues, actions, _, _ = audit(host, profile, wrapper, labels)
        for action, *args in actions:
            print(
                "Réparable ·",
                "restaurer " + Path(args[0]).name if action == "restore" else "relancer la régie",
            )
        if not actions:
            print("Aucune réparation automatique à appliquer.")
        print("Points à examiner", len(issues), "· aucun réglage audio modifié")
        if issues:
            raise SystemExit(2)
    except ValueError as exc:
        raise SystemExit("Arrêt · " + str(exc) if type(exc) == ValueError else "Données invalides.")
    except (OSError, KeyError, IndexError, TypeError, sp.SubprocessError):
        raise SystemExit(
            "Contrôle incomplet. Vérifier Docker, les services et les fichiers de maintenance."
        )
