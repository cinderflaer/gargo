#!/usr/bin/env python3
"""Offline local HTTP server + headless runner for Gargoyle 2-pass LLVM PGO."""
import argparse
import functools
import http.server
import json
import os
import shutil
import subprocess
import tempfile
import threading
import time


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--firefox", required=True)
    ap.add_argument("--corpus", required=True)
    ap.add_argument("--profdir", required=True)
    ap.add_argument("--seconds", type=int, default=20)
    args = ap.parse_args()

    os.makedirs(args.profdir, exist_ok=True)
    profile = tempfile.mkdtemp(prefix="gargoyle-pgo-profile-")
    handler = functools.partial(QuietHandler, directory=args.corpus)
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()

    env = os.environ.copy()
    env["LLVM_PROFILE_FILE"] = os.path.join(args.profdir, "pgo-%p-%m.profraw")
    env["MOZ_HEADLESS"] = "1"
    url = f"http://127.0.0.1:{port}/index.html"
    try:
        proc = subprocess.Popen(
            [args.firefox, "--headless", "--no-remote", "--profile", profile, url],
            env=env,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        time.sleep(args.seconds)
        proc.terminate()
        try:
            proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=5)
    finally:
        httpd.shutdown()
        shutil.rmtree(profile, ignore_errors=True)

    raws = [f for f in os.listdir(args.profdir) if f.endswith(".profraw")]
    if not raws:
        raise SystemExit("error: no .profraw files generated")
    print(f"Generated {len(raws)} .profraw files in {args.profdir}")


if __name__ == "__main__":
    main()
