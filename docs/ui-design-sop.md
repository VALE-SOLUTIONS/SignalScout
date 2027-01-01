# SignalScout UI design SOP

Standard operating procedure for on-glass UI and the HTML simulator that mirrors it. Follow this before changing firmware chrome, Apostle pages, or the offline/online simulator.

## Principles

1. **Native resolution first.** Read `CYD_W` / `CYD_H` for the board (`cyd_c5.h` + board Kconfig). Never invent a scale factor to force one board’s art onto another.
2. **OG look = procedural + Inter, not live SVG.** On-device UI is immediate-mode C (`cyd_fill` / `cyd_hline` / `cyd_vline` / `scout_round` / `scout_apostle_box`) plus the precomputed **4-bit alpha Inter** atlas (`cyd_font_smooth_*`). That is what looks “SVG-clean.”
3. **Apostle aesthetic without Apostle bitmaps when sizes disagree.** Match palette, chamfer boxes, header/status/lanes/footer structure with OG primitives. Do not stretch `art.bin`.
4. **Mock before flash.** For a new watch (or any new aspect) layout, show a **panel-sized** HTML/CSS mock in the Hermes preview pane, then implement and flash.
5. **Local flash ≠ land.** If asked to flash for testing and not touch the repo, leave the worktree dirty until an explicit commit/PR request.

## Board geometry (authoritative)

| Board (Kconfig) | `CYD_W`×`CYD_H` | Notes |
|---|---|---|
| LilyGO T-Display | 170×320 | Apostle `art.bin` native (SVG 172×320 → crop → 170×320) |
| Waveshare LCD 1.47 | 172×320 | Near Apostle native |
| Waveshare Touch 1.69 | **240×280** | ST7789V2; **not** Apostle art native |
| RockBase NM-CYD-C5 | 240×320 | Landscape-capable |
| LilyGO T-Dongle | 160×80 | Spectrum-only landscape glass |

### Waveshare 1.69 fillet (must account for)

From Waveshare **1.69inch LCD Module** specs:

| Spec | Value |
|---|---|
| Active area | 27.972 × 32.634 mm |
| Pixel pitch | **0.11655 mm** |
| Display R angle | **4-R5 mm** |
| Radius in pixels | 5 / 0.11655 ≈ **43 px** (`WATCH_PANEL_R`) |

Keep the outer page frame **4 px** from the visible screen edge on Home and all Apostle submenus (`WATCH_BEZEL_GAP`). Set its corner radius to `WATCH_PANEL_R - WATCH_BEZEL_GAP` (39 px) so the gap stays even around each corner. Keep content and touch targets at the existing **18 px** safe inset (`WATCH_SAFE`).

## Rendering rules

### Do

| Element | Method |
|---|---|
| Text | `cyd_label` / `cyd_label_overlay_row` with `CYD_FONT_SMALL` / `UI` / `TITLE` / `NUMBER` |
| Apostle boxes / frames | `cyd_watch_box` on the watch; `scout_apostle_box` for existing T-Display chrome. Keep the top-left and bottom-right chamfers. |
| Filled rounds | `scout_round` |
| Fills / lines | `cyd_fill`, `cyd_hline`, `cyd_vline` |
| Apostle palette | Header `#D38B35`, bg `#070B09`, amber `#FFB82E`, dim `#C58F43`, lane `#112019`, stroke `#77552A`, foot `#261F10` |
| Watch home | Native 240×280 draw (`cyd_apostle_home` TOUCH169 path); screen-space touch macros |

### Do not

- Stretch or nearest-neighbor scale `art.bin` (170×320) to fill 240×280
- 2× / N× Apostle glyph atlases on the watch (blocky and soft)
- Single-pixel arc polylines for outlines (inset jumps → gaps that look like dither)
- Runtime SVG or PNG framebuffers for chrome
- Ship a second full-screen 240×280 art pack unless flash budget is explicitly approved (~100–200+ KiB)

### Memory budget reminder

| Asset | Approx size | When |
|---|---|---|
| Inter atlas | ~129 KB source (already in display builds) | Always |
| Apostle `art.bin` | ~456 KB flash | T-Display / letterboxed secondary pages |
| Watch `voice.bin` | ~237 KB | Touch169 only |
| Procedural home chrome | Code only | Preferred on 1.69 |

Name the layer when talking “memory”: chip flash vs `scout` partition vs SRAM vs PSRAM.

