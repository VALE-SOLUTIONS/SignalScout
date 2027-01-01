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
  actual backlight API, for the shared UI. There is no firmware colour-scheme control; theming is the
  simulator/configurator Themes menu.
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
  version-1 config holding the old 16 s default migrates once to 5 s (config version 2; version 3 adds the entries-per-profile migration below),
  any other saved value is kept.
- Shared header: dark grey, date and time (`MM-DD HH:MM`, separated by a space), battery
  icon (outline, level, percent, bolt while charging) or `USB` text when the board has no
  fuel gauge (the NM-CYD-C5 has none), and on its second line the page title. Home shows
  the version number there. Every other page shows a **back arrow** (shaft and chevron)
  at the left with the page or menu title beside it in the **small font**. The arrow's
  tap area is the top-left corner of the header (x < 66 px, y < 34 px, 34 px tall) and
  uses each page's existing Back logic: scanners go back to Signals, sub-pages to their
  parent, Settings to Home. Pages draw no title bar or Back button of their own. BOOT-only
  boards navigate by button and are unchanged. The simulator draws the same arrow with the
  smaller title; its tap area is at least 24 px tall and the bench **Back (swipe left)**
  button still works.
- Signal Profile shows read-only rows (type, first/last detect, strength) as plain text and
  `Null` for unset values; Timeline is a plain list of `Spotted`/` Lost` label/value rows (see Timeline rows below).
  Label/value rows draw their divider between the label and the value.
- Home shows the signal icon in white, centred and rotated 90 degrees clockwise, a coloured
  bullet **and type name** for each detected type left of it (overflowing to its right), and
  under the icon the raw strength of the strongest current signal, formatted exactly like
  Signal Profile's Highest Strength (`+30 dB above floor`, `-50 dBm`, `Null` without a
  level). Nothing is drawn when no signal is present. Narrow screens shorten each name
  down a ladder and use the longest rung that fits beside the icon (never overlapping it
  or the screen edge). Signals lists each type's current raw strength in the same format
  next to its strength icon (under the name on narrow screens); inactive types show a
  grey `Null`.

  | Type (firmware name) | Full | 3-letter words | Initials |
  | --- | --- | --- | --- |
  | Analog video | Analog video | Ana Vid | AV |
  | Digital signal | Digital signal | Dig Sig | DS |
  | Likely DJI O4 | Likely DJI O4 | Lik DJI O4 | LDO |
  | Likely Avatar | Likely Avatar | Lik Ava | LA |
  | Likely ExpressLRS | Likely ExpressLRS | Lik Exp | LE |
  | Likely DJI control | Likely DJI control | Lik DJI Con | LDC |
  | Remote ID / Wi-Fi | Remote ID / Wi-Fi | Rem ID Wi Fi | RIWF |
  | Remote ID / Bluetooth | Remote ID / Bluetooth | Rem ID Blu | RIB |
  | DJI-like link | DJI-like link | DJI Lik Lin | DLL |
  | Drone name match | Drone name match | Dro Nam Mat | DNM |

  Words split at spaces, `/` and `-`; a single-word name goes name, first three letters,
  first letter (`Digital`, `Dig`, `D`). All ten forms are unique at every rung (no
  collisions, so no disambiguation is needed; a test checks this). The simulator's own
  type names use the same ladder (`Analog Video`, `Ana Vid`, `AV`). The firmware builds each
  rung on the stack from `scout_log_names`, with no table and no static storage.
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

Factory WIPE erases onboard NVS settings, profiles, RID history, calibration and the
authorized-device registry (it erases the whole NVS partition) and restarts. It does not
erase firmware or removable SD archives. It has a separate confirmation from configuring
an automatic policy. The Wipe Everything policy is unchanged: still inactive, still not
enforced.

### Authorized Devices (Settings > Security)

