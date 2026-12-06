# SignalScout browser installers

**Installer 1.20.0** is versioned separately from the bundled firmware. Each board
retains its actual firmware version and source reference. [Release notes](../../docs/releases/v1.20.0.md).

Both installers offer a **Board model** selector with a separate firmware package
for each supported C5 variant: **RockBase NM-CYD-C5**, **Waveshare C5 Touch LCD 1.69**,
**Waveshare C5 LCD 1.47** and **NiceMCU C5 Mini (headless)**. The NM-CYD-C5 retains
its 1.19.0 release image. The two Waveshare display builds are tested on hardware (user confirmed).
The headless Mini remains experimental, with hardware testing pending.
Source revisions and build configuration are recorded under `firmware/variants/`.
[Compare C5 boards](https://github.com/VALE-SOLUTIONS/SignalScout/wiki/Board-Variants).

For an internet-connected install, open the [online installer](https://vale-solutions.github.io/SignalScout/) in desktop Chrome or Edge. Select your exact board model. The page downloads and verifies that board's images before enabling connection. Its **Download offline installer** link saves a self-contained HTML containing all four board packages.

Download the [latest offline installer](https://github.com/VALE-SOLUTIONS/SignalScout/releases/latest/download/SignalScout-Offline-Flasher.html)
and open it directly in desktop Chrome or Edge. It has the same board selector,
firmware packages and checksum checks. The page runs from disk without an internet
connection or server.

Connect the board's USB port, then choose **Connect board**. The NM-CYD-C5 and
Touch LCD 1.69 attempt automatic download mode. For the LCD 1.47 and headless
Mini, enter download mode first: hold **BOOT**, tap **RESET**, release **BOOT**.
The page checks ESP32-C5, the selected board's 4 or 16 MB flash size, and flash
security before enabling backup and installation. Board selection is locked
while connected. Matching chip/flash size cannot identify the display or pinout,
so the selected model must match the hardware.

**Save 4 MB backup** or **Save 16 MB backup** reads and verifies that board's full
flash and saves a file named for its model. Keep it private. **Install SignalScout**
writes the selected package's verified offsets. The three display boards use
bootloader `0x2000`, partitions `0x8000`, app `0x20000`. The headless build also
writes OTA initialization at `0xF000` for its two-slot partition layout. The page
writes only the sectors covering the images. Press **RESET** after it reports
that installation finished. See the [scanner recovery guide](../../docs/scanner.md#installation-and-recovery)
to restore a backup.

## Build the HTML

From the repository root, with Python and npm installed, fetch the pinned
build inputs once and generate the file. The builder verifies the tarballs and
release images against their SHA-256 checksums.

```powershell
New-Item -ItemType Directory -Force offline-packages
npm pack esptool-js@0.7.1 pako@2.1.0 atob-lite@2.0.0 spark-md5@3.0.2 --pack-destination offline-packages
python tools/offline-flasher/build.py offline-packages SignalScout-Offline-Flasher.html
```

For the hosted online installer, pass `--online`. This writes `index.html`, the
four packages under `firmware/<board-id>/`, and the universal
`SignalScout-Offline-Flasher.html` download next to the online page. It also writes
`installer-manifest.json` with the board/image metadata and
`installer-SHA256SUMS.txt` for the offline HTML and manifest:

```powershell
python tools/offline-flasher/build.py offline-packages site/index.html --online
```

With the tarballs present, the build also runs offline. All board packages must
be present, with `flasher_args.json` and `SHA256SUMS.txt`. The builder rejects
incorrect chip headers, flash sizes, partition layouts, missing OTA initialization,
overlapping images and checksum mismatches. `--app` overrides only the NM-CYD-C5
application and still requires a matching checksum file. The page includes the dependency licenses. The flasher
uses Espressif's [esptool-js](https://github.com/espressif/esptool-js/tree/v0.7.1)
and [Web Serial](https://developer.chrome.com/docs/capabilities/serial/).

Run `python tools/offline-flasher/test_build.py` for package validation.
After building a site, `python tools/offline-flasher/test_installer.py site`
uses Playwright/Chrome to check all four selections, real offline loading,
mock USB writes and backup verification, wrong-flash rejection, corrupt downloads
and stale selections. It never flashes hardware.

## Publishing a release

Increment `INSTALLER_VERSION` in `build.py`, generate and check both modes, then
commit the source and generated offline HTML. Tag that exact commit and publish
a release with the offline HTML, installer manifest and installer checksums.
Keep firmware versions and binary hashes unchanged when only the installer changes.

The online deployment runs when a release is published, or when manually
dispatched. It checks out the published release tag (the latest release for a
manual run), then checks that its installer version matches the tag. Main-branch
pushes do not deploy unpublished installer changes. Never overwrite an existing
release's downloads when publishing a later installer version.
