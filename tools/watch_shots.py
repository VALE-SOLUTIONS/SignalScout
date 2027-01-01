#!/usr/bin/env python3
"""Download the watch's video screenshots over USB as PNG files.

Usage: watch_shots.py COM50 [--out DIR] [--all | NUMBER ...]   (default: the newest one)
"""
import argparse, os, struct, sys, time, zlib
import serial

def png(path, width, height, gray):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    rows = b"".join(b"\0" + gray[y * width:(y + 1) * width] for y in range(height))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))

def line(s, prefixes):
    end = time.time() + 5
    while time.time() < end:
        text = s.readline().decode("ascii", "replace").strip()
        if text.startswith(prefixes):
            return text
    sys.exit("no reply from the watch")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port"); ap.add_argument("numbers", nargs="*", type=int)
    ap.add_argument("--all", action="store_true"); ap.add_argument("--out", default=".")
    a = ap.parse_args()
    s = serial.Serial(a.port, 115200, timeout=1)
    text = ""
    for _ in range(12):   # opening the port can restart the watch: ask until the list itself starts
        s.reset_input_buffer(); s.write(b"SCOUT SHOTS?\r\n")
        end = time.time() + 2
        while time.time() < end and not text.startswith(("SHOT ", "END", "ERR")):
            text = s.readline().decode("ascii", "replace").strip()
        if text.startswith(("SHOT ", "END", "ERR")):
            break
    else:
        sys.exit("no reply from the watch")
    have = []
    while text != "END":
        if text.startswith("ERR"):
            sys.exit(text)
        have.append(int(text.split()[1]))
        text = line(s, ("SHOT ", "END", "ERR"))
    wanted = have if a.all else a.numbers or sorted(have)[-1:]
    if not wanted:
        print("no screenshots stored")
    for n in sorted(wanted):
        s.reset_input_buffer(); s.write(b"SCOUT SHOT GET %d\r\n" % n)
        text = line(s, ("SHOT ", "END", "ERR"))
        if not text.startswith("SHOT "):
            print(n, "not found"); continue
        _, seq, width, height, mhz = text.split()
        width, height = int(width), int(height)
        data = s.read(width * height)
        if len(data) != width * height:
            sys.exit("short read: %d of %d bytes" % (len(data), width * height))
        line(s, ("END",))
        path = os.path.join(a.out, "signalscout-shot-%s-%sMHz.png" % (seq, mhz))
        out_w, out_h = width * 2, width * 3 // 2   # the camera picture is 4:3; the stored rows are fewer
        tall = bytearray()
        for y in range(out_h):
            at = max(0.0, (y + 0.5) * height / out_h - 0.5)
            top = int(at); low = min(top + 1, height - 1); t = at - top
            row = [round(data[top * width + x] * (1 - t) + data[low * width + x] * t) for x in range(width)]
            tall += bytes(v for v in row for _ in (0, 1))
        png(path, out_w, out_h, bytes(tall))
        print(path, "%dx%d" % (out_w, out_h))

if __name__ == "__main__":
    main()
