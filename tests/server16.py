# SPDX-License-Identifier: GPL-3.0-only
import base64
import hashlib
import http.client as http_client
import json
import os
import ssl
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(root / "deploy/server"), str(root / "deploy/web")]
import app

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    subprocess.run(
        [
            "openssl",
            "req",
            "-x509",
            "-newkey",
            "rsa:2048",
            "-nodes",
            "-days",
            "1",
            "-subj",
            "/CN=localhost",
            "-addext",
            "subjectAltName=IP:127.0.0.1",
            "-keyout",
            str(path / "key.pem"),
            "-out",
            str(path / "cert.pem"),
        ],
        check=True,
        stderr=subprocess.DEVNULL,
    )
    auth = "Basic " + base64.b64encode(b"rdu:test-local-only").decode()
    (path / "auth.sha256").write_text(hashlib.sha256(auth.encode()).hexdigest())
    app.configure(root / "deploy/server", path / "data")
    context = ssl.create_default_context(cafile=str(path / "cert.pem"))
    env = dict(os.environ, RDU_DIASTEMA_TEST_DIR=tmp)
    with subprocess.Popen(
        ["build/web_live16", "stdin"],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=True,
        env=env,
    ) as dsp:

        def ask(line):
            dsp.stdin.write(line + "\n")
            dsp.stdin.flush()
            return dsp.stdout.readline()

        app.ask = ask

        def cycle(first):
            with app.make("127.0.0.1", 0, "127.0.0.1", "127.0.0.0/8", path, app.core.page) as http:
                assert not http.verify_request(None, ("192.168.2.1", 1000))
                t = threading.Thread(target=http.serve_forever, daemon=True)
                t.start()

                def call(data=None, expected=200, **kwargs):
                    c = http_client.HTTPSConnection(
                        "127.0.0.1", http.server_port, context=context, timeout=4
                    )
                    headers = {
                        "Content-Type": "application/json",
                        "Authorization": auth,
                        "Origin": "https://" + http.hostname,
                    }
                    headers.update(kwargs)
                    c.request(
                        "GET" if data is None else "POST",
                        "/",
                        None if data is None else json.dumps(data),
                        headers,
                    )
                    resp = c.getresponse()
                    raw = resp.read()
                    c.close()
                    assert resp.status == expected, (resp.status, expected)
                    if expected == 200:
                        return raw if data is None else json.loads(raw)

                try:
                    call(expected=401, Authorization="")
                    call({}, 401, Authorization="Basic bogus")
                    call({}, 403, Origin="https://invalid.local")
                    call({}, 404, Host="invalid.local")
                    page = call()
                    assert (
                        b"Server Edition 0.19" in page
                        and b"ladspa.deepdiastemaserver(" in page
                        and b"ladspa.deepdiastema(" not in page
                    )
                    state = call({})
                    if first:
                        val = state["values"]
                        val[34] = 100
                        result = call({"version": state["version"], "values": val})
                        assert result["values"][34] == 100
                        assert call({"pin": result["version"]})["startup"] == "saved"
                        items = call({"bank": "list"})
                        call(
                            {
                                "bank": "save",
                                "revision": items["revision"],
                                "name": "RDU test",
                                "values": val,
                            }
                        )
                        app.core.latest = (app.time.monotonic(), ask("meters"))
                        assert len(call({"meters": True})["fft"]) == 96
                    else:
                        assert state["startup"] == "saved" and state["values"][34] == 100
                        assert call({"bank": "list"})["items"][0]["name"] == "RDU test"
                finally:
                    http.shutdown()
                    t.join()

        try:
            cycle(True)
            cycle(False)
        finally:
            dsp.stdin.close()
print("HTTPS, auth, LAN, origin, control, metering, recall and bank OK (local DSP via pipes)")