Security's **Authorized Devices** row (value `n / 8`) opens a list of the registered
devices, each as `label  #XXXX` (the last 16 bits of the device id). Tap one for its page:
label, full 8-hex device id, Added, Last Seen (`Null` until a device has been seen) and
**Remove**, which asks `Remove <label>?` with Cancel/Remove. **Remove All Devices**
asks `Remove all N devices?`. An empty registry shows `Null` / `No authorized devices`.
The list scrolls and pages like the other lists and works with the button-only boards
(next-row, select, Back), and the page states that exports stay blocked until an
authenticated transport exists.

**This is a registry and its management UI only. There is no pairing and no enforcement.**
The firmware still has no authenticated transport (`scout_authenticated_export_available()`
is false) and USB attach cannot identify a host, so nothing adds devices outside tests
and nothing is allowed or denied on the basis of this list. A real mechanism would need
at least: an authenticated, encrypted host link (for example a challenge-response
over BLE/Wi-Fi/USB with a per-device key created at pairing and never stored in this
registry), a local on-device pairing confirmation, replay protection and key revocation
on Remove, a host-side identity to hash into the opaque id, and a decision on what an
unrecognised host triggers (the unauthorized-connection policies).

Data model (`scout_auth_devices.h`, no static storage): 8 entries x 28 bytes (opaque
non-zero 32-bit id, added and last-seen UTC seconds, 16-byte label) plus a 4-byte header
(magic, version 1, count) = 228 bytes, kept as one NVS blob `auth_dev_v1` in the `cyd`
namespace. APIs: `scout_auth_init`, `scout_auth_hash` (FNV-1a of a public identifier;
an opaque id, never a secret), `scout_auth_add` (added / duplicate / full / invalid),
`scout_auth_find`, `scout_auth_remove`, `scout_auth_remove_all`, `scout_auth_touch`,
`scout_auth_valid`; `scout_auth_load` / `scout_auth_save` in `scout_profile_storage.h`.
A missing key is an empty registry; a blob with the wrong size, magic, version, count,
unterminated label or duplicate id also reads as empty (reported as bad) and is replaced
only when the user changes the list. No config blob changed, so no migration of existing
data is needed; a future registry version would read as empty rather than be misparsed.
**BSS: 0 bytes added.** The registry is copied from NVS onto the caller's stack
(228 bytes, plus about 230 bytes of stack in the settings row builder) on each draw or
tap, never held statically, so the RF-dump guard margin is unchanged. The simulator keeps
the same registry (max 8) in its saved settings and adds a clearly labelled **Simulate
pairing (demo only)** bench button that adds demo devices so the page can be exercised.

## Verification

Required host tests added to `check-firmware.yml`:

```
python tools/test_signal_profiles.py
python tools/test_profile_ui_runtime.py
python tools/test_ui_video_features.py
python tools/test_profile_storage.py
python tools/test_profile_integration.py
python tools/test_auth_devices.py
python tools/test_signal_log_storage.py
```

`test_profile_integration.py` also checks that `scout_row_t` has exactly one typedef in
the firmware tree and that it includes the `plain` field: the host harnesses stub this
type, so a second, older copy in another header compiled locally but failed in the real
build. The generated C harness is compiled with `-Wall -Werror=misleading-indentation`.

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

## Timeline entries, Time list and layout revision

- **Entries per profile.** The default is now **16** (8 on low-memory boards), never 2. The old
  default of 2 evicted a profile's oldest entry at every detection from the third on, so
  the Time list looked like one entry hopping to the top. Validation (1-48) and the Storage steps
  (2, 4, 8, 16, 48) are unchanged. The saved config is version 3; a saved version 1 or 2
  config whose entries-per-profile equals the old default 2 migrates once to 16. Any other saved
  value is kept (an explicit 2 saved at version 3 is kept too). Note that a version-2 config
  with a deliberate 2 cannot be told apart from the old default and migrates as well.
