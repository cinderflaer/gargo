#!/usr/bin/env python3
"""Offline local HTTP server + headless Marionette runner for GARGO 2-pass LLVM PGO."""
import argparse
import functools
import gzip
import http.server
import json
import os
import shutil
import socket
import subprocess
import tempfile
import threading
import time
import urllib.parse
import zlib


def pick_free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def encode_chunked(chunks):
    out = bytearray()
    for c in chunks:
        out.extend(f"{len(c):x}\r\n".encode("ascii"))
        out.extend(c)
        out.extend(b"\r\n")
    out.extend(b"0\r\n\r\n")
    return bytes(out)


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    done_event = None
    error_event = None
    state = None

    def _read_body(self, limit=4096):
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            return b""
        if length <= 0:
            return b""
        return self.rfile.read(min(length, limit))

    def do_POST(self):
        parsed = urllib.parse.urlsplit(self.path)
        if parsed.path == "/__error":
            detail = self._read_body().decode("utf-8", errors="replace").strip()
            if self.state is not None:
                self.state["error"] = detail or "corpus reported error"
            if self.error_event is not None:
                self.error_event.set()
            if self.done_event is not None:
                self.done_event.set()
            self.send_response(204)
            self.end_headers()
            return
        if parsed.path == "/__done":
            qs = urllib.parse.parse_qs(parsed.query)
            ok = qs.get("ok", ["1"])[0] == "1"
            if not ok:
                if self.state is not None:
                    self.state["error"] = "corpus signaled /__done without ok=1"
                if self.error_event is not None:
                    self.error_event.set()
            self.send_response(204)
            self.end_headers()
            if self.done_event is not None:
                self.done_event.set()
            return
        self.send_response(404)
        self.end_headers()

    def _send_bytes(self, body, content_type, extra_headers=None):
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        if extra_headers:
            for k, v in extra_headers.items():
                self.send_header(k, v)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        parsed = urllib.parse.urlsplit(self.path)
        path = parsed.path
        if path == "/data-gz.json":
            payload = json.dumps(
                {
                    "ok": True,
                    "enc": "gzip",
                    "items": [{"id": i, "label": f"row-{i}-payload"} for i in range(600)],
                }
            ).encode("utf-8")
            body = gzip.compress(payload, compresslevel=6)
            self._send_bytes(
                body,
                "application/json",
                {"Content-Encoding": "gzip", "Cache-Control": "max-age=60"},
            )
            return
        if path == "/data-deflate.json":
            payload = json.dumps(
                {
                    "ok": True,
                    "enc": "deflate",
                    "items": [{"id": i, "v": i * 3} for i in range(400)],
                }
            ).encode("utf-8")
            body = zlib.compress(payload, level=6)
            self._send_bytes(
                body,
                "application/json",
                {"Content-Encoding": "deflate", "Cache-Control": "max-age=60"},
            )
            return
        if path == "/data-chunked.txt":
            chunks = [f"chunk-{i:03d}:payload-line\n".encode("utf-8") for i in range(64)]
            framed = encode_chunked(chunks)
            self.send_response(200)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Transfer-Encoding", "chunked")
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(framed)
            return
        if path == "/set-cookie":
            self._send_bytes(
                b'{"cookie":"set"}',
                "application/json",
                {
                    "Set-Cookie": "gargo_pgo=1; Path=/; Max-Age=120; SameSite=Lax",
                    "Cache-Control": "no-store",
                },
            )
            return
        if path == "/cookie-echo":
            cookie = self.headers.get("Cookie", "")
            body = json.dumps({"hasCookie": "gargo_pgo=1" in cookie}).encode("utf-8")
            self._send_bytes(body, "application/json", {"Cache-Control": "no-store"})
            return
        if path == "/data.json":
            body = json.dumps({"ok": True, "items": list(range(200))}).encode("utf-8")
            self._send_bytes(body, "application/json", {"Cache-Control": "max-age=60"})
            return
        if path == "/subframe.html":
            body = (
                b"<!doctype html><html><head><meta charset='utf-8'>"
                b"<style>body{margin:4px;font:12px sans-serif;color:#e5e7eb;background:#18181b}"
                b".row{display:flex;gap:6px;padding:2px 0;border-bottom:1px solid #27272a}</style>"
                b"</head><body>"
                + b"".join(
                    f"<div class='row'><span>f{i}</span><span>cell-{i}</span></div>".encode("utf-8")
                    for i in range(40)
                )
                + b"</body></html>"
            )
            self._send_bytes(body, "text/html; charset=utf-8", {"Cache-Control": "max-age=60"})
            return
        return super().do_GET()

    def log_message(self, format, *args):
        pass


def marionette_recv(sock):
    header = b""
    while b":" not in header:
        chunk = sock.recv(1)
        if not chunk:
            raise EOFError("marionette socket closed")
        header += chunk
    length = int(header.rstrip(b":").decode("ascii"))
    buf = b""
    while len(buf) < length:
        chunk = sock.recv(length - len(buf))
        if not chunk:
            raise EOFError("marionette socket truncated")
        buf += chunk
    return json.loads(buf.decode("utf-8"))


