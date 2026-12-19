# SPDX-License-Identifier: GPL-3.0-only
"""Resolve a single station and its persistent mount. Print only validated deployment fields."""

import ipaddress
import json
import os
import re
import subprocess
import sys


def require(ok, why):
    if not ok:
        raise SystemExit(why)


def run(*a):
    return subprocess.check_output(a, text=True).strip()


def config(ip, net, requested=""):
    address = ipaddress.IPv4Address(ip)
    lan = ipaddress.IPv4Network(net)
    require(
        any(
            lan.subnet_of(ipaddress.IPv4Network(block))
            for block in ["10.0.0.0/8", "192.168.0.0/16", "172.16.0.0/12"]
        )
        and address in lan
        and lan.prefixlen >= 24,
        "Réseau privé /24 ou plus restreint requis.",
    )
    require(ip in run("hostname", "-I").split(), "Adresse absente de ce serveur.")
    require(os.uname().machine in ["x86_64", "aarch64"], "Architecture non prise en charge.")
    records = json.loads(run("docker", "inspect", "--type", "container", "azuracast"))
    c = records[0]
    cid = c["Id"]
    require(c["State"]["Running"] and c["Name"] == "/azuracast", "Conteneur AzuraCast inactif.")

    def az(*a):
        return run("docker", "exec", "-u", "azuracast", cid, *a)

    uid, gid = az("id", "-u"), az("id", "-g")
    require(uid.isdigit() and int(uid) > 0 and gid.isdigit(), "Utilisateur AzuraCast requis.")
    require(
        az("liquidsoap", "--version").startswith("Liquidsoap 2.4."),
        "Liquidsoap 2.4.x requis pour cette version.",
    )
    stations = az(
        "sh",
        "-c",
        'for f in /var/azuracast/stations/*/config/liquidsoap.liq; do if test -f "$f"; then basename "$(dirname "$(dirname "$f")")"; fi; done',
    ).splitlines()
    require(len(stations) == 1, "Cette édition exige une seule station Liquidsoap active.")
    slug = stations[0]
    require(
        re.fullmatch("[a-zA-Z0-9_-]{1,36}", slug) and (not requested or requested == slug),
        "Station inattendue.",
    )
    path = "/var/azuracast/stations/" + slug + "/config"
    require(az("realpath", path) == path, "Chemin de station inattendu.")
    mounts = [
        m
        for m in c["Mounts"]
        if m.get("RW")
        and m["Type"] in ("bind", "volume")
        and (path + "/").startswith(m["Destination"].rstrip("/") + "/")
    ]
    require(mounts, "Volume persistant de station introuvable.")
    m = max(mounts, key=lambda x: len(x["Destination"]))
    src = m["Source"].rstrip("/") + path[len(m["Destination"]) :] + "/.deep16"
    require(
        src.startswith("/") and not any(ch in src for ch in ",\n\r:"),
        "Chemin du volume incompatible.",
    )
    return [cid, c["Image"], slug, uid, gid, src]


if __name__ == "__main__":
    print(*config(*sys.argv[1:]), sep="\n")
