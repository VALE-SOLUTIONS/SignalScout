# Online and offline simulator

[Open online](https://vale-solutions.github.io/SignalScout/simulator/) or choose
**Download for offline use** on that page. The saved HTML includes all code and
demo signals and works without a network connection or connected board.

The simulator models the older **1.19 UI**. Current firmware and screenshot
galleries show **1.21**; the simulator does not establish hardware or RF behavior.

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
