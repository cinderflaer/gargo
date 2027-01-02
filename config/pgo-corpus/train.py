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


def pick_free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    done_event = None

    def do_POST(self):
        if self.path.startswith("/__done"):
            self.send_response(204)
            self.end_headers()
            if self.done_event is not None:
                self.done_event.set()
            return
        self.send_response(404)
        self.end_headers()

    def do_GET(self):
        if self.path.startswith("/data-gz.json"):
            payload = json.dumps(
                {
                    "ok": True,
                    "items": [{"id": i, "label": f"row-{i}-payload"} for i in range(600)],
                }
            ).encode()
            body = gzip.compress(payload, compresslevel=6)
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Encoding", "gzip")
            self.send_header("Cache-Control", "max-age=60")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if self.path.startswith("/data.json"):
            body = json.dumps({"ok": True, "items": list(range(200))}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Cache-Control", "max-age=60")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--firefox", required=True)
    ap.add_argument("--corpus", required=True)
    ap.add_argument("--profdir", required=True)
    ap.add_argument("--seconds", type=int, default=20)
    args = ap.parse_args()

    os.makedirs(args.profdir, exist_ok=True)
    profile = tempfile.mkdtemp(prefix="gargo-pgo-profile-")
    stderr_path = os.path.join(args.profdir, "train-stderr.log")
    marionette_port = pick_free_port()
    with open(os.path.join(profile, "user.js"), "w", encoding="utf-8") as f:
        f.write(f'user_pref("marionette.port", {marionette_port});\n')
        f.write('user_pref("marionette.enabled", true);\n')

    done_event = threading.Event()
    handler_cls = type("CorpusHandler", (QuietHandler,), {"done_event": done_event})
    handler = functools.partial(handler_cls, directory=args.corpus)
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()

    env = os.environ.copy()
    env["LLVM_PROFILE_FILE"] = os.path.join(args.profdir, "pgo-%p-%m.profraw")
    env["MOZ_HEADLESS"] = "1"
    url = f"http://127.0.0.1:{port}/index.html"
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
            # Wait for corpus /__done handshake (up to max(args.seconds, 45)s),
            # then give a brief settle window before clean Marionette shutdown.
            timeout = max(args.seconds, 45)
            finished = done_event.wait(timeout=timeout)
            if finished:
                time.sleep(2.0)
            else:
                print(f"warning: PGO corpus did not signal /__done within {timeout}s")
            if not marionette_quit(marionette_port):
                print("warning: Marionette:Quit failed, falling back to SIGTERM")
                proc.terminate()
            try:
                proc.wait(timeout=30)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=5)
    finally:
        httpd.shutdown()
        shutil.rmtree(profile, ignore_errors=True)

    raws = [
        os.path.join(args.profdir, f)
        for f in os.listdir(args.profdir)
        if f.endswith(".profraw")
    ]
    non_empty = [p for p in raws if os.path.getsize(p) > 0]
    total_mib = sum(os.path.getsize(p) for p in non_empty) / (1024 * 1024)
    print(f"Generated {len(non_empty)} non-empty .profraw files ({total_mib:.2f} MiB) in {args.profdir}")
    if len(non_empty) < 2:
        if os.path.isfile(stderr_path):
            with open(stderr_path, "r", encoding="utf-8", errors="replace") as f:
                tail = f.read().splitlines()[-40:]
            if tail:
                print("--- train stderr (last 40 lines) ---")
                print("\n".join(tail))
        raise SystemExit(
            f"error: expected >= 2 non-empty .profraw files (parent + content), got {len(non_empty)}"
        )


if __name__ == "__main__":
    main()
