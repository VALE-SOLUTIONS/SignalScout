#!/usr/bin/env python3
"""Watch the scan turn over USB: phase times, analog checks (full and short) and ELRS looks.

Opens the Signal Log page, where the cycle runs without jumping to video. Usage: watch_scan_test.py COM50 [--seconds 60]
"""
import argparse, collections, re, sys, time
import serial

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("port"); ap.add_argument("--seconds", type=float, default=60)
    a = ap.parse_args()
    s = serial.Serial(a.port, 115200, timeout=0.05)

    def ask(text, pattern, wait=1.0):
        s.reset_input_buffer(); s.write((text + "\r\n").encode()); buf = ""; end = time.time() + wait
        while time.time() < end:
            buf += s.read(4000).decode("utf-8", "replace")
            m = re.search(pattern, buf)
            if m:
                return m[0]
        return ""

    time.sleep(1)
    ask("SCOUT LOG OPEN", "OK")
    ask("SCOUT CYCLE?", r"CYCLE [^\r\n]*\n")
    spans, t0, settled = [], time.time(), False
    while time.time() - t0 < a.seconds:
        if not settled and time.time() - t0 > 12:   # drop the gap that spans the page change
            ask("SCOUT CYCLE?", r"CYCLE [^\r\n]*\n"); settled = True
        line = ask("SCOUT?", r"FPV_SCOUT [^\r\n]*\n", 0.4)
        m = re.search(r" phase=(\w+)", line)
        if m:
            now = time.time()
            if not spans or spans[-1][0] != m[1]:
                spans.append([m[1], now])
        time.sleep(0.05)
    times = collections.defaultdict(list)
    for (name, start), (_, end) in zip(spans[1:], spans[2:]):
        times[name].append(end - start)
    print("phase seconds:", {k: round(sum(v) / len(v), 2) for k, v in times.items()})
    print(ask("SCOUT CYCLE?", r"CYCLE [^\r\n]*\n").strip())
    last = ask("SCOUT?", r"FPV_SCOUT [^\r\n]*\n")
    print(re.findall(r"(?:errors|heap|analog_mhz)=\S+", last))
    ask("SCOUT HOME", "OK")

if __name__ == "__main__":
    sys.exit(main())