- **When an entry is made.** A new Spotted/Lost entry is opened by the first detection after
  the previous one was closed. An entry closes when the type has not been heard for the Detection
  Timeout (`scout_log_expire`, closing at last-seen + timeout). A gap shorter than the timeout
  does not make a new entry; a gap of exactly the timeout does. The receiver-side "lost"
  hints (analog sync loss after 3 s, ELRS/DJI link age, a digital hit changing) now go through
  `scout_log_lost_timeout`, which ignores them until the timeout has passed since the last
  detection, so no path closes an entry early. Remote ID already honored the timeout.
- **Pool.** One shared pool of 48 intervals (static, unchanged). It evicts the globally oldest
  interval only when it is full; the per-profile limit prunes that profile's oldest first.
  Storage shows one total, `used / min(profiles x entries per profile, 48)`. Raising entries
  per profile beyond what the pool can hold is not blocked (that would forbid the defaults);
  a toast "Shared pool holds 48 entries total" appears and the shown total is capped at 48.
  The pool is not sized from the settings: that would grow BSS, which the RF-dump guard forbids.
- **Time is a view.** Time rows (the Logs toggle reads **Time | Signal**; the internal `SCOUT_LOG_MODE_CHRONO` name and the saved value are unchanged) and a profile's Timeline are both built on demand from the
  same interval records (`scout_log_build_rows`, `scout_log_profile_intervals`); the row buffer
  is transient (heap while the list is open) and never written by anything else, so Forget and
  per-profile limits show identically in both. Row count equals the sum of the timeline lengths.
  Kept on purpose (not derivable without data loss): a profile's `first`, peak `strength`,
  name and alarm, and its `last_start`/`last_end`/`open_interval` cache. The newest interval can
  be pruned or evicted while the profile still has to report when it was last seen (Signal mode,
  retention, CSV export), and the persisted layout would change. The legacy
  `SCOUT_LOG_CAPACITY` alias for the pool size stays for the "Log full" text.
- **Home layout.** The raw strength readout is centred directly under the icon's drawn bottom
  edge (2 px gap). Type labels form a tight column (12 px lines) on each side, vertically
  centred on the icon and never taller than its drawn extent; overflow goes to the right
  column, then the abbreviation ladder applies, and labels beyond what fits are not drawn
  (the Signals menu lists all ten).
- **Signals menu.** Each row's strength icon is rotated 90 degrees clockwise (same as Home) with
  the raw strength directly beneath it (inactive: grey `Null`). The row is as tall as icon + text
  need (34 px card at the narrow pitch). When the text is wider than the row allows, the unit is
  cut to ` dB`; the readout is right-clamped under the icon rather than overlapping the name.
- **Timeline rows** use the Signal Profile label/value row: name left, time right, divider from
  just after the name to just before the value, value greyer. When name + value + the minimum
  divider do not fit, the divider is dropped and the value goes on a second line, indented 8 px
  beyond the name's indent (the ` Lost` name keeps its one-character indent, and its value is
  indented further still). All rows share one pitch tall enough for two lines, so scrolling and
  hit-testing are unchanged. The same indent applies to stacked values in the profile view.

## Analog channel, header signals, alert marker, Live Video and video background

These are one UI batch, implemented in `scout_profile_ui.h`, `scout_video_bg.h`, `cyd_ui.h`, `scout_alerts.h`,
`scout_navigation.h` and mirrored in the offline simulator.

