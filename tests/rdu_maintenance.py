# SPDX-License-Identifier: GPL-3.0-only
"""Offline recovery, gain checks and repair confirmations."""

import io
import sys
import tempfile
from contextlib import redirect_stdout
from pathlib import Path
from unittest.mock import patch

server = Path(__file__).resolve().parents[1] / "deploy/server"
sys.path.insert(0, str(server))
import maintenance as m


def fails(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError("operation not refused")


wrapper = (server / "gains_rdu.liq").read_text()
plain = ""
direct = ""
for k, gain in ((256, 0.944060876286), (128, 0.831763771103)):
    header = f'radio_enc_mp3_{k} = ffmpeg.encode.audio(\n    %ffmpeg(%audio(codec="libmp3lame", ac=2, ar=44100, b="{k}k")),\n'
    plain += header + "    radio\n)\n"
    direct += header + f'    amplify(id="rdu_trim_mp3_{k}", override=null, {gain}, radio)\n)\n'
assert m.gains(direct, wrapper) == ["direct"] * 2
assert m.gains(wrapper + plain, wrapper) == ["bloc RDU"] * 2
assert m.gains(plain, wrapper) == ["à vérifier"] * 2
assert m.gains(wrapper + direct, wrapper) == ["à vérifier"] * 2
assert m.gains(direct.replace("0.944", "0.844"), wrapper)[0] == "à vérifier"
with tempfile.TemporaryDirectory() as folder:
    base = Path(folder).resolve()
    # The dashboard address remains available even if Docker is offline.
    host = "10.23.42.55"
    url = f"https://{host}:8443/"
    with patch.object(m, "STATE", base), patch.object(m, "run", return_value=host):
        for saved, expected in [(url, True), ("https://10.23.42.56:8443/", False)]:
            (base / "endpoint").write_text(saved + " 10.23.42.0/24")
            with redirect_stdout(io.StringIO()) as output:
                fails(m.audit, host, {}, "", [])
            assert (url in output.getvalue()) == expected
            if not expected:
                assert saved not in output.getvalue()

    src = base / "backup"
    src.write_bytes(b"fake test binary")
    sha = m.digest(src)
    dst = base / "module"
    fails(m.restore_missing, dst, src, "0" * 64)
    assert not dst.exists()
    m.apply([("restore", str(dst), str(src), sha)])
    assert dst.read_bytes() == src.read_bytes()
    fails(m.restore_missing, dst, src, sha)
    link = base / "link"
    link.symlink_to(base / "absent")
    fails(m.restore_missing, link, src, sha)
with (
    patch.object(m, "audit", return_value=([], [("start", "uid")], "az", "uid")),
    patch("builtins.input", return_value="cancel"),
    patch.object(m, "apply") as apply,
):
    try:
        m.main("10.23.42.55", "interactive", "", {}, "x", [])
    except SystemExit as error:
        assert "Annulé" in str(error)
    else:
        raise AssertionError("Expected cancellation")
    apply.assert_not_called()
with (
    patch.object(m, "audit", return_value=([], [("start", "uid")], "az", "uid")),
    patch.object(m, "apply") as apply,
):
    try:
        m.main("host", "apply", "stale", {}, "x", [])
    except SystemExit:
        pass
    else:
        raise AssertionError
    apply.assert_not_called()
print("OK • adresse HTTPS, plans obsolètes, annulation, montages, gains et restauration")
