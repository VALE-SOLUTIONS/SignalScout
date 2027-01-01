#!/usr/bin/env python3
"""Analog video lock test for the Waveshare 1.69 watch, over USB. Needs a video transmitter on.

Each trial starts from the main screen (--cold: a forced full scan), times the first LOCK and first live picture, then holds and counts
dropouts. Usage: watch_lock_loop.py COM50 [--trials 10] [--hold 20] [--cold] [--out result.json]
Exit 0 only if every trial locks within 0.8 s and no lock is lost.
"""
import argparse, json, re, sys, time
import serial

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port"); ap.add_argument("--trials", type=int, default=10)
    ap.add_argument("--hold", type=float, default=20); ap.add_argument("--out")
    ap.add_argument("--cold", action="store_true", help="force a full band scan on every trial")
    a = ap.parse_args()
    s = serial.Serial(a.port, 115200, timeout=0.02)
    buf = ""

    def send(text):
        s.write((text + "\r\n").encode())

    def status(wait=0.5):
        nonlocal buf
        s.reset_input_buffer(); buf = ""; send("SCOUT?")
        end = time.time() + wait
        while time.time() < end:
            buf += s.read(4000).decode("utf-8", "replace")
            m = re.search(r"FPV_SCOUT [^\r\n]*\n", buf)
            if m:
                return dict(kv.split("=", 1) for kv in m[0].split()[2:] if "=" in kv)
        return None

    trials = []
    for n in range(1, a.trials + 1):
        if a.cold:
            send("SCOUT HOME"); time.sleep(1.5)
        if a.cold:
            send("SCOUT VIDEO SCAN")
        else:
            send("SCOUT HOME")   # the main screen finds and opens video by itself
        t0 = time.time()
        r = {"trial": n, "lock_s": None, "picture_s": None, "modes": [], "freq": None}
        while time.time() - t0 < 12:
            st = status()
            if not st or "mode" not in st:
                continue
            now = time.time() - t0
            if not r["modes"] or r["modes"][-1][1] != st["mode"]:
                r["modes"].append((round(now, 2), st["mode"], st.get("freq")))
            if st["mode"] == "LOCK" and r["lock_s"] is None:
                r["lock_s"], r["freq"] = round(now, 2), st["freq"]
            if r["lock_s"] is not None and 0 <= int(st["video_age_ms"]) < 300 and int(st["rows"]) > 0:
                r["picture_s"] = round(now, 2); break
            time.sleep(0.05)
        if r["lock_s"] is not None:
            samples = drops = stale = switches = 0
            locked, last_freq, end = True, r["freq"], time.time() + a.hold
            ages, lost = [], []
            while time.time() < end:
                st = status()
                if not st or "mode" not in st:
                    continue
                samples += 1
                ok = st["mode"] == "LOCK"
                drops += locked and not ok
                if locked and not ok:
                    lost.append((st["mode"], st["freq"], st.get("lq")))
                locked = ok
                age = int(st["video_age_ms"]); ages.append(age)
                stale += not 0 <= age < 500
                if ok and st["freq"] != last_freq:
                    switches += 1; last_freq = st["freq"]
                time.sleep(0.2)
            r.update(samples=samples, drops=drops, stale=stale, switches=switches,
                     worst_video_age_ms=max(ages, default=None), lost_to=lost)
        trials.append(r)
        print(json.dumps(r), flush=True)
    send("SCOUT HOME")
    locked = [t for t in trials if t["lock_s"] is not None]
    times = sorted(t["lock_s"] for t in locked)
    summary = {"locked": f"{len(locked)}/{len(trials)}",
               "median_lock_s": times[len(times) // 2] if times else None,
               "worst_lock_s": times[-1] if times else None,
               "drops": sum(t.get("drops", 0) for t in locked),
               "stale_samples": sum(t.get("stale", 0) for t in locked),
               "samples": sum(t.get("samples", 0) for t in locked)}
    print("SUMMARY", json.dumps(summary))
    if a.out:
        with open(a.out, "w") as f:
            json.dump({"summary": summary, "trials": trials}, f, indent=1)
    ok = locked and len(locked) == len(trials) and times[-1] <= 0.8 and not summary["drops"]
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
