# Firmware images

The standard release is **SignalScout 1.19.0**, built for the RockBase NM-CYD-C5
with ESP32-C5, 16 MB flash and 8 MB PSRAM. The
[online installer](https://vale-solutions.github.io/SignalScout/) loads the
currently hosted firmware, while the [offline installer](https://github.com/VALE-SOLUTIONS/SignalScout/releases/latest/download/SignalScout-Offline-Flasher.html)
bundles all three images.

These installers list the C5 family, but install the **NM-CYD-C5 image only**.
Waveshare C5 Touch LCD 1.69, Waveshare C5 LCD 1.47 and Headless C5 Mini need
board-specific source builds. [C5 board comparison](https://github.com/VALE-SOLUTIONS/SignalScout/wiki/Board-Variants).

| File | Flash address |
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
