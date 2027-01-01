# Online and offline simulator

[Open online](https://vale-solutions.github.io/SignalScout/simulator/) or choose
**Download for offline use** on that page. The saved HTML includes all code and
demo signals and works without a network connection or connected board.

It is also the Simulator section of the installer page, where the board picker and the
Configurator drive it.

The simulator models **1.30.1**: the Settings hub, per-signal calibration, Display,
Alerts, Battery, the main button (screen, mute, Zero), and fullscreen video/plots. Choose the
CYD, Waveshare 1.69 or Waveshare 1.47 profile; controls follow that board's display,
buttons, speaker, LED and memory capabilities. Headless has no screen profile.

The watch profile offers battery/charging controls and PWR sleep/power-off. Enable
demo audio to hear the firmware's recorded voice clips, which the builder embeds
for offline playback. Click sound packs are browser approximations. Vibration is
shown as a status, not a physical motor action. Browser timing, signal levels and
video are illustrative; this does not establish hardware or RF behavior.

Choose **Enable demo audio** or **Test audio** to start browser output and hear a
preview. CYD previews are clicks; the watch preview uses its recorded voice test.
For ongoing CYD sounds, choose **Enable Geiger clicks** or turn them on in Alerts.
The status below the audio controls shows the selected board's sound settings and
whether live alerts are muted. The LCD 1.47 profile has no speaker or buzzer.

The board frame changes with the selected device and keeps its native display
aspect ratio. BOOT and PWR are timed buttons: tap, double press or keep the same
button held with a mouse, finger, Space or Enter. Touch boards use the firmware's
0.4 s double-press window and 0.8 s Zero hold; on the LCD 1.47 the added MAIN button does the same and BOOT uses a 0.7 s hold on
release for the left action and a 2 s hold for the right action. RST restarts while
keeping saved preferences. PWR on the watch sleeps/wakes the display; a 3 s hold
shows a cancelable shutdown countdown. Press PWR again to restart after shutdown.

A persistent guide below the device explains its current screen and button
actions. Touch feedback shows where a tap or hold landed; swipes do not also tap
the control beneath them. Swipe up/down to cycle pages, left for Back, and hold
the display still for 1.5 s to mute/unmute. LCD 1.47 has no touch navigation.
Board frames are illustrations, not dimensionally exact hardware drawings.

Saved 1.19 preferences migrate to a versioned 1.21 storage key. Settings and logs
are kept locally when the browser allows it. Build the source HTML using the
command below to include the bundled firmware voice pack in the downloadable file.

Build alongside the checked installer site:

```sh
python tools/offline-simulator/build.py site
python tools/offline-simulator/test_simulator.py site test-results
```

The builder writes `simulator/index.html`,
`SignalScout-<installer-version>-Offline-Simulator.html`, and
`simulator-manifest.json`. The browser check downloads the offline simulator,
opens it with networking disabled, checks navigation and saved orientation,
and verifies the installer's offline download too. It requires the same
Playwright and Chrome setup as the installer checks.

The Pages workflow validates the installer from its published release tag and
adds the simulator from a separately recorded, checked main commit. It deploys
both in one site artifact, then compares the live simulator and offline download
against their checked bytes. Firmware release files and tags remain intact.

Simulator changes on main trigger that deployment. A manual dispatch of
`deploy-online-installer.yml` also rebuilds the combined site.

Versioned download links are a hosting-only change. The builder preserves the original release index and its hash. Deployment checks reject any installer-page change beyond the single download filename, then use the pinned release verifier for the original assets and every firmware image. The versioned installer copy and simulator files are also checked byte for byte.

## Interface notes and tests

The screen mirrors the firmware layout: a dark-grey header with `MM/DD HH:MM`, a battery
icon (outline, fill, percent, charging bolt) and the page title under the clock (Home shows
the version). There is no on-screen back arrow: swipe left, tap the header title, press the
BOOT/MAIN back action, or use **Back (swipe left)** on the bench. The battery icon uses a
demo level; untick **Battery gauge fitted** or use Display > Battery icon to see the
firmware's no-gauge `USB` fallback. Detection > Bands, Freq Range and Timeout Duration open
sub-menus with exact numeric entry and validation (default timeout 5 s).

```sh
python tools/offline-simulator/test_profiles.py
python tools/offline-simulator/test_ui_controls.py   # clicks every control on every page
python tools/offline-simulator/test_ui_controls.py --html site/SignalScout-<version>-Offline-Simulator.html
```

The Waveshare 1.69 view draws the watch's own screens in 240x280 device units, with an Inter subset and the firmware's theme shading.
Use **Jammer demo** for the jamming warnings; double-tap full-screen video for the screenshot message. Inside the installer,
the whole page takes on the theme chosen in the Configurator.
