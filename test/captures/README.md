# Real-capture regression corpus (A13)

Drop golden frames / IQ / CSV here. One folder per source:

- `analog/` — known Raceband channels, sync present
- `digital/` — O4 / HDZero / Walksnail centre frequencies
- `control/` — ELRS / DJI control hops
- `rid/` — Remote ID packets with known serials
- `negative/` — Wi-Fi, LTE, camera noise that must NOT alert

`digital/` and `control/` hold real RFUAV-derived captures that the host tests
(`tools/test_rust.sh`) replay through the same Rust DSP the firmware uses; each
folder's README gives the source, license and changes. The other folders are
still empty.
