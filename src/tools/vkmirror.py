#!/usr/bin/env python3
"""vkmirror - gives VotkaOS an http:// copy of the libs repository (python3 only, no extra packages).

VotkaOS has its own network stack but no TLS yet, and GitHub only speaks https://.
Run this on any computer (or web server with Python) and point VotkaOS at it:

    python3 tools/vkmirror.py                  # relays github.com/VotkaOS/libs (main) on port 8080
    python3 tools/vkmirror.py --local ../libs  # serves a local folder (test a libs change before pushing)

In VotkaOS (QEMU and VirtualBox NAT: the host computer is 10.0.2.2):

    vk mirror http://10.0.2.2:8080/
    vk list
    vk install ascii

Only files under the chosen repository are served, nothing else.
"""
import argparse, os, re, sys, urllib.request, urllib.error
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

args = None

class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *a):
        sys.stderr.write("[mirror] %s\n" % (fmt % a))

    def reply(self, code, body, ctype="application/octet-stream"):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def do_HEAD(self):
        self.do_GET()

    def do_GET(self):
        path = self.path.split("?", 1)[0].lstrip("/")
        if not path or not re.fullmatch(r"[A-Za-z0-9._/-]+", path) or ".." in path.split("/"):
            return self.reply(404, b"not found", "text/plain")
        try:
            if args.local:
                with open(os.path.join(args.local, path), "rb") as f:
                    data = f.read()
            else:
                url = "https://raw.githubusercontent.com/%s/%s/%s" % (args.repo, args.branch, path)
                req = urllib.request.Request(url, headers={"User-Agent": "vkmirror/1.0"})
                with urllib.request.urlopen(req, timeout=20) as r:
                    data = r.read(1 << 20)
        except (urllib.error.HTTPError, FileNotFoundError, IsADirectoryError):
            return self.reply(404, b"not found", "text/plain")
        except Exception as e:
            return self.reply(502, ("mirror error: %s" % e).encode(), "text/plain")
        self.reply(200, data)

def main():
    global args
    ap = argparse.ArgumentParser(description="http:// mirror of the VotkaOS libs repository")
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--bind", default="0.0.0.0", help="address to listen on (default: all)")
    ap.add_argument("--repo", default="VotkaOS/libs", help="GitHub repository to relay (default: VotkaOS/libs)")
    ap.add_argument("--branch", default="main")
    ap.add_argument("--local", help="serve this folder instead of GitHub")
    args = ap.parse_args()
    src = args.local or "github.com/%s (%s)" % (args.repo, args.branch)
    print("[mirror] serving %s on http://%s:%d/" % (src, args.bind, args.port))
    print("[mirror] in VotkaOS:  vk mirror http://10.0.2.2:%d/" % args.port)
    try:
        ThreadingHTTPServer((args.bind, args.port), Handler).serve_forever()
    except KeyboardInterrupt:
        print("\n[mirror] bye")

if __name__ == "__main__":
    main()
