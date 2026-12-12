#!/usr/bin/env python3
"""Field-test numbers from a SignalScout serial capture and a list of when the drone was really on air.

  python3 metrics.py capture.txt truth.csv [--grace 30] [--json]

capture.txt: the board's USB serial output. Lines from capture.py start with the computer's time
(Unix seconds); bare lines fall back to the board's own t_us (seconds since boot).
truth.csv: start,end[,kind[,label]] in the same clock as the capture. kind (analog, digital, control,
remote_id) limits which alerts count for that flight; leave it empty to accept any.

Prints, per flight, whether it was called out and how long that took, then the detection rate and
the false callouts per hour: callouts outside every flight window (plus --grace seconds after it).
A callout of another kind during a flight is not counted for that flight, nor as a false alarm.
"""
import argparse, csv, json, re, sys

EVENT = re.compile(r"^(?:(?P<host>\d+(?:\.\d+)?)\s+)?SCOUT ALERT (?P<what>on|off|say) kind=(?P<kind>\w+) "
                   r"key=(?P<key>\d+) level=(?P<level>\d+) t_us=(?P<t_us>-?\d+)")

def read_events(lines):
    events = []
    for line in lines:
        m = EVENT.match(line.strip())
        if m:
            t = float(m["host"]) if m["host"] else int(m["t_us"]) / 1e6
            events.append({"t": t, "what": m["what"], "kind": m["kind"], "level": int(m["level"])})
    return events

def read_truth(rows):
    flights = []
    for row in rows:
        if not row or row[0].strip().lower() in ("", "start") or row[0].lstrip().startswith("#"):
            continue
        start, end = float(row[0]), float(row[1])
        if end < start:
            raise ValueError(f"flight ends before it starts: {row}")
        kind = row[2].strip() if len(row) > 2 else ""
        label = row[3].strip() if len(row) > 3 else f"flight {len(flights) + 1}"
        flights.append({"start": start, "end": end, "kind": kind, "label": label})
    return flights

def measure(events, flights, grace=30.0, duration=None):
    says = [e for e in events if e["what"] == "say"]
    report = []
    for f in flights:
        hits = [e for e in says if f["start"] <= e["t"] <= f["end"] + grace and (not f["kind"] or e["kind"] == f["kind"])]
        report.append({**f, "detected": bool(hits),
                       "time_to_alert_s": round(hits[0]["t"] - f["start"], 2) if hits else None})
    def covered(e):
        return any(f["start"] <= e["t"] <= f["end"] + grace for f in flights)
    false = [e for e in says if not covered(e)]
    if duration is None:
        times = [e["t"] for e in events] + [x for f in flights for x in (f["start"], f["end"])]
        duration = (max(times) - min(times)) if times else 0.0
    hours = duration / 3600
    delays = sorted(r["time_to_alert_s"] for r in report if r["detected"])
    return {
        "flights": report,
        "detection_rate": round(sum(r["detected"] for r in report) / len(report), 3) if report else None,
        "median_time_to_alert_s": delays[len(delays) // 2] if delays else None,
        "false_callouts": len(false),
        "hours": round(hours, 3),
        "false_callouts_per_hour": round(len(false) / hours, 2) if hours > 0 else None,
    }

def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("capture"); ap.add_argument("truth")
    ap.add_argument("--grace", type=float, default=30.0, help="seconds after a flight that still count as it")
    ap.add_argument("--hours", type=float, help="session length, if not the span of the capture")
    ap.add_argument("--json", action="store_true")
    a = ap.parse_args(argv)
    with open(a.capture, encoding="utf-8", errors="replace") as c, open(a.truth, newline="") as t:
        result = measure(read_events(c), read_truth(csv.reader(t)), a.grace, a.hours * 3600 if a.hours else None)
    if a.json:
        print(json.dumps(result, indent=2)); return 0
    for f in result["flights"]:
        delay = f"{f['time_to_alert_s']} s" if f["detected"] else "MISSED"
        print(f"{f['label']:<24} {f['kind'] or 'any':<10} {delay}")
    print(f"Detection rate: {result['detection_rate']}")
    print(f"Median time to alert: {result['median_time_to_alert_s']} s")
    print(f"False callouts: {result['false_callouts']} in {result['hours']} h = {result['false_callouts_per_hour']} per hour")
    return 0

if __name__ == "__main__":
    sys.exit(main())
