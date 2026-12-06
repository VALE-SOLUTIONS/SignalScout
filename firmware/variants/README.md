# Board-specific C5 packages

Use the [online installer](https://vale-solutions.github.io/SignalScout/) and
select your exact board, or download its universal offline HTML. Both installers
include all four C5 packages; the original NM-CYD-C5 release remains in the parent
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
The Waveshare C5 Touch LCD 1.69 and C5 LCD 1.47 builds are **tested** on hardware
(user confirmed on 5 December 2026). The headless C5 Mini remains **experimental**;
hardware testing is pending.

For manual flashing, use each package's own `flasher_args.json`. Do not substitute
the NM-CYD-C5 app or omit the headless Mini's `ota_data_initial.bin` at `0xF000`.
