# SPDX-License-Identifier: GPL-3.0-only
"""One RDU profile for the station field, web bank and first boot."""

import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
NAME = "RDU Signature Deep Punch"
VALUES = [
    116,
    105,
    2,
    -6.1,
    1,
    0,
    0.4,
    0.3,
    0.7,
    45,
    60,
    38,
    1,
    -2.7,
    3,
    0.7,
    0,
    -18,
    1.5,
    32,
    160,
    0,
    0,
    48,
    0,
    6,
    -14,
    32,
    62,
    0,
    -1.5,
    40,
    50,
    50,
    0,
]

AUTO = (
    "DEEP enregistrera les options AutoDJ actuelles, sélectionnera « Aucun post-traitement », "
    "activera « Partager les encodeurs entre les flux » et ajoutera le bloc DEEP. "
    "Cela remplace le traitement intégré et relance brièvement l’AutoDJ."
)
SETUP = (
    "AzuraCast → Modifier le profil → AutoDJ → Méthode de post-traitement audio → Aucun post-traitement. "
    "Activer « Partager les encodeurs entre les flux », puis Sauvegarder."
)
ACTIVATE = (
    "Diffusion → Modifier la configuration de Liquidsoap. Coller une seule fois dans la zone vide "
    "après radio = azuracast.handle_jingle_mode(radio) et avant le premier radio_enc_ "
    "(champ custom_config). Si elle est occupée ou absente, arrêter et vérifier la configuration. "
    "Sauvegarder puis redémarrer l’AutoDJ pendant la fenêtre prévue."
)


def station_block():
    text = (HERE / "index16.html").read_text(encoding="utf-8")
    ports = json.JSONDecoder().raw_decode(text.split("factory,template]=", 1)[1])[0][0]
    if len(ports) != len(VALUES) or ports[13][0] != "ceiling_dbtp":
        raise ValueError("Version du moteur incompatible.")
    params = {}
    for (name, lo, hi), value in zip(ports, VALUES):
        if not lo <= value <= hi:
            raise ValueError(name)
        params[name] = (
            ("true" if value else "false")
            if hi == 1
            else (str(int(value)) if name == "bass_mono_hz" else str(float(value)))
        )
    template = (HERE / "fresh.liq").read_text(encoding="utf-8")

    def setting(m):
        key = m.group(1)
        return "  " + key + "=" + params.pop(key) + ","

    body = re.sub(
        r"^  (\w+)=[^,]+,$", setting, template[template.index("%ifdef") :], flags=re.MULTILINE
    )
    if params or not body.rstrip().endswith("%endif"):
        raise ValueError("Bloc Liquidsoap incomplet.")
    gains = (HERE / "gains_rdu.liq").read_text(encoding="utf-8")
    return (
        "# DEEP DIASTEMA · "
        + NAME
        + "\n"
        + body.rstrip()[: -len("%endif")]
        + "\n"
        + gains
        + "%endif\n"
    )


def bank():
    return json.dumps([{"name": NAME, "values": VALUES, "archived": False}], indent=2) + "\n"


def seed():
    return "ok 0 0 " + " ".join(map(str, VALUES)) + "\n"


if __name__ == "__main__":
    sys.stdout.write({"field": station_block, "bank": bank, "seed": seed}[sys.argv[1]]())
