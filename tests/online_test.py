#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (C) 2026 Brian Croner / Brians Software
"""Small local web, IMAP and SMTP servers, then the program named on the command line."""
import base64, http.server, os, re, socketserver, ssl, subprocess, sys, tempfile, threading, time

tmp = tempfile.mkdtemp()
cert, key = tmp + "/cert.pem", tmp + "/key.pem"
subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", cert, "-days", "2",
                "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost"], check=True, capture_output=True)
tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
tls.load_cert_chain(cert, key)
state = {"sent": b"", "rcpt": [], "https": 0}
MAIL = [
    [101, True, b"From: a@x\r\nSubject: First\r\n\r\none"],
    [102, True, b"From: b@x\r\nSubject: Second\r\n\r\ntwo"],
    [103, False, b"From: c@x\r\nSubject: =?utf-8?q?Third_caf=C3=A9?=\r\n\r\nBody {5}\r\nwith braces) and * stars"],
]


class Web(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        def reply(code, body=b"", **headers):
            self.send_response(code)
            for k, v in {"Content-Type": "text/html; charset=utf-8", "Content-Length": str(len(body)), **headers}.items():
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(body)
        if self.path == "/page": reply(200, b"<h1>secure</h1>")
        elif self.path == "/redirect": reply(302, Location=f"https://localhost:{state['https']}/page")
        elif self.path == "/file": reply(302, Location="file:///etc/passwd")
        elif self.path == "/big": reply(200, b"x" * 5000)
        elif self.path == "/slow": time.sleep(6)
        elif self.path == "/sent": reply(200, state["sent"])
        elif self.path == "/recipients": reply(200, ",".join(state["rcpt"]).encode())
        else: reply(404, b"no")

    def log_message(self, *a): pass


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = daemon_threads = True

    def __init__(self, handler, secure):
        self.secure = secure
        super().__init__(("127.0.0.1", 0), handler)

    def get_request(self):
        s, a = super().get_request()
        return (tls.wrap_socket(s, server_side=True) if self.secure else s), a

    def handle_error(self, *a): pass


class Imap(socketserver.StreamRequestHandler):
    def handle(self):
        out = lambda b: self.wfile.write(b + b"\r\n")
        out(b"* OK ready")
        while line := self.rfile.readline():
            tag, cmd = line.strip().split(b" ", 1)
            if cmd.startswith(b"LOGIN"):
                ok = cmd == b'LOGIN "me@example.org" "p\\"w\\\\d"'
                out(tag + (b" OK in" if ok else b" NO [AUTHENTICATIONFAILED] bad"))
            elif cmd in (b"EXAMINE INBOX", b"SELECT INBOX"):
                out(b"* 3 EXISTS"); out(b"* 0 RECENT"); out(tag + b" OK [READ-ONLY] done")
            elif m := re.match(rb"FETCH (\d+):(\d+) ", cmd):
                assert b"BODY.PEEK[]" in cmd
                for n in range(int(m[1]), int(m[2]) + 1):
                    uid, seen, raw = MAIL[n - 1]
                    out(b"* %d FETCH (UID %d FLAGS (%s) BODY[]<0> {%d}\r\n%s)" % (n, uid, b"\\Seen" if seen else b"", len(raw), raw))
                out(tag + b" OK done")
            elif m := re.match(rb"UID STORE (\d+) \+FLAGS", cmd):
                for mail in MAIL:
                    if mail[0] == int(m[1]): mail[1] = True
                out(tag + b" OK stored")
            elif cmd == b"LOGOUT": out(b"* BYE"); out(tag + b" OK bye"); return
            else: out(tag + b" BAD what")


class Smtp(socketserver.StreamRequestHandler):
    def handle(self):
        secure = False
        out = lambda b: self.wfile.write(b + b"\r\n")
        out(b"220 localhost ESMTP")
        while line := self.rfile.readline():
            l = line.strip()
            if l.startswith(b"EHLO"): out(b"250-localhost"); out(b"250 AUTH PLAIN" if secure else b"250 STARTTLS")
            elif l == b"STARTTLS":
                out(b"220 go")
                self.connection = tls.wrap_socket(self.connection, server_side=True)
                self.rfile, self.wfile, secure = self.connection.makefile("rb"), self.connection.makefile("wb", 0), True
            elif not secure: out(b"530 Must use STARTTLS first")
            elif l.startswith(b"AUTH PLAIN"):
                data = l[11:]
                if not data: out(b"334 "); data = self.rfile.readline().strip()
                out(b"235 ok" if base64.b64decode(data) == b'\0me@example.org\0p"w\\d' else b"535 no")
            elif l.startswith(b"MAIL"): state["rcpt"] = []; out(b"250 ok")
            elif l.startswith(b"RCPT"): state["rcpt"].append(re.search(rb"<.*>", l)[0].decode()); out(b"250 ok")
            elif l == b"DATA":
                out(b"354 go")
                body = b""
                while (d := self.rfile.readline()) != b".\r\n": body += d[1:] if d.startswith(b".") else d
                state["sent"] = body
                out(b"250 sent")
            elif l == b"QUIT": out(b"221 bye"); return
            else: out(b"250 ok")


ports = []
for handler, secure in ((Web, False), (Web, True), (Imap, True), (Smtp, False)):
    s = Server(handler, secure)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    ports.append(str(s.server_address[1]))
state["https"] = ports[1]
env = {k: v for k, v in os.environ.items() if "proxy" not in k.lower()}
env["SSL_CERT_FILE"] = cert
sys.exit(subprocess.run([*sys.argv[1:], *ports], env=env, timeout=100).returncode)