- **Home analog label.** While Analog Video is detected its label carries the band/channel of the analog scan page's
  table (`scout_channels`: R4, A6, ...): `Analog video: R4`. The abbreviation ladder (full name, 3-letter words, initials)
  is applied to the name part only, so the channel is on every rung (`Ana Vid: R4`, `AV: R4`). In a column too narrow
  even for `AV: R4` the plain ladder label is drawn instead of text over the icon. A frequency with no channel name
  (a custom manual frequency) and every other type show no suffix. (The firmware type name is `Analog video`; the
  simulator's is `Analog Video`.)
- **Header centre (every page).** Between the date/time and the battery, the two strongest *current* types, strongest
  first, in the small font and each type's colour, at the longest ladder rung that fits both; if both do not fit, the
  strongest alone; if not even that fits (100 px wide with a battery gauge) nothing. Idle: nothing. The header repaints when
  the top-two set changes, not only each second. Measured against the date/time and battery extents, so it cannot overlap
  them at 100, 160 or 240 px.
- **Alert marker (Home).** While an alert is active (`scout_warning.at` within the last 10 s; a continuing detection keeps
  refreshing it) the strength icon moves left by half the exclamation point's width plus gap and an exclamation point is
  drawn on its right (the type labels and the raw readout follow). Its colour steps through the colours of the currently
  detected types, one colour per 500 ms (at most 2 colour changes a second, below the 3 Hz photosensitivity limit); one type,
  or none, is a steady colour. Home is redrawn only when the alert starts/ends or the colour step changes. When the
  alert ends the icon is recentred.
- **Live Video button (Home).** A 96 px button (`Live Video`, `Live` when narrower) in a slot that is **always reserved**
  between the icon area and the Signals button, drawn only while Analog Video is detected, so nothing moves when it appears.
  The Signals button and its notch are unchanged. Tap (`SCOUT_NAV_LIVE_VIDEO`) or, on button-only boards, BOOT focus
  (Signals, Logs, Settings, then Live Video; the long press opens it) jumps to the analog video display; Back returns to
  Home. A tap on the empty slot opens the Spectrum like the rest of that area. Screens without room for the slot (32 px
  buttons and 70 px between the header and the Signals row are required, so landscape on the 172 px panels) have no
  Live Video button.
- **Video background.** When analog video has been decoded into the existing PSRAM picture (`sv_picture`, the video
  decoder's own buffer) and is recent (16 s), the page **body** background (the plain fill below the header) shows that
  picture, stretched over the body and dimmed to 38 %, on every page except the scanner's own video page, Spectrum, Bench and
  Signal Calibration. The shared header and every button, row, card, icon and other widget are drawn exactly as before on
  top: body fills go through one helper (`scout_body_fill` / `scout_strip`), widgets are never touched. Wallpaper
  takes precedence. **Capability gate:** `sv_picture != NULL`, which only boards with PSRAM allocate, so the Waveshare 1.47
  (no PSRAM, no fullscreen video) never shows it, never lists the setting and never changes a pixel. **Settings > Display >
  Video background** On/Off (default On where supported; NVS key `vbg_off`).
  *Refresh:* the picture is sampled each time a page is drawn (no periodic whole-page redraw, so the RF/scan path and touch
  handling are not slowed); the background therefore updates when the page redraws, it is not a live animation.
- **Readability plaques.** Text drawn straight on the body background (no button, plaque or row box of its own) gets a
  solid dark rounded plaque with 2 px padding around the measured text, clipped to the screen and kept out of the header,
  only while the video background is active. It is one helper: `cyd_label` is routed through `scout_label()`
  (`scout_video_bg.h`), which adds the plaque when the label's background colour is the page body colour; labels streamed
  into background strips use the same rectangle (`scout_plaque_rect`). Text on buttons, plaques and the header is unchanged and
  with the video background off every call is exactly `cyd_label`.
- **Memory.** No new static BSS/DATA and no new buffers: 10 bytes of state added to `scout_cold` (LP SRAM on no-PSRAM
  boards, empty attribute with PSRAM): body colour (2), header signature (2), video-background-off (1), flash step (1) and
  three flags (3). The picture buffer is the decoder's (PSRAM, allocated once, never freed, written and drawn on the same task).
- **Time list.** Logs > Time lists every recorded interval (up to the 48-entry pool) as its own card; nothing is condensed.
  It scrolls by touch drag, BOOT focus or the scrollbar, the hit test is `scout_log_row_at` (correct under scroll, gaps
  between cards ignored) and the last entry is reachable. The simulator no longer lets flex shrink the cards.
- **Tests.** `tools/test_ui_video_features.py` (host C against the real headers), the contract tests in
  `tools/test_profile_integration.py` (the old mode name appears nowhere user-visible, no new static data, wiring) and
  `tools/offline-simulator/test_ui_controls.py` (`VideoFeatures`).
