# Field test

Three numbers decide whether anyone trusts a detector. This folder measures them from a real outing:

| Number | Meaning |
|---|---|
| Detection rate | Share of flights that got a callout |
| Time to alert | Seconds from the drone going on air to the first callout |
| False callouts per hour | Callouts while no drone was up |

## 1. Record

Connect the board by USB and save its serial output with the computer's time on every line:

```sh
python3 -m pip install pyserial
python3 tools/field-test/capture.py /dev/ttyACM0 capture.txt     # Windows: COM5
```

The firmware prints one line each time an alert starts, stops or is spoken, for example
`SCOUT ALERT say kind=analog key=5806 level=2 t_us=6500000`. Levels are 1 possible, 2 likely,
3 in close proximity, 4 contact imminent. Signal mutes print `SCOUT ALERT hush`.

## 2. Write down the truth

While flying, note when each drone went on air and off again, in Unix seconds from the same computer
(or a phone synced to it), in `truth.csv`:

```csv
start,end,kind,label
1733950000,1733950120,analog,FPV pass at 300 m
1733950600,1733950900,remote_id,Mini 3 at 500 m
```

`kind` is optional: `analog`, `digital`, `control` or `remote_id`. With it, only that kind of
callout counts as detecting the flight.

## 3. Score

```sh
python3 tools/field-test/metrics.py capture.txt truth.csv            # add --json for a file
```

A callout counts for a flight from its start until 30 s after its end (`--grace`). A callout of
another kind during a flight is not credited to it, and is not a false alarm either, since a drone
was up. Run a quiet session with no flights to measure false callouts on their own; pass `--hours`
if the capture does not span the whole session.

Test: `python3 tools/field-test/test_metrics.py`.
