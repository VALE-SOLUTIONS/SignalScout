#!/usr/bin/env python3
"""Cut an RFUAV 100 MS/s recording to what the C5 snapshot sees: mix the video link to 0 Hz,
band-limit and resample to 40 MS/s, pack as Scout IQ10 words (I bits 0-9, Q bits 10-19).

  python3 rfuav_to40.py IN.cf32 OUT.u32 OFFSET_MHZ

Offsets used for test/captures/digital (video-link centre from xng's profile spans):
Avata 2 BW10 3.45, BW20 38.0, BW40 29.8, BW60 19.5; Mini 4 Pro BW10 0.57, BW20 0.86.
The two 16,380-sample windows kept per file are the first two on which scout_rf_timing fires,
written as int8 I/Q (IQ10 >> 2) so the test packs them back with << 2.
"""
import sys
import numpy as np


def convert(path, offset_mhz, fin=100e6, fout=40e6):
    x = np.fromfile(path, dtype=np.float32)
    x = (x[0::2] + 1j * x[1::2]).astype(np.complex64)
    x *= np.exp(-2j * np.pi * offset_mhz * 1e6 / fin * np.arange(len(x))).astype(np.complex64)
    X = np.fft.fft(x)
    h = int(len(x) * fout / fin) // 2
    y = np.fft.ifft(np.concatenate([X[:h], X[-h:]]))
    s = 400 / np.percentile(np.abs(np.r_[y.real, y.imag]), 99.99)
    i = np.clip(np.round(y.real * s), -512, 511).astype(np.int32) & 0x3FF
    q = np.clip(np.round(y.imag * s), -512, 511).astype(np.int32) & 0x3FF
    return (i | (q << 10)).astype(np.uint32)


if __name__ == "__main__":
    convert(sys.argv[1], float(sys.argv[3])).tofile(sys.argv[2])
