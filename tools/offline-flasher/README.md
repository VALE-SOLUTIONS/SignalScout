# SignalScout browser installers

**Installer 1.25.0** includes [firmware 1.25.0](../../docs/releases/v1.25.0.md) for the
NM-CYD-C5, Waveshare 1.69 and Waveshare 1.47. The Mini (1.21.0-headless) package is
unchanged.
Every package records its source and configuration.

The page has three sections that share one board: **Simulator** (the self-contained
demo from `tools/offline-simulator`, in a sandboxed frame), **Configurator** and
**Flasher**. The Configurator's choices go into one 4 KB sector at `0x12000`, in the
unused gap before the app: a 32-byte record with a board number and CRC-32, described
in `firmware-src/main/common/device_options.h`. Firmware ignores a record that is
damaged or made for another board. **Update configuration only** writes just that
sector.
The Configurator's **Themes** choice goes into the same record as seven colours, so the
firmware stores no theme tables and a new theme only needs **Update configuration
only**. **Board default** writes no colours (the 1.69 watch is then Apostle). The
Simulator shows the same theme. **Set clock from this computer** talks to the running firmware instead of the
bootloader: it sends `TIME <UTC seconds> <zone minutes>` at 115200 baud and waits for
`SCOUT TIME`.

Both installers offer a **Board model** selector with a separate firmware package
for each supported C5 variant: **RockBase NM-CYD-C5**, **Waveshare C5 Touch LCD 1.69**,
**Waveshare C5 LCD 1.47** and **NiceMCU C5 Mini (headless)**. The three display builds use the stable personal-build baseline (user-reported),
without embedded custom wallpaper. The headless Mini remains experimental, with
hardware testing on standby.
Source revisions and build configuration are recorded under `firmware/variants/`.
[Compare C5 boards](https://github.com/VALE-SOLUTIONS/SignalScout/wiki/Board-Variants).

For an internet-connected install, open the [online installer](https://vale-solutions.github.io/SignalScout/) in desktop Chrome or Edge. Select your exact board model. The page downloads and verifies that board's images before enabling connection. Its **Download offline installer** link saves a self-contained HTML containing all four board packages.

Download the [latest offline installer](https://github.com/VALE-SOLUTIONS/SignalScout/releases/latest)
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
python tools/offline-flasher/build.py offline-packages SignalScout-1.27.1-Offline-Flasher.html
```

For the hosted online installer, pass `--online`. This writes `index.html`, the
four packages under `firmware/<board-id>/`, and the versioned
`SignalScout-1.27.1-Offline-Flasher.html` download next to the online page. It also writes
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

Increment `INSTALLER_VERSION` in `build.py`, add `docs/releases/vX.Y.Z.md`, regenerate
the committed offline HTML and commit the source. Keep firmware versions and
binary hashes unchanged when only the installer changes. Pushes and pull requests
run package and browser checks through **Check and publish installer**.

To publish, manually run that workflow on `main` with **publish** enabled. It
builds both modes, checks the committed HTML, runs the four-board browser suite,
and reads the GitHub Pages environment allowlist before publishing. If the approved
release tag is not allowed, it fails without creating a release or changing
protection rules. An authorized maintainer must allow that specific release tag.

Only after those checks pass does the publish job tag the checked commit, upload
the offline HTML, manifest and checksums, and publish. It refuses to overwrite a
published release. Its write permissions are limited to that manually requested
publish job on `main`; pull-request checks have read-only permissions.

The online deployment runs when a release is published, or when manually
dispatched. It checks out the published release tag (the latest release for a
manual run), then checks that its installer version matches the tag. Main-branch
pushes do not deploy unpublished installer changes. Never overwrite an existing
release's downloads when publishing a later installer version.

Deployment repeats the checks outside the protected deployment job, so a blocked
tag is reported before the environment gate. It verifies the published assets,
then deploys the checked site artifact. Post-deployment verification compares the
live page, offline download, manifest, checksums and all firmware images to the
checked build and release downloads. A mismatch fails the workflow; it does not
silently alter an old release or roll back the site.

Run `python tools/offline-flasher/test_release_checks.py site` for the corruption,
blocked-tag and overwrite-rejection cases. `release_checks.py verify site --tag
vX.Y.Z` verifies a deployed release without writing to GitHub.

## Recording hardware confirmation

`firmware/hardware-validation.json` binds each confirmation to every image hash
in that board package. The builder derives the displayed status from those
records. Exact confirmations apply only to their recorded package hashes. At the user’s
request, the personal-build line is labeled **Stable (user-reported)** rather
than automatically changing to Testing pending after a rebuild. This does not
claim a new hardware test of every image. Headless remains **Experimental**.
Only add an exact confirmation after the user or tester confirms that package;
passing CI never creates a hardware confirmation.

Environment-policy reads follow the [GitHub deployment policy API](https://docs.github.com/en/rest/deployments/branch-policies).
Browser setup follows the [Playwright CI workflow](https://playwright.dev/python/docs/ci-intro).
