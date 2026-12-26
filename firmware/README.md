# Firmware images

**SignalScout 1.28.2** rebuilds the three display-board packages with improved live DJI Mini 3 / O2
detection sensitivity and DRF-SR multi-signal Bayesian drone fusion. The headless package is unchanged
from 1.21.0. No package embeds a private wallpaper. [Release notes](../docs/releases/v1.28.2.md).

The three display boards are labeled Stable (user-reported).
Headless reports 1.21.0-headless and remains Experimental. Hardware verification
of each exact rebuild is separate from the user's stable-build designation.

Use the [online installer](https://vale-solutions.github.io/SignalScout/) or its
[offline download](https://vale-solutions.github.io/SignalScout/SignalScout-1.28.2-Offline-Flasher.html)
and select the exact board. Both modes contain these same packages.

| Board | Directory | Flash |
| --- | --- | --- |
| RockBase NM-CYD-C5 | This directory | 16 MB |
| Waveshare C5 Touch LCD 1.69 | `variants/waveshare-c5-touch169` | 16 MB |
| Waveshare C5 LCD 1.47 | `variants/waveshare-c5-lcd147` | 4 MB |
| NiceMCU C5 Mini (headless) | `variants/headless-c5-mini` | 4 MB |

Every package includes `build-info.json`, `flasher_args.json`, `SHA256SUMS.txt`
and the exact SDK configuration (`sdkconfig.scout` here, `sdkconfig.board` in the
variant folders). `build-info.json` names the source commit of each package.

The display boards write bootloader at `0x2000`, partition table at `0x8000`, and
application at `0x20000`. Headless also requires `ota_data_initial.bin` at `0xF000`.
Use the complete package for first installation, or its own verified app/layout
for an app-only update. A full-chip erase is not part of the normal installer.

Private embedded images are absent. Optional SD wallpapers still work;
`WALLPAPER OFF` disables them and saves the setting. The connected CYD and watch
were write-verified and boot-checked on earlier packages; the 1.28.2 packages are build-checked and await hardware verification.

`hardware-validation.json` retains exact historical confirmation hashes. The
current Stable label follows the user's requested personal-build designation;
changing an image no longer automatically relabels it Testing pending.

[Build instructions](../docs/build.md) · [Browser installer](../tools/offline-flasher)
