# Signal profiles and revised firmware UI

This change is firmware source, not a replacement web mockup. It keeps the existing
analog/video, spectrum, control-link, Remote ID, calibration and alert engines.
No release images are regenerated and the firmware version is unchanged.

## Profiles and live readings

Profiles use exact signal type and MHz; the band is derived from that frequency and
receiver type. Nearby frequencies and different digital classifications no longer
merge. Names default blank and alarms default enabled. Historical peak strength,
first detection, most recent detection interval and timeline are retained separately
from volatile current strength. Repeated observations do not restart an interval.

Home and Signals use current, expiring readings, not historical peak values. The
Wi-Fi-shaped icon is a normalized receiver display scale, not a calibrated comparison
of power between different radios. Signals is sorted active/strongest first; inactive
types remain accessible and grey. Taps activate the type that was last drawn, not an
index re-sorted after the tap. Existing dedicated scanners are reused.

The existing `signal_log_v2` NVS layout is retained as a prefix, with append-only
preferences. Legacy records migrate with blank names and enabled alarms. Export to
SD is non-destructive: summary CSV and RID JSONL are exported without forgetting
profiles, alarm settings or timelines. The CSV is not a complete profile backup.
Clear/Forget are separate confirmation actions.

## Settings and safety

- Display retains existing controls and adds full/dim brightness using the board's
  actual backlight API, plus Dark/Amber/Graphite rendering for the shared UI.
- Detection includes existing alert/calibration options, bands, frequency range, timeout,
  enabled receiver groups and per-type colors. LTE frequency muting is still available
  through Advanced Alerts. **Bands** opens a per-band enable list (5.8 GHz video/analog
  scanning, 2.4 GHz control links/Remote ID). **Freq Range** and **Timeout Duration** open
  an exact-entry numeric popup (digits, Del, Save, Cancel; tap Min/Max to pick the field).
  The 5.8 GHz range is validated as 5362 <= min < max <= 5945 MHz (the sweep's channel
  table); the timeout as 3-120 s. Invalid entries show a toast and keep the old value. The
  range filters the 5 GHz sweep and log only; it does not apply to 2.4 GHz. It is separate
  from the alert-ignore ranges (Advanced Alerts), which only suppress alerts and are drawn
  as dashed brackets on the Home spectrum. The timeout default is now 5 s; a saved
  version-1 config holding the old 16 s default migrates once to 5 s (config version 2),
  any other saved value is kept.
- Shared header: dark grey, date and time (`MM-DD HH:MM`, separated by a space), battery
  icon (outline, level, percent, bolt while charging) or `USB` text when the board has no
  fuel gauge (the NM-CYD-C5 has none), and the page title under the date. Pages draw no
  title bar or Back arrow; a tap in the header's top-left corner still goes back.
- Signal Profile shows read-only rows (type, first/last detect, strength) as plain text and
  `Null` for unset values; Timeline is a plain list of `Spotted <time>` and ` Lost <time>`.
  Label/value rows draw their divider between the label and the value.
- Home shows the signal icon in white, centred and rotated 90 degrees clockwise, type bullets
  left of it (overflowing to its right) and nothing when no signal is present.
- Large UI state (profile live readings, the signal-list rows, the selected Remote ID
  contact) is heap-allocated on first use, not static, to keep BSS below the RF-dump guard.
- Storage limits stay within the firmware's bounded pools: up to 24 profiles and
  a shared pool of 48 timeline intervals. The per-profile limit is an upper bound,
  not a reservation of that many intervals for every profile. Persisted caps and
  saved-data layout are unchanged. The profile timeline view builds its roughly 5 KiB
  row/date buffer on the heap while drawn and frees it afterwards; if allocation
  fails it shows "Timeline unavailable: low memory". It is not static, because the
  ESP32-C5 RF-dump guard forbids BSS growth. The NVS usage readout
  describes onboard NVS entries, not the entire flash chip or an inserted SD card.
- With no eligible profile config, free heap and NVS capacity select conservative
  defaults. Existing legacy settings are not erased. A config read I/O failure uses
  temporary defaults without overwriting the unreadable config.
- Retention never guesses unknown dates. Automatic deletion additionally requires
  local clock approval each boot: tap the Clock page's current-time row, or adjust
  it locally. USB `TIME` invalidates that approval. This prevents an unauthenticated
  serial time change from immediately causing retention deletion.

### Export authorization and unauthorized-device policies

There is **no authenticated host/export transport** in this firmware. Ordinary USB
attachment cannot identify or authorize a host. Therefore remote `SCOUT LOG SAVE`
is rejected, authorized-device management is marked unavailable, and automatic
unauthorized-connection policies are explicitly shown as inactive. SD export remains
an intentional local UI action. Live serial diagnostics are not an authenticated
channel; this change does not claim to make physical USB access secure.

The independent saved policy toggles are Wipe Timelines, Wipe Names, Unauthorized
connection alarm, and Wipe Everything. All default OFF. Enabling a destructive
policy requires confirmation; saving it never executes it. Wipe Everything overrides
narrower wipe choices in the policy decision function. No USB-attach handler pretends
to enforce these policies. Name clearing zeros complete in-memory name buffers; it
is not a claim of forensic erasure of older flash/NVS copies.

Factory WIPE erases onboard NVS settings, profiles, RID history and calibration and
restarts. It does not erase firmware or removable SD archives. It has a separate
confirmation from configuring an automatic policy.

## Verification

Required host tests added to `check-firmware.yml`:

```
python tools/test_signal_profiles.py
python tools/test_profile_ui_runtime.py
python tools/test_profile_storage.py
python tools/test_profile_integration.py
python tools/test_signal_log_storage.py
```

The first three compile the actual firmware model/UI/persistence against platform
stubs and execute their C assertions. `--compile-only` is available when execution of
new native binaries is prohibited. A compile-only result is not a behavioral pass.
The Python integration checks are source contracts, not substitutes for C execution.
`test_navigation_runtime.py` now directly compiles the current navigation header and
checks the CYD, LCD 1.47, Touch 1.69 and T-Display geometries. Its former aggregate
harness copied obsolete v1 log fields and platform stubs; stateful profile/UI actions
are covered by `test_profile_ui_runtime.py`, and the existing required Rust/C suite
continues to cover RF algorithms. The old aggregate RF/UI handoff scenarios have not
all been ported one-for-one. All current host tests are required gates, and independent
Python tests run even when the Rust/C suite fails.

Hardware acceptance remains necessary: touch/BOOT navigation, names and confirmation
screens, live RF strength and timeout behavior, settings across reboot, storage-full
behavior, SD failure handling, and three display-board layouts. Full ESP-IDF matrix
builds and executable host assertions must be green before calling this complete.
