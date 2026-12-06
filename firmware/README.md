# Firmware images

The universal **installer release is 1.20.1**. Its [release notes](../docs/releases/v1.20.1.md)
list the board packages and their actual firmware versions. The working firmware
bytes have not been rebuilt or renumbered for this installer release.

The standard release is **SignalScout 1.19.0**, built for the RockBase NM-CYD-C5
with ESP32-C5, 16 MB flash and 8 MB PSRAM. The
[online installer](https://vale-solutions.github.io/SignalScout/) loads the
selected board's firmware. Its download link saves a self-contained
[offline installer](https://vale-solutions.github.io/SignalScout/SignalScout-Offline-Flasher.html)
with all four C5 packages.

Choose the exact board model before connecting. The NM-CYD-C5 package below is
the unchanged 1.19.0 release; the other three board packages are in
[`variants/`](variants), each with its own images, flash arguments, checksums,
saved SDK configuration and source revision. [C5 board comparison](https://github.com/VALE-SOLUTIONS/SignalScout/wiki/Board-Variants).

| NM-CYD-C5 file | Flash address |
|---|---|
| `bootloader/bootloader.bin` | `0x2000` |
| `partition_table/partition-table.bin` | `0x8000` |
| `signal_scout.bin` | `0x20000` |

For manual installation on a stock board, write all three images.
On a board with the verified standalone Scout partition map, write only
the app at `0x20000` for a firmware update. `flasher_args.json` lists the
offsets and flash settings. `SHA256SUMS.txt` covers the three binaries.

See the [scanner guide](../docs/scanner.md#installation-and-recovery) for backup,
download mode, and recovery.

See the [build guide](../docs/build.md) for the source and exact release configuration.

The two Waveshare packages use the same offsets with their board-specific
applications and bootloaders. The headless Mini uses a two-slot OTA partition map
and also needs `ota_data_initial.bin` at `0xF000`. Use its `flasher_args.json`,
or let either universal browser installer write the complete package.

The Waveshare C5 Touch LCD 1.69 and C5 LCD 1.47 builds are **tested** on hardware,
as confirmed by the user on 5 December 2026. The headless Mini remains
**experimental**, pending its hardware testing.

`hardware-validation.json` records the exact image hashes covered by hardware
confirmation. Changing any image in a display-board package makes the installer
show **Testing pending** until that package is confirmed. Build and browser tests
never promote a package to Tested.
