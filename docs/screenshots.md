# SignalScout 1.21 Screenshot Gallery

Actual 1.21.0 firmware UI rendered from its C drawing code with demo signals; not a live RF measurement. Screens are produced by the actual released drawing functions and font renderer with each board's published SDK configuration. No personal wallpapers are included.

For how to design new glass (native resolution, Inter fonts, Apostle aesthetic without stretching art): **[UI design SOP](ui-design-sop.md)**.

## RockBase NM-CYD-C5 — 240 × 320

| Main Menu | Settings | Display | Alerts |
| --- | --- | --- | --- |
| <img src="img/1.21.0/nm-cyd-c5/scout-menu.png" width="172" alt="RockBase NM-CYD-C5: 1.21 Main Menu"> | <img src="img/1.21.0/nm-cyd-c5/scout-settings.png" width="172" alt="RockBase NM-CYD-C5: 1.21 Settings"> | <img src="img/1.21.0/nm-cyd-c5/scout-display.png" width="172" alt="RockBase NM-CYD-C5: 1.21 Display"> | <img src="img/1.21.0/nm-cyd-c5/scout-alerts.png" width="172" alt="RockBase NM-CYD-C5: 1.21 Alerts"> |

[Image hashes and capture provenance](img/1.21.0/nm-cyd-c5/screenshots.json).

## Waveshare C5 Touch LCD 1.69 — 240 × 280

| Main Menu | Settings | Display | Alerts |
| --- | --- | --- | --- |
| <img src="img/1.21.0/waveshare-c5-touch169/scout-menu.png" width="172" alt="Waveshare C5 Touch LCD 1.69: 1.21 Main Menu"> | <img src="img/1.21.0/waveshare-c5-touch169/scout-settings.png" width="172" alt="Waveshare C5 Touch LCD 1.69: 1.21 Settings"> | <img src="img/1.21.0/waveshare-c5-touch169/scout-display.png" width="172" alt="Waveshare C5 Touch LCD 1.69: 1.21 Display"> | <img src="img/1.21.0/waveshare-c5-touch169/scout-alerts.png" width="172" alt="Waveshare C5 Touch LCD 1.69: 1.21 Alerts"> |

![1.69 Alerts second page](img/1.21.0/waveshare-c5-touch169/scout-alerts-more.png)

[Image hashes and capture provenance](img/1.21.0/waveshare-c5-touch169/screenshots.json).

## Waveshare C5 LCD 1.47 — 172 × 320

| Main Menu | Video | Control links | Signal Log |
| --- | --- | --- | --- |
| <img src="img/1.21.0/waveshare-c5-lcd147/scout-menu.png" width="172" alt="Waveshare C5 LCD 1.47: 1.21 Main Menu"> | <img src="img/1.21.0/waveshare-c5-lcd147/scout-video-found.png" width="172" alt="Waveshare C5 LCD 1.47: 1.21 Video"> | <img src="img/1.21.0/waveshare-c5-lcd147/scout-control.png" width="172" alt="Waveshare C5 LCD 1.47: 1.21 Control links"> | <img src="img/1.21.0/waveshare-c5-lcd147/scout-signal-log.png" width="172" alt="Waveshare C5 LCD 1.47: 1.21 Signal Log"> |

This board uses BOOT or an optional encoder. Settings pages need touch and are not reachable through its normal controls. Its narrow labels are shown exactly as 1.21 renders them.

[Image hashes and capture provenance](img/1.21.0/waveshare-c5-lcd147/screenshots.json).

## Scanner and utility screens — NM-CYD-C5

### Scanning and video

![scanning](img/1.21.0/nm-cyd-c5/scout-scanning.png)

![checking](img/1.21.0/nm-cyd-c5/scout-checking.png)

![video found](img/1.21.0/nm-cyd-c5/scout-video-found.png)

![sync lost](img/1.21.0/nm-cyd-c5/scout-sync-lost.png)

![rechecking](img/1.21.0/nm-cyd-c5/scout-rechecking.png)

### Tuning and graphs

![tune channel](img/1.21.0/nm-cyd-c5/scout-tune-channel.png)

![tune frequency](img/1.21.0/nm-cyd-c5/scout-tune-frequency.png)

![spectrum](img/1.21.0/nm-cyd-c5/scout-spectrum.png)

![full waterfall](img/1.21.0/nm-cyd-c5/scout-full-waterfall.png)

![full sweep](img/1.21.0/nm-cyd-c5/scout-full-sweep.png)

### Results and logs

![all results](img/1.21.0/nm-cyd-c5/scout-all-results.png)

![control](img/1.21.0/nm-cyd-c5/scout-control.png)

![all remote result](img/1.21.0/nm-cyd-c5/scout-all-remote-result.png)

![signal log](img/1.21.0/nm-cyd-c5/scout-signal-log.png)

![signal details](img/1.21.0/nm-cyd-c5/scout-signal-details.png)

### Settings and calibration

![start page](img/1.21.0/nm-cyd-c5/scout-start-page.png)

![analog settings](img/1.21.0/nm-cyd-c5/scout-analog-settings.png)

![calibration](img/1.21.0/nm-cyd-c5/scout-calibration.png)

![analog calibration](img/1.21.0/nm-cyd-c5/scout-analog-calibration.png)

![rid calibration](img/1.21.0/nm-cyd-c5/scout-rid-calibration.png)

## Landscape

![1.21 Main Menu in landscape](img/1.21.0/nm-cyd-c5/scout-menu-landscape.png)

![1.21 Settings hub in landscape](img/1.21.0/nm-cyd-c5/scout-settings-landscape.png)

![1.21 Display list in landscape](img/1.21.0/nm-cyd-c5/scout-display-landscape.png)

## Universal flashers

Actual screenshots of the published 1.21 online page and matching offline HTML. All four board selections were captured with no USB device connected.

![Online flasher with CYD selected](img/1.21.0/installers/online-nm-cyd-c5.png)

![Offline flasher with Waveshare watch selected](img/1.21.0/installers/offline-waveshare-c5-touch169.png)

[All flasher capture hashes](img/1.21.0/installers/screenshots.json).

## A quad flies in — walkthrough

The [README walkthrough](../README.md#example-a-quad-flies-in) shows R5 / 5806 MHz on the Waveshare 1.69, a yellow screen-edge flash, the video scanner, full-screen landscape video, and the Dismissed, Reacknowledged, Muted and Ignored confirmations. Signal and video values are demo fixtures rendered with the actual 1.21 C UI, video viewport and overlay functions. Spoken callouts are audio rather than on-screen text.

![R5 detection and yellow flash](img/1.21.0/walkthrough/scout-example-detected.png)

![Full-screen landscape video](img/1.21.0/walkthrough/scout-example-fullscreen-landscape.png)

[Walkthrough image hashes and provenance](img/1.21.0/walkthrough/screenshots.json).

Reproduce with `python tools/make_scout_images.py --board waveshare-c5-touch169 --walkthrough --output <directory>`.

## Reproduce the images

Use `tools/make_scout_images.py --board <board-id> --output <directory>` with Pillow and a host C compiler. The renderer compiles the released C drawing functions and uses demo data. Its assertions check drawing bounds and nonempty captures. On Windows, activate MSVC first. Board profiles and image hashes are saved in each `screenshots.json`.

The online and offline simulators now model the 1.21 controls with interactive demo data. Simulator screenshots are identified separately from these actual C-rendered firmware captures. Headless has no screen.
