# SPDX-License-Identifier: GPL-3.0-only
"""Private LAN controller. Only the station socket is shared with the audio container."""

import hashlib
import hmac
import io
import ipaddress
import json
import os
import socket
import ssl
import threading
import time
from http.server import ThreadingHTTPServer
from pathlib import Path

import server as core


def ask(line):
    with socket.socket(socket.AF_UNIX, socket.SOCK_SEQPACKET) as peer:
        peer.settimeout(2)
        peer.connect("/station/control.sock")
        peer.sendall(line.encode("ascii"))
        return peer.recv(8192).decode("ascii")


def remote(line):
    with core.lock:
        raw = ask(line).split()
    if raw == ["stale"]:
        return {"error": "stale"}
    if len(raw) != 39 or raw[0] != "ok" or raw[-1] not in ("saved", "different", "fallback"):
        raise RuntimeError()
    return {
        "startup": raw[-1],
        "version": " ".join(raw[1:3]),
        "values": core.check(list(map(float, raw[3:-1]))),
    }


def monitor():
    while True:
        try:
            packet = ask("meters")
            if packet.startswith('{"frame":'):
                core.latest = (time.monotonic(), packet)
            time.sleep(0.10)
        except (OSError, ValueError):
            core.latest = (0, "{}")
            time.sleep(1)


class Private(ThreadingHTTPServer):
    request_queue_size = 16
    slots = threading.BoundedSemaphore(32)

    def verify_request(self, request, address):
        return ipaddress.ip_address(address[0]) in self.subnet

    def process_request(self, request, address):
        if not self.slots.acquire(False):
            self.shutdown_request(request)
            return
        super().process_request(request, address)

    def process_request_thread(self, request, address):
        try:
            request.settimeout(6)
            with self.context.wrap_socket(request, server_side=True) as tls:
                self.finish_request(tls, address)
        except (OSError, ValueError):
            pass
        finally:
            self.close_request(request)
            self.slots.release()


class Dashboard(core.Handler):
    protocol_version = "HTTP/1.1"

    def origin(self):
        return "https://" + self.server.hostname

    def allowed(self):
        return self.path == "/" and self.headers.get("Host") == self.server.hostname

    def authorized(self):
        if not self.allowed():
            self.reply("{}", 404)
            return False
        header = self.headers.get("Authorization", "")
        digest = hashlib.sha256(header.encode("latin1")).hexdigest()
        if not hmac.compare_digest(digest, self.server.auth):
            self.send_response(401)
            self.send_header("WWW-Authenticate", 'Basic realm="DEEP DIASTEMA"')
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return False
        return True

    def do_GET(self):
        if self.authorized():
            self.reply(self.server.page, kind="text/html; charset=utf-8")

    def do_POST(self):
        try:
            n = int(self.headers.get("Content-Length", 0))
        except ValueError:
            n = -1
        if (
            not 0 < n <= 2048
            or self.headers.get("Transfer-Encoding")
            or len(self.headers.get_all("Content-Length")) != 1
        ):
            self.close_connection = True
            return self.reply("{}", 400)
        stream = self.rfile
        self.rfile = io.BytesIO(stream.read(n))
        try:
            if self.authorized():
                super().do_POST()
        finally:
            self.rfile = stream


def make(bind, port, host, cidr, keys, page):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(keys / "cert.pem", keys / "key.pem")
    digest = (keys / "auth.sha256").read_text().strip()
    if len(digest) != 64:
        raise ValueError("auth")
    http = Private((bind, port), Dashboard)
    http.auth = digest
    http.context = ctx
    http.hostname = host + ":" + str(http.server_port)
    http.subnet = ipaddress.ip_network(cidr, strict=True)
    http.page = page
    return http


def configure(folder, storage):
    core.bank_dir = storage
    core.page = (folder / "index16.html").read_text()
    core.ports, _, core.factory, _ = json.JSONDecoder().raw_decode(
        core.page.split("factory,template]=", 1)[1]
    )[0]
    core.remote = remote
    core.preset_bank.edit(storage, {"bank": "list"}, core.check, core.factory)


if __name__ == "__main__":
    os.umask(0o077)
    configure(Path(__file__).parent, Path("/data"))
    with make(
        "0.0.0.0", 8443, os.environ["DEEP_HOST"], os.environ["DEEP_LAN"], Path("/keys"), core.page
    ) as http:
        threading.Thread(target=monitor, daemon=True).start()
        http.serve_forever()
