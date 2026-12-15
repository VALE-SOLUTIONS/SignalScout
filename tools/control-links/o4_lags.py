#!/usr/bin/env python3
"""Autocorrelation of a 40 MS/s IQ10 capture over its active (bursting) samples: shows which
OFDM symbol periods the link carries. O4 recordings peak at 33.33 us (lag 1333, what
scout_rf_timing checks) and also at 142.7 us (lag 5708); O3 (Mini 3) at 66.67 us (lag 2667).

  python3 o4_lags.py CAPTURE.u32   (a full rfuav_to40.py cut: the two-window .cs8 test fixtures
  also load, but are too short and too spliced to show the 142.7 us lag)
"""
import sys
import numpy as np


def load(path):
    if path.endswith(".cs8"):
        raw = np.fromfile(path, np.int8).astype(np.float64) * 4
        return raw[0::2] + 1j * raw[1::2]
    w = np.fromfile(path, dtype=np.uint32)
    i = ((w & 0x3FF).astype(np.int32) ^ 0x200) - 0x200
    q = (((w >> 10) & 0x3FF).astype(np.int32) ^ 0x200) - 0x200
    return (i + 1j * q).astype(np.complex128)


def lags(x, top=8):
    e = np.convolve(np.abs(x) ** 2, np.ones(400) / 400, "same")
    m = e > 4 * np.median(e)
    xm = np.where(m, x, 0)
    n = 1 << int(np.ceil(np.log2(2 * len(xm))))
    R = np.fft.ifft(np.abs(np.fft.fft(xm, n)) ** 2)[:8000]
    r = np.abs(R) / np.abs(R[0])
    shown = []
    for k in np.argsort(r[100:])[::-1] + 100:
        if all(abs(k - s) > 30 for s in shown):
            shown.append(int(k))
        if len(shown) == top:
            break
    return m.mean(), r, shown


if __name__ == "__main__":
    active, r, shown = lags(load(sys.argv[1]))
    print(sys.argv[1], "active", round(active, 3))
    for k in shown:
        print(f"  lag {k} = {k / 40:.2f} us  r={r[k]:.3f}")
    for L in (1333, 2667, 3657, 5708):
        print(f"  at {L} ({L / 40:.1f} us): {r[L - 3:L + 4].max():.3f}")
