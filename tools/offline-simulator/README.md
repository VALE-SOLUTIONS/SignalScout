# Online and offline simulator

[Open online](https://vale-solutions.github.io/SignalScout/simulator/) or choose
**Download for offline use** on that page. The saved HTML includes all code and
demo signals and works without a network connection or connected board.

The simulator models **1.21.0**: the Settings hub, per-signal calibration, Display,
Alerts, BOOT mute/dismiss/ignore controls, and fullscreen video/plots. Choose the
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