def marionette_send(sock, msg_id, command, params=None):
    payload = json.dumps([0, msg_id, command, params or {}]).encode("utf-8")
    sock.sendall(f"{len(payload)}:".encode("ascii") + payload)
    return marionette_recv(sock)


def marionette_quit(port, timeout=15.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=2.0) as sock:
                sock.settimeout(10.0)
                _hello = marionette_recv(sock)
                marionette_send(sock, 1, "WebDriver:NewSession", {})
                marionette_send(sock, 2, "Marionette:Quit", {})
                return True
        except OSError:
            time.sleep(0.25)
    return False


def print_stderr_tail(stderr_path, lines=40):
    if os.path.isfile(stderr_path):
        with open(stderr_path, "r", encoding="utf-8", errors="replace") as f:
            tail = f.read().splitlines()[-lines:]
        if tail:
            print(f"--- train stderr (last {lines} lines) ---")
            print("\n".join(tail))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--firefox", required=True)
    ap.add_argument("--corpus", required=True)
    ap.add_argument("--profdir", required=True)
    ap.add_argument("--seconds", type=int, default=45)
    args = ap.parse_args()

    if not os.path.isfile(args.firefox) or not os.access(args.firefox, os.X_OK):
        raise SystemExit(f"error: --firefox is not an executable file: {args.firefox}")
    if not os.path.isdir(args.corpus):
        raise SystemExit(f"error: --corpus directory not found: {args.corpus}")
    if not os.path.isfile(os.path.join(args.corpus, "index.html")):
        raise SystemExit(f"error: index.html missing in --corpus: {args.corpus}")
    if args.seconds <= 0:
        raise SystemExit(f"error: --seconds must be > 0, got {args.seconds}")

    os.makedirs(args.profdir, exist_ok=True)
    profile = tempfile.mkdtemp(prefix="gargo-pgo-profile-")
    stderr_path = os.path.join(args.profdir, "train-stderr.log")
    marionette_port = pick_free_port()
    with open(os.path.join(profile, "user.js"), "w", encoding="utf-8") as f:
        f.write(f'user_pref("marionette.port", {marionette_port});\n')
        f.write('user_pref("marionette.enabled", true);\n')

    done_event = threading.Event()
    error_event = threading.Event()
    state = {"error": None}
    handler_cls = type(
        "CorpusHandler",
        (QuietHandler,),
        {"done_event": done_event, "error_event": error_event, "state": state},
    )
    handler = functools.partial(handler_cls, directory=args.corpus)
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()

    env = os.environ.copy()
    env["LLVM_PROFILE_FILE"] = os.path.join(args.profdir, "pgo-%p-%m.profraw")
    env["MOZ_HEADLESS"] = "1"
    url = f"http://127.0.0.1:{port}/index.html"
    finished = False
    early_exit = False
    returncode = None
    timed_out_kill = False
    try:
        with open(stderr_path, "wb") as err_fp:
            proc = subprocess.Popen(
                [
                    args.firefox,
                    "--headless",
                    "--no-remote",
                    "--marionette",
                    "--profile",
                    profile,
                    url,
                ],
                env=env,
                stdout=subprocess.DEVNULL,
                stderr=err_fp,
            )
            deadline = time.monotonic() + args.seconds
            while time.monotonic() < deadline:
                if done_event.wait(timeout=0.25):
                    finished = True
                    break
                if proc.poll() is not None:
                    early_exit = True
                    break
            if finished and not error_event.is_set() and proc.poll() is None:
                time.sleep(2.0)
            if proc.poll() is None:
                if not marionette_quit(marionette_port):
                    print("warning: Marionette:Quit failed, falling back to SIGTERM")
                    proc.terminate()
            try:
                returncode = proc.wait(timeout=30)
            except subprocess.TimeoutExpired:
                timed_out_kill = True
                proc.kill()
                returncode = proc.wait(timeout=5)
    finally:
        httpd.shutdown()
        shutil.rmtree(profile, ignore_errors=True)

    failures = []
    if error_event.is_set():
        failures.append(f"corpus error: {state['error']}")
    if early_exit:
        failures.append(f"firefox exited prematurely (code {returncode}) before /__done")
    elif not finished:
        failures.append(f"PGO corpus did not signal /__done within {args.seconds}s")
    if timed_out_kill:
        failures.append("firefox hung during shutdown and had to be SIGKILLed")
    elif returncode not in (0, None):
        failures.append(f"firefox exited with non-zero code {returncode}")

    raws = [
        os.path.join(args.profdir, f)
        for f in os.listdir(args.profdir)
        if f.endswith(".profraw")
    ]
    non_empty = [p for p in raws if os.path.getsize(p) > 0]
    total_mib = sum(os.path.getsize(p) for p in non_empty) / (1024 * 1024)
    print(f"Generated {len(non_empty)} non-empty .profraw files ({total_mib:.2f} MiB) in {args.profdir}")
    if len(non_empty) < 2:
        failures.append(
            f"expected >= 2 non-empty .profraw files (parent + content), got {len(non_empty)}"
        )

    if failures:
        print_stderr_tail(stderr_path)
        raise SystemExit("error: " + "; ".join(failures))


if __name__ == "__main__":
    main()
