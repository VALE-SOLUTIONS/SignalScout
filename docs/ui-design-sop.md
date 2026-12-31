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

Keep chrome inside the rounded AA. Use a safe inset (~14–18 px). Square boxes jammed into the corner are clipped by the panel.

## Rendering rules

### Do

| Element | Method |
|---|---|
| Text | `cyd_label` / `cyd_label_overlay_row` with `CYD_FONT_SMALL` / `UI` / `TITLE` / `NUMBER` |
| Boxes / frames | `scout_apostle_box` (TL/BR **chamfer**) or solid 1 px round **frame** = outer round fill − inner round fill |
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

## Alerts vs chrome (behavior SOP)

Clicks and edge/threat flash track **live RF only**:

- Gate indicator hits with a short live window (~400 ms), not 16 s card ages
- Do not refresh `scout.scan.last_sync` from decoded video rows during hold
- Clear `scout_warning` soon after pulses stop
- Long “last seen” ages may remain on cards / Signal Log

## Simulator parity

- One source: `tools/offline-simulator/SignalScout-Offline-Simulator.html`
- Watch Apostle in sim = **HTML/CSS** chrome, not PNG embeds (unless real screenshots are requested)
- Signal colors on **text only** unless full chrome tint is explicitly asked
- After `render()` / DOM changes: `new Function` the inline script; null-check Apostle selectors

## Checklist before opening a UI PR

- [ ] Board and `CYD_W`×`CYD_H` identified
- [ ] Fillet / safe inset handled on 1.69
- [ ] No art stretch / glyph upscale
- [ ] Text uses Inter; boxes use chamfer or solid round frames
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
