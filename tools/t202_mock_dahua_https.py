#!/usr/bin/env python3
"""Synthetic Dahua RPC2 HTTPS server for T-202 CLI tests. LOOPBACK ONLY.

Implements the owner-reported contract (docs/T202_RPC2_LOGIN_CONTRACT.md)
with fixture values. It is NOT a model of any real firmware. It records only
method names and a password-leak flag; it never prints request bodies.

  t202_mock_dahua_https.py --scenario NAME --port-file F --log F
                           [--cert PEM --key PEM | --plain]
"""
import argparse
import hashlib
import json
import os
import ssl
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

USER = "lab_account"
PASSWORD = "fixture-only-password"
REALM = "Test Realm 001"
RANDOM = "123456789"
SESSION = 123
CHALLENGE_CODE = 268632079
WRONG_PASSWORD_CODE = 268632081   # arbitrary fixture label, meaning unverified
NO_METHOD_CODE = 268894210        # arbitrary fixture label, meaning unverified


def md5_upper(text):
    return hashlib.md5(text.encode()).hexdigest().upper()


EXPECTED_H2 = md5_upper(f"{USER}:{RANDOM}:{md5_upper(f'{USER}:{REALM}:{PASSWORD}')}")
USERS2 = [{"Name": "admin", "Group": "admin"}, {"Name": "viewer", "Group": "user"}]


class State:
    def __init__(self, scenario, log_path):
        self.scenario = scenario
        self.log_path = log_path
        self.lock = threading.Lock()
        self.events = []
        self.password_leaks = 0
        self.redirected = False

    def record(self, event):
        with self.lock:
            self.events.append(event)
            with open(self.log_path, "w", encoding="ascii") as fh:
                json.dump({"events": self.events,
                           "password_leaks": self.password_leaks}, fh)


def make_handler(state):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *args):  # never echo requests
            pass

        def reply(self, code, body, extra=None, declared=None):
            data = body if isinstance(body, bytes) else json.dumps(body).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length",
                             str(declared if declared is not None else len(data)))
            self.send_header("Connection", "close")
            for k, v in (extra or {}).items():
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(data)
            self.wfile.flush()

        def challenge(self):
            return {"id": 1, "result": False, "error": {"code": CHALLENGE_CODE},
                    "params": {"encryption": "Default", "realm": REALM,
                               "random": RANDOM}, "session": SESSION}

        def do_GET(self):
            state.record({"get": self.path})
            if state.scenario == "redirect" and self.path == "/redirected":
                self.reply(200, self.challenge())
            else:
                self.reply(405, {"id": 0, "result": False})

        def do_POST(self):
            length = int(self.headers.get("Content-Length", "0"))
            raw = self.rfile.read(min(length, 4096))
            if PASSWORD.encode() in raw:
                state.password_leaks += 1
            try:
                req = json.loads(raw)
                method, rid = req.get("method"), req.get("id")
            except (ValueError, AttributeError):
                state.record({"post": self.path, "method": "unparseable"})
                self.reply(400, {"id": 0, "result": False})
                return
            state.record({"post": self.path, "method": method, "id": rid})
            sc = state.scenario
            if rid == 1:
                if sc == "timeout":
                    time.sleep(7)
                    return
                if sc == "http401":
                    self.reply(401, {"id": 1, "result": False})
                    return
                if sc == "redirect" and not state.redirected:
                    state.redirected = True
                    self.reply(302, {"id": 1, "result": False},
                               {"Location": "/redirected"})
                    return
                self.reply(200, self.challenge())
            elif rid == 2:
                ok = (req["params"].get("password") == EXPECTED_H2 and
                      req.get("session") == SESSION)
                if ok:
                    self.reply(200, {"id": 2, "result": True, "session": SESSION})
                else:
                    self.reply(200, {"id": 2, "result": False,
                                     "error": {"code": WRONG_PASSWORD_CODE}})
            elif rid == 3:
                if sc == "oversized":
                    users = [{"Name": f"u{i:03d}", "Memo": "x" * 200} for i in range(90)]
                    self.reply(200, {"id": 3, "result": True, "params": {"users": users}})
                elif sc == "drop":
                    self.reply(200, b'{"id":3,"result":true,"params":{"users":[',
                               declared=1000)
                    self.connection.shutdown(2)
                elif sc == "unsupported":
                    self.reply(200, {"id": 3, "result": False,
                                     "error": {"code": NO_METHOD_CODE,
                                               "message": "Method not found"}})
                elif sc == "empty":
                    self.reply(200, {"id": 3, "result": True, "params": {"users": []}})
                elif sc == "duplicate":
                    self.reply(200, {"id": 3, "result": True, "params": {
                        "users": [{"Name": "viewer"}, {"Name": "VIEWER"}]}})
                elif sc == "badjson":
                    self.reply(200, b'{"id":3,"result":true,"params":{"users":[{"Name":"a",}]}}')
                else:
                    self.reply(200, {"id": 3, "result": True,
                                     "params": {"users": USERS2}})
            elif rid == 4:
                self.reply(200, {"id": 4, "result": True})
            else:
                self.reply(200, {"id": rid, "result": False})

    return Handler


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--scenario", required=True)
    ap.add_argument("--port-file", required=True)
    ap.add_argument("--log", required=True)
    ap.add_argument("--cert")
    ap.add_argument("--key")
    ap.add_argument("--plain", action="store_true")
    a = ap.parse_args()
    state = State(a.scenario, a.log)
    state.record({"start": a.scenario})
    server = ThreadingHTTPServer(("127.0.0.1", 0), make_handler(state))
    server.daemon_threads = True
    if not a.plain:
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.minimum_version = ssl.TLSVersion.TLSv1_2
        ctx.load_cert_chain(a.cert, a.key)
        server.socket = ctx.wrap_socket(server.socket, server_side=True)
    tmp = a.port_file + ".tmp"
    with open(tmp, "w", encoding="ascii") as fh:
        fh.write(str(server.server_address[1]))
    os.replace(tmp, a.port_file)
    sys.stderr = open(os.devnull, "w", encoding="ascii")  # no handshake tracebacks
    server.serve_forever(poll_interval=0.1)


if __name__ == "__main__":
    main()
