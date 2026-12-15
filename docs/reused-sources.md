# Source and component notices

The combined SignalScout firmware is distributed under [GPL-3.0-only](../LICENSE). The source tree retains the original license notices for individual components. The [build guide](build.md) identifies the ESP-IDF revision and release configuration.

| Component | Source and license |
|---|---|
| RF capture, FFT, tuning and spectrum | [ESPsoup](https://github.com/pit711/espsoup-firmware), by Peter Holzhauser and contributors, based on [ESP-SDR](https://github.com/ESPARGOS/esp-sdr). See the retained [license](../firmware-src/LICENSE) and [notices](../firmware-src/NOTICE). |
| Analog video receiver | **C5VRX by Twotoz and the C5VRX contributors**, [upstream source at the base revision](https://github.com/Twotoz/C5VRX/tree/8b60fef0f43f43a5305d941568c5975386867fc0), [official site and Discord invite](https://twotoz.github.io/C5VRX/). GPL-3.0-only. See the [original branding terms](../licenses/C5VRX-branding.md). |
| Composite Bench generator | Adapted from the C5VTX Composite Bench generator and test patterns, GPL-3.0-only. Timing, patterns and sample packing are in the current source tree. |
| ESP-DSP | Espressif's [ESP-DSP](https://github.com/espressif/esp-dsp), [Apache-2.0](../firmware-src/components/esp-dsp/LICENSE). |
| ESP-IDF | Espressif's [ESP-IDF v6.0.2 and pinned submodules](https://github.com/espressif/esp-idf/tree/7101770dc6db2667b3c477cc31365dd1acd6db4e). See the [SDK license](../licenses/ESP-IDF-LICENSE.txt) and bundled binary Wi-Fi and PHY [library license](../licenses/Espressif-WiFi-PHY-LICENSE.txt). |
| Inter font | See [SIL Open Font License 1.1](../tools/fonts/OFL.txt). The generated glyph atlas carries the same license. |
| PNG and GIF decoding | [stb_image 2.34](https://github.com/nothings/stb/blob/1da9ade1e66195252114f5da497f244704a6c58d/stb_image.h), by Sean Barrett and contributors. The vendored header retains the upstream license. |
| Drone name and serial prefix lists | From [Fieldwatch](https://github.com/OffGridPete/Fieldwatch) by Off Grid Pete LLC, [MIT](../licenses/Fieldwatch-LICENSE.txt). |
| Drone maker address blocks, French drone ID decoding | Prefix list and decoder behaviour from [RFSentinel](https://github.com/CIS-C0/RFSentinel), GPL-3.0; registrants re-checked against the IEEE registry. French beacon layout from [droneID_FR](https://github.com/khancyr/droneID_FR) by Pierre Kancir, GPL-3.0-or-later. Both rewritten in Rust for SignalScout. |
| Control-link timing profiles, O4 test recordings | Burst-timing profiles generated from [xng](https://github.com/airframesio/xng) drone-rf (d106848), [MIT](../licenses/xng-LICENSE-MIT.txt) OR Apache-2.0; RAR range-fetch walk adapted from its `fetch_rfuav.py`. Profiles and test fixtures are measured on / cut from the [RFUAV](https://huggingface.co/datasets/BEBO0o/RFUAV) dataset (Shi et al., arXiv 2503.09033), [Apache-2.0](../licenses/RFUAV-Apache-2.0.txt); see `test/captures/control/README.md` and `test/captures/digital/README.md` for the changes made. |
| Offline installer | [esptool-js and its dependencies](../tools/offline-flasher), with their licenses embedded in the offline HTML. |

The C5VRX-derived receiver adapts the earlier NM-CYD-C5 LCD port's FM discriminator, pulse detection, field reference and grayscale line drawing. SignalScout uses finite 16,380-sample IQ10 snapshots at 20 MS/s, tracks field timing between captures, and keeps recent clean pixels when sync drops briefly. The port added the video pane, touch and orientation handling, spectrum integration and the fullscreen view.

SignalScout is an independent project. The UI and documentation screenshots use the project's own interface and simulated signals.
