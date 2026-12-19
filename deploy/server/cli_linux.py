# SPDX-License-Identifier: GPL-3.0-only
"""Local Linux entry point for installation and station maintenance."""

import argparse
import ipaddress
import json
import os
import shutil
import subprocess as sp
import sys
import tempfile
from pathlib import Path
from urllib.parse import urlsplit

import discover
import maintenance as service
import rdu_profile as profile

HERE = Path(__file__).resolve().parent
PRIVATE = tuple(map(ipaddress.ip_network, ["10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"]))


def target(value, addresses, endpoint):
    if not value and endpoint.is_file():
        url, cidr = endpoint.read_text().split()
        addr = urlsplit(url).hostname
        network = ipaddress.IPv4Network(cidr)
        if not addr or ipaddress.IPv4Address(addr) not in network:
            raise ValueError("Adresse de régie incohérente.")
        value = f"{addr}/{network.prefixlen}"
    if not value:
        candidates = []
        for ip in addresses:
            addr = ipaddress.ip_address(ip.split("%")[0])
            if any(addr in net for net in PRIVATE):
                candidates.append(ip)
        if len(candidates) != 1:
            raise ValueError("Préciser l’adresse privée locale avec --ip ADRESSE/24.")
        value = candidates[0]
    lan = ipaddress.IPv4Interface(value if "/" in value else value + "/24")
    if (
        str(lan.ip) not in addresses
        or not 24 <= lan.network.prefixlen <= 30
        or not any(lan.network.subnet_of(n) for n in PRIVATE)
        or lan.ip in (lan.network.network_address, lan.network.broadcast_address)
    ):
        raise ValueError("Adresse locale privée requise, masque /24 à /30.")
    return str(lan.ip), str(lan.network)


def local_host(value):
    if sys.platform != "linux":
        raise ValueError("Exécuter cette commande directement sur Linux.")
    addresses = service.run("hostname", "-I").split()
    endpoint = service.STATE / "endpoint"
    if not value and not endpoint.exists() and len(addresses) > 1 and sys.stdin.isatty():
        value = input("Adresse privée locale, par exemple IPv4/24 > ").strip()
    host, network = target(value, addresses, endpoint)
    if os.environ.get("DOCKER_HOST") or os.environ.get("DOCKER_CONTEXT"):
        raise ValueError("Utiliser le contexte Docker local par défaut sans redirection.")
    if service.run("docker", "context", "show") != "default":
        raise ValueError("Contexte Docker local par défaut requis.")
    return host, network


def install(host, network):
    names = service.run("docker", "ps", "-a", "--format", "{{.Names}}").splitlines()
    if service.NAME in names or (service.STATE / "endpoint").exists():
        raise ValueError("DEEP déjà présent. Utiliser bash deep.sh check ou repair.")
    if globals().get("BUNDLE_ROOT") != HERE.parents[1]:
        raise ValueError("Lancer l’installeur autonome deep.sh.")
    for tool in ("flock", "openssl", "curl", "sha256sum", "bash"):
        if not shutil.which(tool):
            raise ValueError("Commande requise absente · " + tool)
    service.run("docker", "compose", "version")
    _, _, slug, *_ = discover.config(host, network)
    print(f"Station {slug} · {host} · régie HTTPS 8443 accessible depuis {network}")
    print(profile.AUTO)
    print("La recréation du service AzuraCast interrompra tous ses flux.")
    print("Sauvegardez la station et les fichiers Compose avant de confirmer.")
    if input("Pour installer, retaper l’adresse IP locale > ").strip() != host:
        raise ValueError("Installation annulée.")
    # The self-extracting bundle contains only public kit files. The installer
    # requires a dedicated, persistent work tree for its Docker build context.
    home = Path.home() / "deep-diastema"
    home.mkdir(mode=0o700, exist_ok=True)
    info = home.lstat()
    if home.is_symlink() or info.st_uid != os.geteuid() or info.st_mode & 0o077:
        raise ValueError("Un dossier ~/deep-diastema privé appartenant au compte est requis.")
    folder = Path(tempfile.mkdtemp(prefix="maintenance-", dir=home))
    shutil.copytree(HERE.parents[1], folder / "kit")
    sp.run(
        ["bash", "deploy/server/install.sh", host, network, slug], cwd=folder / "kit", check=True
    )
    print("DEEP activé. Lancez bash deep.sh check depuis le dossier du script.")


