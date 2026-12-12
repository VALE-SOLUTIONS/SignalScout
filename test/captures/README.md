# Real-capture regression corpus (A13)

Drop golden frames / IQ / CSV here. One folder per source:

- `analog/` — known Raceband channels, sync present
- `digital/` — O4 / HDZero / Walksnail centre frequencies
- `control/` — ELRS / DJI control hops
- `rid/` — Remote ID packets with known serials
- `negative/` — Wi-Fi, LTE, camera noise that must NOT alert

A host runner (future) feeds these into the same DSP the firmware uses
and checks that the serial log matches the expected alerts. No captures
yet; the layout is ready.