## Layout rhythm (home / Apostle-style pages)

Use an **even vertical stack** — no packed top + empty mid-band + sparse lane guts.

Suggested watch home structure (240×280):

1. Safe inset from fillet
2. Header bar (VALE / SIGNALSCOUT) — text vertically centered
3. Small gap
4. Status banner — fill + chamfer stroke; label centered
5. Small gap
6. Four lanes — equal pitch; tag near top, value in remaining space (not floating in a void)
7. Small gap
8. Footer — centered hint text

Touch hit-tests must use the **same macros** as the draw path (`WATCH_HOME_LANE_*`), not leftover 170-wide art coordinates.

## UI hierarchy and names

This hierarchy describes the Waveshare Touch 1.69 Apostle UI. Other boards can use different controls or omit pages.

| Level | Name | Meaning |
|---|---|---|
| 0 | **Home / Monitor** | The root screen. Its four live **lanes** summarize the four signal types. |
| 1 | **Lane Page**, **Tool Page**, or **Settings Hub** | A lane page shows live data. A tool page serves a separate task. A hub opens setup pages. |
| 2 | **Subview**, **Detail Page**, or **Setup Page** | A subview changes presentation. A detail page opens one record. A setup page changes behavior. |
| 3 | **Action**, **Calibration Tool**, or **Confirmation** | A step inside a page. An action button is not a page. |
| Overlay | **Notices**, **Event**, **Receiver Fault** | An interruption on Home, not a lane or settings page. |

```text
Home / Monitor
├─ Analog Video                         Live lane page
│  ├─ Sweep / Waterfall                 Plot subviews; each can open full-screen
│  ├─ Analog Preview                   Can open full-screen when video is live
│  └─ Tune Channel                      Band / Channel or Frequency
├─ Digital Video                        Live lane page; same scan renderer as Analog Video
│  ├─ Signal identification             Frequency and identification confidence, not decoded digital video
│  └─ Sweep / Waterfall and Tune Channel Shared scan controls
├─ Control Links                        Live lane page
│  ├─ ELRS LoRa / Control Link          Metric card, not a separate page
│  ├─ 2.4 GHz Waterfall                 Plot within the page
│  └─ DJI OcuSync                       Metric card, not a separate page
├─ Remote ID                            Live lane page; Next selects another aircraft
│  └─ Remote ID Details                 RSSI, Fleet, Ignore, and Next actions
├─ Settings Hub                         Hold on quiet Home
│  ├─ Alerts                            Alert presets and advanced alerts
│  ├─ Display                           Includes Battery and Clock entries where available
│  ├─ Analog Video Settings
│  ├─ Digital Video Settings
│  ├─ Control Link Settings
│  ├─ Remote ID Settings
│  ├─ Calibration                       Analog, Digital, Control, and Remote ID tools
│  └─ Clock
├─ Spectrum                             Tool page
└─ Signal Log                           Tool page
   ├─ Time / Signal                   Two list modes; each opens a log entry detail
   └─ RID History                       Saved records, separate from the live Remote ID lane
```

The four signal entries under **Settings** configure detection or alerts. They do not open the live lane pages with the same names.
Spectrum and Signal Log are tool pages in the page cycle, not extra Home lanes.

### Shared screen parts

| Part | Name and rule |
|---|---|
| Outside the screen shape | **Panel corner mask**: black out pixels outside the glass radius. Do not add a curved border stroke. |
| Inset outer outline | **Page frame**: follow the glass curve at a 4 px inset. Keep the chamfers on interior Apostle boxes. |
| Top bar | **Header**: use the brand labels or a visible **Back** target on lane pages. |
| Bar under the header | **Title banner**: use the page name. Keep transient signal values in the content area. |
| Main area | **Content area**: use lanes, metric cards, setup rows, or a plot. A lane opens a page; a metric card does not. |
| Bottom bar | **Footer**: name only the actions or gestures available on that page. |

Name changes as `Parent → Page → Part`, for example `Home → Remote ID → Footer`. For screen-level changes, record the entry route and Back destination. For layout changes, verify each touch target against the pixels drawn. Keep full-screen media views free of menu chrome.

## Alerts vs chrome (behavior SOP)

Clicks and edge/threat flash track **live RF only**:

- Gate indicator hits with a short live window (~400 ms), not 16 s card ages
- Do not refresh `scout.scan.last_sync` from decoded video rows during hold
- Clear `scout_warning` soon after pulses stop
- Long “last seen” ages may remain on cards / Signal Log

