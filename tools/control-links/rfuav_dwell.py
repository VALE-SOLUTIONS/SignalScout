#!/usr/bin/env python3
"""Emulate the C5 control-link timing dwell on an RFUAV 100 MS/s recording.

Like scout_link_dwell() in cyd_ui.h: one 10 MHz slice at 10 MS/s, packed to the C5's 10-bit IQ,
a 128-point Hann FFT every 512 samples (51.2 us lines), CSPEC-style u8 = 20*log10(|X|^2) + 12.
Writes the lines (bins -5..+5 MHz) as raw u8; make_fixture.py shrinks them for the tests, and
build-rust-host/test_link_timing replays a fixture through the Rust detector.

  python3 rfuav_dwell.py IN.cf32 OUT.u8 [slice MHz from the recording centre, default 0]
"""
import sys
import numpy as np

FIN, FOUT, NFFT, STEP = 100e6, 10e6, 128, 512


def slice_iq(path, mhz):
    raw = np.memmap(path, dtype=np.float32, mode="r")
    n_all, chunk, out = len(raw) // 2, 10_000_000, []
    for a in range(0, n_all, chunk):
        b = min(a + chunk, n_all)
        x = (raw[2 * a:2 * b:2] + 1j * raw[2 * a + 1:2 * b:2]).astype(np.complex64)
        x *= np.exp(-2j * np.pi * mhz * 1e6 / FIN * np.arange(a, b)).astype(np.complex64)
        X = np.fft.fft(x)
        h = int(len(x) * FOUT / FIN) // 2
        out.append(np.fft.ifft(np.concatenate([X[:h], X[-h:]])).astype(np.complex64))
    return np.concatenate(out)


def lines(y):
    s = 400 / np.percentile(np.abs(np.r_[y.real, y.imag]), 99.99)
    y = np.clip(np.round(y.real * s), -512, 511) + 1j * np.clip(np.round(y.imag * s), -512, 511)
    k = len(y) // STEP
    seg = y[:k * STEP].reshape(k, STEP)[:, :NFFT] * np.hanning(NFFT)
    p = np.abs(np.fft.fftshift(np.fft.fft(seg, axis=1), axes=1)) ** 2
    return np.clip(np.round(20 * np.log10(p + 1)) + 12, 0, 255).astype(np.uint8)


if __name__ == "__main__":
    L = lines(slice_iq(sys.argv[1], float(sys.argv[3]) if len(sys.argv) > 3 else 0.0))
    L.tofile(sys.argv[2])
    print(sys.argv[2], len(L), "lines")
