#!/usr/bin/env python3
"""Fetch the start of one RFUAV recording without downloading its whole archive.

RFUAV (Shi et al., arXiv 2503.09033, Apache-2.0) ships each radio as a multi-GB RAR5 on Hugging Face.
This walks the archive headers with HTTP range requests, downloads the first matching member only,
extracts it with bsdtar (libarchive reads RAR5; Windows 10+ ships it as tar.exe) and keeps the
first MS milliseconds of the 100 MS/s complex float32 recording.
RAR walk adapted from airframesio/xng bench/dronerf/fetch_rfuav.py (MIT OR Apache-2.0).

  python3 rfuav_fetch.py "WFLY ET16S.rar" OUT.cf32 [--member VTSBW=10/pack1] [--ms 1000]

Archive names do not always match the radio name ("FRSKY X9DP2019.rar", "JUMPER T14.rar"):
--list prints the members. Needs network access to huggingface.co; members run 1-5 GB.
"""
import argparse, json, os, shutil, subprocess, tempfile, urllib.parse, urllib.request

BASE = "https://huggingface.co/datasets/BEBO0o/RFUAV/resolve/main/"
RATE = 100_000_000  # RFUAV samples/s, complex float32 (8 bytes a sample)


def rng(url, a, b):
    return urllib.request.urlopen(urllib.request.Request(url, headers={"Range": f"bytes={a}-{b}"}), timeout=60).read()


def vint(buf, pos):
    v = s = 0
    while True:
        b = buf[pos]; pos += 1
        v |= (b & 0x7F) << s; s += 7
        if not b & 0x80:
            return v, pos


def members(url):
    """Yield (name, block offset, block length, unpacked size); also the main-header end first as name None."""
    size = int(urllib.request.urlopen(urllib.request.Request(url, method="HEAD"), timeout=60).headers["Content-Length"])
    off = 8
    while off < size:
        buf = rng(url, off, min(off + 2047, size - 1))
        hsize, pos = vint(buf, 4); hstart = pos
        htype, pos = vint(buf, pos); hflags, pos = vint(buf, pos)
        dsize = 0
        if hflags & 1: _, pos = vint(buf, pos)
        if hflags & 2: dsize, pos = vint(buf, pos)
        total = hstart + hsize + dsize
        if htype == 1:
            yield None, 0, off + total, 0
        elif htype == 2:
            fflags, pos = vint(buf, pos)
            unp, pos = vint(buf, pos)
            _, pos = vint(buf, pos)
            if fflags & 2: pos += 4
            if fflags & 4: pos += 4
            for _ in range(2): _, pos = vint(buf, pos)
            nlen, pos = vint(buf, pos)
            yield buf[pos:pos + nlen].decode("utf-8", "replace"), off, total, unp
        elif htype == 5:
            return
        off += total


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("archive"); ap.add_argument("out", nargs="?")
    ap.add_argument("--member", default="", help="substring of the member path; default the first .iq")
    ap.add_argument("--ms", type=int, default=1000)
    ap.add_argument("--list", action="store_true")
    a = ap.parse_args()
    url = BASE + urllib.parse.quote(a.archive)
    head_end = None
    for name, off, total, unp in members(url):
        if name is None:
            head_end = total; continue
        if a.list:
            print(json.dumps({"member": name, "unpacked": unp})); continue
        if name.endswith(".iq") and a.member in name:
            break
    else:
        if not a.list:
            raise SystemExit("no matching .iq member")
        return
    tar = shutil.which("bsdtar") or shutil.which("tar.exe") or "tar"
    with tempfile.TemporaryDirectory() as tmp:
        part = os.path.join(tmp, "member.rar")
        with open(part, "wb") as f:
            f.write(rng(url, 0, head_end - 1))
            for s in range(off, off + total, 64 << 20):
                f.write(rng(url, s, min(s + (64 << 20), off + total) - 1))
        subprocess.run([tar, "-xf", part, "-C", tmp], check=True)
        with open(os.path.join(tmp, *name.split("/")), "rb") as f, open(a.out, "wb") as g:
            g.write(f.read(a.ms * RATE // 1000 * 8))
    print(a.out, "from", name)


if __name__ == "__main__":
    main()