## Simulator parity

See the [interactive theme preview](previews/signalscout-themes.html) for Classic Clean, Apostle, Phosphor (White, Green, Amber), and Cyberpunk. Open the HTML file in a browser to compare Home, Analog Video, and Settings. The Configurator’s **Themes** menu applies these styles to the simulator screen. The choice stays in the browser and is not written to the device. Keep both installer builds on the shared template.

- One source: `tools/offline-simulator/SignalScout-Offline-Simulator.html`
- Watch Apostle in sim = **HTML/CSS** chrome, not PNG embeds (unless real screenshots are requested)
- Signal colors on **text only** unless full chrome tint is explicitly asked
- After `render()` / DOM changes: `new Function` the inline script; null-check Apostle selectors

## Checklist before opening a UI PR

- [ ] Board and `CYD_W`×`CYD_H` identified
- [ ] Fillet / safe inset handled on 1.69
- [ ] No art stretch / glyph upscale
- [ ] Outer frame follows the bezel at 4 px; content keeps its safe inset
- [ ] Text uses Inter; interior Apostle boxes keep their chamfers
- [ ] Vertical rhythm even; lane text not sparse
- [ ] Touch targets match draw geometry
- [ ] 240×280 (or board-native) mock reviewed when layout changed
- [ ] Simulator updated only if glass parity was requested
- [ ] Flash verified on device when hardware was available

## Related docs

- Hardware table / flash budget / UI architecture: keep `docs/` + skill `esp32-firmware` references in sync when those change
- Apostle art generation: `firmware-src/components/cyd_c5/apostle/generate.cjs`
- Setup chrome reference implementation: `scout_apostle_setup_chrome` / `scout_apostle_box` in `scout_alerts.h`
- Vendor: [Waveshare ESP32-C5-Touch-LCD-1.69](https://docs.waveshare.com/ESP32-C5-Touch-LCD-1.69), [1.69inch LCD Module](https://www.waveshare.com/wiki/1.69inch_LCD_Module) (AA / R-angle table)

## Waveshare 1.69: main screen and warnings

- **One main screen** for Home and live analog video: header (scan or video frequency), waterfall, band limits with signal bars between them, video window, then `Signals` / `Logs` / `Settings`. Without video, one waterfall fills the space down to the band limits and signal bars, with anything else received tagged on it. When analog video is found it replaces the waterfall by itself, and the screen returns to scanning every band when the signal is gone. There is no separate video page in the swipe cycle and no Auto / Continue button. Tap the header frequency to tune by hand.
- The waterfall is the default plot and carries no label. Warnings flash over it. The signal bars replace LQ / RSSI text; tapping them shows the numbers.
- **While video is showing, the radio stays on that channel:** digital, control-link and Remote ID detection pause.
- **Warnings and popups** all use the one plate in `scout_nerv.h` (NOTICE, CAUTION, ALERT, WARNING, EMERGENCY). Do not add another pill, toast box or marker.
- **Full-screen video:** one tap goes back, a double tap saves a screenshot; a line along the bottom of the picture says so. Taps are sampled every 8 ms so fast, hurried ones count, and extra taps just after a double are ignored. The 1.69 has no SD card slot, so the line reads `NO SD - KEPT ON WATCH` and the screenshot goes to the `shots` flash partition (`partitions-watch169.csv`) and come off over USB with `tools/watch_shots.py`.
- **Home waterfall:** shows 2.4 GHz while control links are scanned and 5 GHz otherwise (Remote ID gives no samples, so the last view holds). Each band keeps its own history in PSRAM across band, page and video changes; the limits under it name the band.
- **Scan turn (watch):** analog (all channels), digital (all slices), control links, digital from 5350 MHz up, analog on the busiest channels, Remote ID. The first half is the old turn; the second only adds checks. ELRS uses wide looks (`scout_wideband.h`): one 20 MHz capture, the three busiest hop channels decoded, strongest first. Bench checks: `SCOUT ELRSTEST` (synthetic signals) and `tools/watch_scan_test.py` (turn timings).
- **Themes:** chosen in the flasher, written as seven colours into the options record (`device_options.h`); `scout_theme.h` shades the rest. No record colours: watch is Apostle, other boards stock. Write UI colours with `CYD_RGB` using a value listed in `scout_theme.h`, or they will not follow the theme; signal-type and warning colours stay fixed.
