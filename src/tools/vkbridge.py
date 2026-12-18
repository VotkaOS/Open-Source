#!/usr/bin/env python3
"""vkbridge - lets VotkaOS download files for 'vk install'.

VotkaOS has no network card driver. Instead it talks over its serial port (COM1) to this
program, which runs on your normal computer, downloads the file (HTTPS works) and sends it back.

  1. Start the virtual machine with a TCP serial port (see tools/run-qemu.sh):
        qemu-system-i386 ... -serial tcp:127.0.0.1:4555,server=on,wait=off
  2. Run this bridge:   python3 tools/vkbridge.py
  3. In VotkaOS:        vk list      /     vk install hello

Options:
  --connect HOST:PORT   connect to the VM's serial server (default 127.0.0.1:4555)
  --listen PORT         instead wait for the VM to connect to us (VM serial in 'client' mode)
  --local DIR           serve the VotkaOS/libs address from a local folder (test a libs repo before pushing)
  --max-wait SEC        download time limit (default 20)

Protocol (text line, then raw bytes):
  VotkaOS -> bridge   "VK1 GET <max-bytes> <url>\\n"
  bridge  -> VotkaOS  "VK1 OK <length> <fnv1a-hex>\\n" + <length> bytes      or   "VK1 ERR <message>\\n"
"""
import argparse, os, re, socket, sys, time, urllib.request, urllib.error

LIBS_RAW = "https://raw.githubusercontent.com/VotkaOS/libs/main/"

def fnv1a(data: bytes) -> int:
    h = 2166136261
    for b in data: h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return h

def normalize(url: str) -> str:
    """github.com/<u>/<r>/blob/<ref>/<path>  ->  raw.githubusercontent.com/<u>/<r>/<ref>/<path>"""
    m = re.fullmatch(r"https://github\.com/([^/]+)/([^/]+)/(?:blob|raw)/(.+)", url)
    return f"https://raw.githubusercontent.com/{m.group(1)}/{m.group(2)}/{m.group(3)}" if m else url

def fetch(url: str, limit: int, args) -> bytes:
    url = normalize(url)
    if args.local and url.startswith(LIBS_RAW):
        rel = os.path.normpath(url[len(LIBS_RAW):])
        path = os.path.join(args.local, rel)
        if rel.startswith("..") or not os.path.isfile(path): raise RuntimeError("not found (local)")
        data = open(path, "rb").read()
    else:
        if not re.match(r"https?://", url): raise RuntimeError("only http:// and https:// links are allowed")
        req = urllib.request.Request(url, headers={"User-Agent": "vkbridge/1.0 (VotkaOS)"})
        try:
            with urllib.request.urlopen(req, timeout=args.max_wait) as r: data = r.read(limit + 1)
        except urllib.error.HTTPError as e: raise RuntimeError(f"HTTP {e.code} (wrong link?)")
        except Exception as e: raise RuntimeError(f"download failed: {e}")
    if len(data) > limit: raise RuntimeError(f"file is bigger than {limit} bytes")
    return data

def read_line(conn) -> str | None:
    buf = b""
    while True:
        c = conn.recv(1)
        if not c: return None
        if c == b"\n": return buf.decode("ascii", "replace").rstrip("\r")
        if len(buf) < 400: buf += c

def serve(conn, args):
    print("[bridge] VotkaOS connected")
    while True:
        line = read_line(conn)
        if line is None: print("[bridge] VotkaOS disconnected"); return
        m = re.fullmatch(r"VK1 GET (\d+) (\S+)", line)
        if not m:
            if line.startswith("VK1 "): conn.sendall(b"VK1 ERR bad request\n")
            continue                                       # ignore boot noise
        limit, url = int(m.group(1)), m.group(2)
        print(f"[bridge] GET {url}")
        try:
            data = fetch(url, min(limit, 1 << 20), args)
            conn.sendall(f"VK1 OK {len(data)} {fnv1a(data):08x}\n".encode() + data)
            print(f"[bridge]   sent {len(data)} bytes")
        except RuntimeError as e:
            msg = str(e).replace("\n", " ")[:90]
            conn.sendall(f"VK1 ERR {msg}\n".encode()); print(f"[bridge]   error: {msg}")

def main():
    ap = argparse.ArgumentParser(description="VotkaOS download bridge")
    ap.add_argument("--connect", default="127.0.0.1:4555"); ap.add_argument("--listen", type=int)
    ap.add_argument("--local"); ap.add_argument("--max-wait", type=int, default=20)
    args = ap.parse_args()
    if args.local: print(f"[bridge] serving {LIBS_RAW} from {args.local}")
    if args.listen:
        srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        srv.bind(("127.0.0.1", args.listen)); srv.listen(1)
        print(f"[bridge] waiting for the VM on 127.0.0.1:{args.listen}")
        while True:
            conn, _ = srv.accept(); serve(conn, args)
    host, port = args.connect.rsplit(":", 1)
    while True:
        try: conn = socket.create_connection((host, int(port)), timeout=3); conn.settimeout(None)
        except OSError: print(f"[bridge] waiting for the VM serial port at {args.connect} ...", end="\r"); time.sleep(1); continue
        serve(conn, args); conn.close(); time.sleep(1)

if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: print("\n[bridge] bye")
