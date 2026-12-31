#!/usr/bin/env python3
"""Local SignalScout watch lab: Apostle UI simulator + COM flasher.

Usage (from repo root or this folder):
  python tools/local-watch-lab/serve.py
  python tools/local-watch-lab/serve.py --port 8765 --com COM46

Serves the Apostle watch simulator and can flash firmware/ from this folder
(or --firmware-dir) via esptool on the host.
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
import threading
import webbrowser
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

HERE = Path(__file__).resolve().parent
DEFAULT_FW = HERE / "firmware"


def find_esptool() -> list[str]:
    idf_py = Path(os.environ.get("IDF_PYTHON", r"C:\Espressif\python_env\idf6.0_py3.14_env\Scripts\python.exe"))
    if idf_py.is_file():
        return [str(idf_py), "-m", "esptool"]
    if shutil.which("esptool.py"):
        return ["esptool.py"]
    if shutil.which("esptool"):
        return ["esptool"]
    return [sys.executable, "-m", "esptool"]


class LabHandler(SimpleHTTPRequestHandler):
    firmware_dir: Path = DEFAULT_FW
    default_com: str = "COM46"

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(HERE), **kwargs)

    def log_message(self, fmt: str, *args) -> None:
        sys.stderr.write("[%s] %s\n" % (self.log_date_time_string(), fmt % args))

    def _json(self, code: int, payload: dict) -> None:
        body = json.dumps(payload).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:  # noqa: N802
        parsed = urlparse(self.path)
        if parsed.path == "/api/status":
            fw = self.firmware_dir
            files = {
                "bootloader": (fw / "bootloader.bin").is_file(),
                "partition": (fw / "partition-table.bin").is_file(),
                "app": (fw / "app.bin").is_file(),
            }
            sizes = {}
            for name, ok in files.items():
                path = fw / ({"bootloader": "bootloader.bin", "partition": "partition-table.bin", "app": "app.bin"}[name])
                sizes[name] = path.stat().st_size if ok else 0
            self._json(200, {
                "ok": all(files.values()),
                "files": files,
                "sizes": sizes,
                "firmware_dir": str(fw),
                "default_com": self.default_com,
                "ui": "apostle-watch-1.69",
                "fw_label": "v1.28.4-apostle",
            })
            return
        if parsed.path.startswith("/firmware/"):
            # Serve bins with no-cache
            rel = parsed.path[len("/firmware/"):]
            target = (self.firmware_dir / rel).resolve()
            if not str(target).startswith(str(self.firmware_dir.resolve())) or not target.is_file():
                self.send_error(404)
                return
            data = target.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(data)
            return
        if parsed.path in ("/", "/index.html"):
            self.path = "/index.html"
        return super().do_GET()

    def do_POST(self) -> None:  # noqa: N802
        parsed = urlparse(self.path)
        if parsed.path != "/api/flash":
            self.send_error(404)
            return
        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length) if length else b"{}"
        try:
            body = json.loads(raw.decode("utf-8") or "{}")
        except json.JSONDecodeError:
            self._json(400, {"ok": False, "error": "invalid JSON"})
            return
        com = str(body.get("com") or self.default_com).strip() or self.default_com
        fw = self.firmware_dir
        boot = fw / "bootloader.bin"
        part = fw / "partition-table.bin"
        app = fw / "app.bin"
        missing = [p.name for p in (boot, part, app) if not p.is_file()]
        if missing:
            self._json(400, {"ok": False, "error": f"missing firmware files: {', '.join(missing)}"})
            return
        cmd = find_esptool() + [
            "--chip", "esp32c5",
            "-p", com,
            "-b", "921600",
            "write-flash",
            "--flash-mode", "dio",
            "--flash-freq", "80m",
            "--flash-size", "16MB",
            "0x2000", str(boot),
            "0x8000", str(part),
            "0x20000", str(app),
        ]
        try:
            proc = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
        except subprocess.TimeoutExpired:
            self._json(500, {"ok": False, "error": "esptool timed out"})
            return
        except FileNotFoundError as exc:
            self._json(500, {"ok": False, "error": f"esptool not found: {exc}"})
            return
        log = (proc.stdout or "") + (proc.stderr or "")
        self._json(200 if proc.returncode == 0 else 500, {
            "ok": proc.returncode == 0,
            "returncode": proc.returncode,
            "com": com,
            "cmd": cmd,
            "log": log[-12000:],
        })


def sync_firmware(src: Path, dest: Path) -> None:
    dest.mkdir(parents=True, exist_ok=True)
    mapping = {
        "bootloader.bin": src / "bootloader" / "bootloader.bin",
        "partition-table.bin": src / "partition_table" / "partition-table.bin",
        "app.bin": src / "signal_scout.bin",
    }
    # Also accept flat layout
    flat = {
        "bootloader.bin": src / "bootloader.bin",
        "partition-table.bin": src / "partition-table.bin",
        "app.bin": src / "app.bin",
    }
    for name, path in mapping.items():
        use = path if path.is_file() else flat[name]
        if use.is_file():
            shutil.copy2(use, dest / name)
            print(f"synced {use} -> {dest / name}")
        else:
            print(f"warn: missing {use}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--com", default="COM46", help="Default serial port for Flash")
    ap.add_argument("--firmware-dir", type=Path, default=DEFAULT_FW)
    ap.add_argument("--sync-from", type=Path, help="Copy bins from an IDF build dir (e.g. build-ws169)")
    ap.add_argument("--no-browser", action="store_true")
    args = ap.parse_args()

    if args.sync_from:
        sync_firmware(args.sync_from.resolve(), args.firmware_dir.resolve())

    LabHandler.firmware_dir = args.firmware_dir.resolve()
    LabHandler.default_com = args.com
    server = ThreadingHTTPServer((args.host, args.port), LabHandler)
    url = f"http://{args.host}:{args.port}/"
    print(f"SignalScout watch lab at {url}")
    print(f"firmware: {LabHandler.firmware_dir}")
    print(f"default COM: {args.com}")
    if not args.no_browser:
        threading.Timer(0.6, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nbye")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
