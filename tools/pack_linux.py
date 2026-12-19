# SPDX-License-Identifier: GPL-3.0-only
"""Build a single, self-contained Bash file, without publishing any files."""

import base64
import hashlib
import io
import zipfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]


def package_files():
    files = [
        "deploy/server/" + item
        for item in (
            "install.sh",
            "cli_linux.py",
            "uninstall.py",
            "purge.py",
            "maintenance.py",
            "persist18.py",
            "discover.py",
            "app.py",
            "index16.html",
            "Dockerfile",
            "fresh.liq",
            "probe.sh",
            "rdu_profile.py",
            "gains_rdu.liq",
            "switch_rdu.php",
        )
    ]
    files += ["LICENSE", "deploy/web/server.py", "deploy/web/preset_bank.py"]
    files += [
        "dsp_core/" + name + ".hpp"
        for name in (
            "spatial",
            "dynamics",
            "lazer",
            "presence",
            "restore",
            "bridge",
            "analyzer",
            "meters",
        )
    ]
    files += [
        "plugins/ladspa/" + name
        for name in (
            "controller.cpp",
            "plugin.cpp",
            "watch.cpp",
            "live.hpp",
            "startup.hpp",
            "processor.hpp",
            "telemetry.hpp",
        )
    ]
    files += [
        "tests/" + name + ".cpp"
        for name in ("web_live", "web_startup", "web_meters", "ladspa", "transitions")
    ]
    return files


header = """#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
set -eu
umask 077
command -v python3 >/dev/null || { echo "Python 3.8 ou supérieur requis." >&2; exit 1; }
exec python3 -I -B -c '
import base64,hashlib,io,pathlib,runpy,sys,tempfile,zipfile
if sys.version_info<(3,8):sys.exit("Python 3.8 ou supérieur requis.")
raw=pathlib.Path(sys.argv.pop(1)).read_bytes().split(b"\\n#DEEP_PAYLOAD\\n",1)
if len(raw)!=2:sys.exit("Archive DEEP incomplète.")
data=base64.b64decode(b"".join(line[1:] for line in raw[1].splitlines()))
if hashlib.sha256(data).hexdigest()!="@SHA@":sys.exit("Archive DEEP altérée.")
with tempfile.TemporaryDirectory(prefix="deep-") as directory:
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        archive.extractall(directory)
    source=pathlib.Path(directory)/"deploy/server"
    sys.path.insert(0,str(source))
    runpy.run_path(str(source/"cli_linux.py"),init_globals={"BUNDLE_ROOT":source.parents[1].resolve()},run_name="__main__")
' "$0" "$@"
#DEEP_PAYLOAD
"""


def build():
    buf = io.BytesIO()
    files = package_files()
    with zipfile.ZipFile(buf, "w") as archive:
        for name in sorted(files):
            path = root / name
            if not path.is_file() or path.resolve() != path:
                raise ValueError(name)
            archive.writestr(
                zipfile.ZipInfo(name), path.read_bytes(), compress_type=zipfile.ZIP_STORED
            )
    data = buf.getvalue()
    content = header.replace("@SHA@", hashlib.sha256(data).hexdigest())
    payload = base64.b64encode(data).decode("ascii")
    content += "".join("#" + payload[i : i + 112] + "\n" for i in range(0, len(payload), 112))
    script = root / "build" / "deep.sh"
    script.parent.mkdir(exist_ok=True)
    script.write_bytes(content.encode())
    script.chmod(0o755)
    digest = hashlib.sha256(script.read_bytes()).hexdigest()
    script.with_suffix(".sh.sha256").write_text(f"{digest}  {script.name}\n", encoding="ascii")
    print(digest, script.name)


if __name__ == "__main__":
    build()
