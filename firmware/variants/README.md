# Board-specific C5 packages — 1.22.0

Use the [online installer](https://vale-solutions.github.io/SignalScout/) and
select your exact board, or download its universal offline HTML. Both installers
include all four C5 packages; the matching 1.22.0 NM-CYD-C5 package is in the parent
directory. A matching flash size does not identify the display or pinout.

| Package | Flash | Layout | Connection |
| --- | --- | --- | --- |
| `waveshare-c5-touch169` | 16 MB | Three images, factory app | Automatic download mode, with manual fallback |
| `waveshare-c5-lcd147` | 4 MB | Three images, factory app | BOOT + RESET download mode first |
| `headless-c5-mini` | 4 MB | Four images, including OTA initialization | BOOT + RESET download mode first |

Each directory contains the images, `flasher_args.json`, `SHA256SUMS.txt`,
`sdkconfig.board` and `build-info.json`. The latter records the exact source
revision and SDK configuration digest. The headless package uses the onboard LED;
external WS2812 LEDs require a custom source build.

Built with ESP-IDF 6.0.2 and the pinned toolchains described in
[Build SignalScout](../../docs/build.md). All three builds completed, and the
installer tests verify package selection, layout and write behavior with mock USB.
The three display-board packages use the latest stable personal-build baseline
(user-reported), without embedded custom wallpaper. The 1.47 and NM-CYD-C5 report
1.22.0 and the 1.69 reports 1.21.0. The
headless C5 Mini reports 1.21.0-headless and remains **experimental**, on standby
for hardware testing. Each package's build-info file records its source commit.

For manual flashing, use each package's own `flasher_args.json`. Do not substitute
the NM-CYD-C5 app or omit the headless Mini's `ota_data_initial.bin` at `0xF000`.
