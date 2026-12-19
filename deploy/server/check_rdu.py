# SPDX-License-Identifier: GPL-3.0-only
"""Read-only preflight for a fresh station. Do not print the station file."""

import re
import subprocess
import sys
from pathlib import Path


def proposed(text, block):
    if not block.strip():
        raise ValueError("Profil RDU absent.")
    if re.search(r"(?m)^\s*radio\s*=\s*(?:normalize|compress\.exponential)\s*\(", text):
        raise ValueError(
            "AutoDJ → Méthode de post-traitement audio → Aucun post-traitement. Vérifier tout traitement personnalisé."
        )
    if re.search(
        r"(?im)^[^#\n]*(?:stereo_?tool|master_?me|deepdiastema|rdu_mp3_gain|rdu_trim_mp3_)", text
    ):
        raise ValueError("Traitement déjà présent. Aucune superposition automatique.")
    if "# startcustomconfig(custom_config)" in text:
        raise ValueError("Champ avant encodage déjà occupé. Configuration préservée.")
    for rate in ("256", "128"):
        pattern = (
            rf"(?m)^radio_enc_mp3_{rate}\s*=\s*ffmpeg\.encode\.audio\(\s*"
            rf'%ffmpeg\(%audio\(codec="libmp3lame"[^\n]*\bb="{rate}k"\)\),\s*radio\s*\)'
        )
        if len(re.findall(pattern, text)) != 1:
            raise ValueError(
                "AutoDJ → Partager les encodeurs entre les flux. Vérifier les sorties MP3 256 et 128 kbit/s."
            )
    at = re.search(r"(?m)^radio_enc_\w+\s*=\s*ffmpeg\.encode\.audio", text).start()
    return text[:at] + block + text[at:]


if __name__ == "__main__":
    try:
        candidate = proposed(Path(sys.argv[1]).read_text(), sys.stdin.read())
    except ValueError as exc:
        raise SystemExit(str(exc))
    result = subprocess.run(
        ["liquidsoap", "--check", "-"],
        input=candidate,
        check=False,
        text=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        timeout=60,
    )
    if result.returncode:
        raise SystemExit("Configuration non compatible. Aucun changement de station.")
