# SPDX-License-Identifier: GPL-3.0-only
"""Validation and HTTP handlers shared with the station dashboard."""

import json
import math
import re
import subprocess
import threading
import time
from http.server import BaseHTTPRequestHandler

import preset_bank

lock = threading.Lock()
latest = (0, "{}")
ports = []
factory = {}
bank_dir = None
page = ""


def check(v):
    if not isinstance(v, list) or len(v) != 35:
        raise ValueError()
    for i, (x, (_, lo, hi)) in enumerate(zip(v, ports)):
        if type(x) not in (int, float) or not lo <= x <= hi or not math.isfinite(x):
            raise ValueError()
        if hi == 1 and x not in (0, 1):
            raise ValueError()
        if i == 1 and x != 0 and (x < 80 or x != int(x)):
            raise ValueError()
        if i == 14 and x * 2 != int(x * 2):
            raise ValueError()
    return v


def command(data):
    if isinstance(data, dict) and set(data) == {"pin"}:
        if not isinstance(data["pin"], str) or not re.fullmatch(
            "[0-9]{1,20} [0-9]{1,10}", data["pin"]
        ):
            raise ValueError()
        return "pin " + data["pin"]
    if data == {}:
        return "get"
    if not isinstance(data, dict) or set(data) != {"version", "values"}:
        raise ValueError()
    version = data["version"]
    if not isinstance(version, str) or not re.fullmatch("[0-9]{1,20} [0-9]{1,10}", version):
        raise ValueError()
    return "set " + version + " " + " ".join(str(x) for x in check(data["values"]))


def remote(line):
    raise RuntimeError("Audio controller is not configured")


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def reply(self, data, code=200, kind="application/json"):
        raw = data.encode()
        self.send_response(code)
        for k, v in {
            "Cache-Control": "no-store",
            "Content-Type": kind,
            "Content-Length": str(len(raw)),
            "Referrer-Policy": "no-referrer",
            "X-Content-Type-Options": "nosniff",
            "Content-Security-Policy": "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'",
        }.items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(raw)

    def origin(self):
        raise NotImplementedError()

    def allowed(self):
        raise NotImplementedError()

    def do_POST(self):
        if (
            not self.allowed()
            or self.headers.get("Origin") != self.origin()
            or self.headers.get("Content-Type") != "application/json"
        ):
            return self.reply("{}", 403)
        try:
            n = int(self.headers.get("Content-Length", 0))
            if not 0 < n <= 2048:
                raise ValueError()
            data = json.loads(self.rfile.read(n))
            if isinstance(data, dict) and "bank" in data:
                try:
                    result = preset_bank.edit(bank_dir, data, check, factory)
                except preset_bank.Conflict:
                    return self.reply("{}", 409)
                except OSError:
                    return self.reply("{}", 503)
                return self.reply(json.dumps(result))
            if data == {"meters": True}:
                stamp, packet = latest
                return self.reply(packet if time.monotonic() - stamp < 1.5 else "{}")
            query = command(data)
        except (ValueError, TypeError, RecursionError):
            return self.reply("{}", 400)
        try:
            result = remote(query)
        except (OSError, ValueError, RuntimeError, subprocess.SubprocessError):
            return self.reply("{}", 503)
        self.reply(json.dumps(result), 409 if "error" in result else 200)
