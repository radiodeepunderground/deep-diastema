# SPDX-License-Identifier: GPL-3.0-only
"""Station preset bank shared by the dashboard sessions."""

import fcntl
import hashlib
import json
import os
import tempfile
import unicodedata
from pathlib import Path


class Conflict(Exception):
    pass


def edit(directory, request, check, factory):
    directory = Path(directory)
    directory.mkdir(mode=0o700, parents=True, exist_ok=True)
    file = directory / "bank.json"

    def title(s):
        if not isinstance(s, str):
            raise ValueError("Invalid preset name")  # noqa: TRY004 - invalid bank data is a value error
        s = unicodedata.normalize("NFC", s.strip())
        if not 1 <= len(s) <= 50 or any(unicodedata.category(c).startswith("C") for c in s):
            raise ValueError()
        if s.casefold() in {n.casefold() for n in factory}:
            raise ValueError()
        return s

    def validate(items):
        if not isinstance(items, list) or len(items) > 500:
            raise ValueError()
        names = set()
        for row in items:
            if not isinstance(row, dict) or set(row) != {"name", "values", "archived"}:
                raise ValueError()
            key = title(row["name"]).casefold()
            if key in names or type(row["archived"]) != bool or check(row["values"])[5] != 0:
                raise ValueError()
            names.add(key)

    def write(path, data):
        fd, tmp = tempfile.mkstemp(dir=directory)
        try:
            with os.fdopen(fd, "wb") as f:
                f.write(data)
                f.flush()
                os.fsync(f.fileno())
            os.replace(tmp, path)
        finally:
            if os.path.exists(tmp):
                os.unlink(tmp)

    with (directory / "bank.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        raw = file.read_bytes() if file.exists() else b"[]"
        rows = json.loads(raw)
        validate(rows)
        action = request["bank"]
        if action != "list":
            if request.get("revision") != hashlib.sha256(raw).hexdigest():
                raise Conflict()
            if action == "save":
                rows.append(
                    {
                        "name": title(request.get("name")),
                        "values": check(request.get("values")),
                        "archived": False,
                    }
                )
            else:
                row = next((x for x in rows if x["name"] == request.get("name")), None)
                if row is None:
                    raise ValueError()
                if action == "rename":
                    row["name"] = title(request.get("newName"))
                elif action in ("archive", "restore"):
                    row["archived"] = action == "archive"
                else:
                    raise ValueError()
            validate(rows)
            if file.exists():
                write(directory / "bank.previous.json", raw)
            raw = json.dumps(rows, ensure_ascii=False, indent=2, allow_nan=False).encode()
            write(file, raw)
        return {"revision": hashlib.sha256(raw).hexdigest(), "items": rows}