def switch(host, network, action, *, confirmed=False):
    cid, _, slug, *_ = discover.config(host, network)
    ui = service.inspect_service(service.NAME)
    if ui["Config"]["Labels"].get("rdu.station") != slug:
        raise ValueError("Régie incompatible.")
    cmd = ["docker", "exec", "-i", "-u", "azuracast", cid]
    block = profile.station_block()
    if action == "on":
        current = service.run(*cmd, "cat", f"/var/azuracast/stations/{slug}/config/liquidsoap.liq")
        if block.strip() not in current and (
            "# startcustomconfig(custom_config)" in current or "deepdiastema" in current.lower()
        ):
            raise ValueError("Champ déjà occupé. Configuration préservée.")
        if "lazer_pct" not in service.run(*cmd, "liquidsoap", "-h", "ladspa.deepdiastemaserver"):
            raise ValueError("Module DEEP absent.")
    print(
        "Station",
        slug,
        "·",
        host,
        "·",
        "activer DEEP" if action == "on" else "retirer le bloc DEEP",
    )
    print(
        profile.AUTO
        if action == "on"
        else "Restauration des options AutoDJ sauvegardées et brève interruption."
    )
    if not confirmed and input("Pour confirmer, retaper l’adresse IP locale > ").strip() != host:
        raise ValueError("Annulé.")
    php = (HERE / "switch_rdu.php").read_text()
    result = sp.run(
        cmd + ["php", "-r", php.split("<?php", 1)[1]],
        input=json.dumps([action, slug, block]),
        check=False,
        text=True,
        capture_output=True,
    )
    for line in (result.stdout + result.stderr).splitlines():
        if line.startswith("DEEP · "):
            print(line)
    if result.returncode:
        raise ValueError("Bascule non validée. Vérifier la station.")
    if action == "on":
        live = service.run(*cmd, service.TARGETS[1], data="get\n").split()
        if len(live) != 39 or live[0] != "ok" or float(live[8]) != 0:
            raise ValueError("Moteur non confirmé. Vérifier la station.")
        print("DEEP actif. Contrôler les réglages avec bash deep.sh check.")


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog="bash deep.sh", description="DEEP ΔΙΑΣΤΗΜΑ · RDU Signature Deep Punch"
    )
    parser.add_argument(
        "action",
        choices=["install", "on", "off", "check", "repair", "config", "uninstall", "purge"],
        help="installer, activer, désactiver, vérifier, réparer, afficher le bloc, désinstaller ou purger DEEP",
    )
    parser.add_argument(
        "--ip", help="IPv4 privée de ce serveur, avec masque facultatif (par défaut /24)"
    )
    parser.add_argument("--dry-run", action="store_true", help="simuler la désinstallation")
    args = parser.parse_args(argv)
    if args.dry_run and args.action not in ("uninstall", "purge"):
        parser.error("--dry-run est réservé à uninstall et purge")
    if args.action == "config":
        print(profile.SETUP, profile.ACTIVATE, sep="\n", file=sys.stderr)
        print(profile.station_block(), end="")
        return
    host, network = local_host(args.ip)
    if args.action in ("uninstall", "purge"):
        if args.action == "purge":
            from purge import purge as remove
        else:
            from uninstall import uninstall as remove
        try:
            return remove(host, network, switch, args.dry_run)
        except (KeyError, TypeError, json.JSONDecodeError):
            raise ValueError(
                "Installation non standard. Vérifier Docker et la configuration DEEP."
            ) from None
    if args.action in ("on", "off"):
        return switch(host, network, args.action)
    if args.action == "install":
        return install(host, network)
    ports = json.JSONDecoder().raw_decode(
        (HERE / "index16.html").read_text().split("factory,template]=", 1)[1]
    )[0][0]
    params = (
        json.loads(profile.bank())[0],
        (HERE / "gains_rdu.liq").read_text(),
        [p[0] for p in ports],
    )
    print("Diagnostic local ·", host)
    service.main(host, "interactive" if args.action == "repair" else "check", "", *params)


if __name__ == "__main__":
    os.umask(0o077)
    try:
        main()
    except (EOFError, KeyboardInterrupt):
        raise SystemExit("Interrompu.")
    except (OSError, ValueError, IndexError, sp.SubprocessError) as error:
        raise SystemExit("Arrêt · " + str(error))
