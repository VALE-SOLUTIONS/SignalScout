# SignalScout source

This directory contains SignalScout's ESP-IDF firmware source: the C/Rust scanner, UI, alerts, display drivers and C5 board configurations. The receive-only RF backend derives from ESPsoup; its original credits, license and notices are retained.

The folder was renamed from `espsoup/` to `firmware-src/` on `main` for clarity. Release v1.21.0 and earlier tags keep their original `espsoup/` layout. Ready-to-flash binaries are in [`../firmware/`](../firmware/).

See the [project README](../README.md), [scanner guide](../docs/scanner.md), and [validation record](../docs/validation.md). The original upstream description is preserved in [README-ESPsoup.md](README-ESPsoup.md).

## Build with ESP-IDF 6.0.2

Run from this directory after activating the SDK:

```powershell
idf.py -B build-scout -DIDF_TARGET=esp32c5 -DSDKCONFIG=build-scout/sdkconfig "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.esp32c5;sdkconfig.defaults.cyd-c5" build
```

Flash the bootloader, partition table and app when replacing the old dual-app image. See [installation](../docs/scanner.md#installation-and-recovery); an app-only update leaves the old partition layout.

## Host test

From this directory with a host C compiler:

```sh
cc -std=c11 -O2 tests/scout/test_scout.c -lm -o test_scout
./test_scout
```

Keep assertions enabled: do not compile this test with `NDEBUG`.
