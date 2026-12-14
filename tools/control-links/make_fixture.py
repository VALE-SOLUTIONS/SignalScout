#!/usr/bin/env python3
"""Shrink a timing-dwell spectrogram (u8 lines, 128 bins, as tools/control-links/rfuav_dwell.py
writes) into a test fixture: the per-bin floor, then every cell 13 dB or more over it.

Noise under that is not stored; firmware-src/tests/scout/test_link_timing.c regenerates it from
the floor (exponential power, as one unaveraged FFT gives) with a fixed seed. Burst cells, their
timing and their sidelobes above 13 dB are the recording's own.

  python3 make_fixture.py IN.u8 OUT.lt [lines]

Format, little-endian: b"SSLT", u32 lines, u16 nfft, u16 0, u32 records, u8 floor[nfft], then per record
u32 line, u8 bin, u8 value (6 bytes).
"""
import struct, sys
import numpy as np

KEEP = 26  # 13 dB in 0.5 dB steps: 1 noise cell in 165 passes, the detector's own cut is 14 dB


def shrink(src, dst, lines=None, nfft=128):
    L = np.fromfile(src, np.uint8).reshape(-1, nfft)
    if lines:
        L = L[:lines]
    floor = np.percentile(L, 25, axis=0).round().astype(np.uint8)
    line, b = np.nonzero(L.astype(int) >= floor.astype(int) + KEEP)
    with open(dst, "wb") as f:
        f.write(b"SSLT" + struct.pack("<IHHI", len(L), nfft, 0, len(line)) + floor.tobytes())
        for a, c in zip(line, b):
            f.write(struct.pack("<IBB", a, c, L[a, c]))
    return len(L), len(line)


if __name__ == "__main__":
    n, r = shrink(sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else None)
    print(f"{sys.argv[2]}: {n} lines, {r} cells")
