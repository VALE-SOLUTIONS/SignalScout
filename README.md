# SignalScout

[SignalScout 1.28.4](https://github.com/VALE-SOLUTIONS/SignalScout/releases/tag/v1.28.4)
follows live DJI Mini 3 / O2 signals across channel changes, pulses alerts only on fresh hits, and adds display mirroring. [Release notes](docs/releases/v1.28.4.md).

**A pocket, receive-only drone signal scanner for the ESP32-C5.** SignalScout listens on 2.4 and 5.8 GHz and tells you, on screen and out loud, when analog FPV video, digital video (DJI / Walksnail), control links (ExpressLRS, DJI) or Remote ID broadcasts are nearby. It never transmits.

## Features
- Analog FPV video detection (all 48 A/B/E/F/R/L channels on 2.4/5.8 GHz)
- Digital video detection (wideband; likely DJI O4 / Avatar or a DJI-like link based on timing)
- Control link detection (ExpressLRS and DJI-style 2.4 GHz)
- Remote ID detection (Wi-Fi and Bluetooth broadcasts) with position, altitude, speed, heading, pilot location and maker
- Drone name matches (Wi-Fi and Bluetooth names of common drones that send no Remote ID)
- Color-coded signal cards (yellow analog, orange digital, green control, blue Remote ID)
- Voice alerts with confidence levels (“Possible”, “Likely”, “In close proximity”, “Contact imminent”)
- Customizable voice (on/off, single/continuous/limited repeat, detailed/simple callout style)
- Geiger-style clicks with selectable sounds (Classic, Cricket, Scritch, Warble, Ticking)
- Screen edge flash on signal hits
- RGB LED indication (on supported boards)
- Vibration feedback with intensity levels and patterns
- Sensitivity settings (Low / Medium / High)
- Per-signal auto-rescan and calibration
- Display options (orientation, flip, wallpaper from microSD, button opacity, start page)
- Battery saver: the screen dims and turns off by itself, and the radio can rest between scans
- Touch calibration
- Volume control
- Spectrum analyzer (live FFT + waterfall for 2.4/5.8 GHz, freeze on hold)
- Video scanner (auto-sweep, manual band/channel, frequency entry, RSSI/LQ readouts)
- Signal log with real dates and times once the clock is set (up to 32 detections, scrollable, export to microSD as CSV)
- Tap cards to open detailed scanners
- One main button on every board: press = screen on / off, double press = mute, triple press = mute just the signals on air for 10 min / 1 h / until restart, hold = Zero (mark what is on air as friendly)
- Stealth: voice, clicks, screen flash and LED off, vibration on
- A returning Remote ID drone (within 90 s) is not announced again as a new one
- Digital signals must stay on air 2 s before they alert, which keeps passing Wi-Fi bursts quiet
- INV marks analog video sent upside down, a sign the pilot is hiding the feed
- Spectrum peak hold: the strongest frequency so far stays marked (orange, Max at the right); **Next** steps the centre Peak through the other peaks, then back to the strongest
- Each signal page in its colour theme: analog video yellow, digital orange, control links green, Remote ID blue
- The current threat stays in the title bar of every page (a pill in the signal's colour), so it is never off screen
- [Field-test tools](tools/field-test) that turn a serial capture into detection rate, time to alert and false callouts per hour
- Several signals at once take turns on the LED and screen edge, each in its own color
- Power button (blank screen / power off)
- Support for multiple ESP32-C5 boards (NM-CYD-C5, Waveshare 1.69, Waveshare 1.47, NiceMCU Mini)
- Battery page on the 1.69" board: charge, time left, average draw and how long a full battery lasts, from your battery's mAh
- Low and critical battery warnings (on 1.69" board)
- One web page with a Simulator, a Configurator (speaker, buzzer, motor, battery size) and a Flasher, online or offline

## SignalScout hardware

Each setup starts with one ESP32-C5 core. The modular design calls for optional 2.4 GHz and 915 MHz input receivers that can be added individually or together, plus optional output modules.

| Type | Model | Board or RF band | Display | Touch | Onboard battery charging | Haptic Alerts | Voice Alerts | LED Alerts | Status |
|---|---|---|---|---|---|---|---|---|---|
| Core | **C5-0** | [NiceMCU ESP32-C5 SuperMini](docs/headless-c5mini.md) | None | — | No | No | No (external buzzer for clicks supported) | Yes, single-color | Installer target (experimental) |
| Core | **C5-096** | [LILYGO T-Dongle C5](https://github.com/Xinyuan-LilyGO/T-Dongle-C5) | 0.96″, 80 × 160 | No | No | No | No | Yes, APA102 RGB | Candidate |
| Core | **C5-147** | [Waveshare ESP32-C5-LCD-1.47](https://docs.waveshare.com/ESP32-C5-LCD-1.47) | 1.47″, 172 × 320 | No | No | Add-on motor (IO5) | No | Yes, WS2812 RGB | Installer target |
| Core | **C5-169** | [Waveshare ESP32-C5-Touch-LCD-1.69](https://docs.waveshare.com/ESP32-C5-Touch-LCD-1.69) | 1.69″, 240 × 280 | Yes | Yes | No | Yes — plug-in speaker supplied with the kit | Yes, RGB | Installer target |
| Core | **C5-190** | [LILYGO T-Display C5](https://wiki.lilygo.cc/products/t-display-series/t-display-c5/) | 1.90″, 170 × 320 | Optional (CST816S) | Yes | No | No | No | Candidate |
| Core | **C5-280** | [RockBase NM-CYD-C5](https://wiki.rockbaseiot.com/docs/products/nm-cyd-c5/) | 2.80″, 320 × 240 | Yes | No (V1.0) | Add-on motor (IO4) | Yes — onboard amp and connector for an external speaker | Yes, WS2812 RGB | Installer target |
| Input | **IN-24** | 2.4 GHz receiver | — | — | — | — | — | — | Planned |
| Input | **IN-915** | 915 MHz receiver | — | — | — | — | — | — | Planned |
| Output | **OUT-58** | 5.8 GHz output | — | — | — | — | — | — | Planned |
| Output | **OUT-24915** | Combined 2.4 GHz and 915 MHz output | — | — | — | — | — | — | Planned |

### Core board photos

| **C5-0** | **C5-096** | **C5-147** |
| :---: | :---: | :---: |
| <img src="docs/img/hardware/c5-0-nicemcu-supermini.png" width="220" alt="C5-0 NiceMCU ESP32-C5 SuperMini (headless installer target)"> | <img src="docs/img/hardware/c5-096-t-dongle-c5.png" width="220" alt="C5-096 LILYGO T-Dongle C5"> | <img src="docs/img/hardware/c5-147.png" width="220" alt="C5-147 Waveshare ESP32-C5-LCD-1.47"> |
| Headless Mini | T-Dongle C5 · no touch | 1.47″ LCD · no touch |

| **C5-169** | **C5-190** | **C5-280** |
| :---: | :---: | :---: |
| <img src="docs/img/hardware/c5-169.png" width="220" alt="C5-169 Waveshare ESP32-C5-Touch-LCD-1.69"> | *Photo pending* | <img src="docs/img/hardware/c5-280-nm-cyd-c5.jpg" width="220" alt="C5-280 RockBase NM-CYD-C5"> |
| 1.69″ · **touch** | T-Display C5 · **optional touch** | 2.80″ · **touch** |

Photo sources are listed in [docs/img/hardware/README.md](docs/img/hardware/README.md). Planned IN/OUT modules are not shown yet.

The **LED Alerts** column describes board hardware available for firmware control. **Haptic Alerts** are vibration motors (built-in or the optional add-ons below). **Voice Alerts** need a speaker path. For current firmware features, see the [board variants guide](https://github.com/VALE-SOLUTIONS/SignalScout/wiki/Board-Variants). Both installers offer the four cores marked as installer targets.

### Optional add-ons

The installer firmware is already set up for this wiring. Leave out any part you do not have.

| Board | Part | Pins |
|---|---|---|
| Waveshare 1.47 | Main button: press = screen on / off, double press = mute, hold = Zero | IO27 and IO9 |
| Waveshare 1.47 | Back button: press = previous page, hold = menu | IO1 and IO3 |
| Waveshare 1.47 | Vibration motor, through a MOSFET module | IO5 |
| NM-CYD-C5 | Vibration motor, through a MOSFET module | IO4 |

Buttons go straight across their two pins, with no GND wire. [Wiring details](docs/releases/v1.22.0.md#default-add-on-wiring).

## Install in 3 steps

1. **Choose** the [online installer](https://vale-solutions.github.io/SignalScout/), or use its [Download offline installer](https://vale-solutions.github.io/SignalScout/SignalScout-1.28.4-Offline-Flasher.html) link for a self-contained copy with all four board packages.
2. **Open** the online page or downloaded file in desktop **Chrome** or **Edge**. The online installer needs internet; the downloaded installer works offline.
3. **Select your exact board model.** Try it in the **Simulator** and choose your parts and battery size in the **Configurator** if you like. In the **Flasher**, connect USB, then click **Connect board** and **Install**. Follow the selected board's download-mode instructions. Both installers check the chip, matching flash size, firmware integrity and write verification.

Both tools are available online and as self-contained offline downloads:

| Tool | Open online | Download for offline use |
|---|---|---|
| Simulator, Configurator and Flasher | [Open the page](https://vale-solutions.github.io/SignalScout/) | [Offline page — all four C5 boards](https://vale-solutions.github.io/SignalScout/SignalScout-1.28.4-Offline-Flasher.html) |
| Simulator only | [Try the simulator](https://vale-solutions.github.io/SignalScout/simulator/) | [Offline simulator](https://vale-solutions.github.io/SignalScout/SignalScout-1.28.4-Offline-Simulator.html) |

Each online tool offers its own offline download. The simulator needs no hardware and uses demo signals; it models the Settings, Display, Alerts, Battery and button controls for all three display boards ([guide](https://github.com/VALE-SOLUTIONS/SignalScout/wiki/Offline-Simulator)).

> All three display boards use the stable personal-build line (user-reported), now firmware 1.28.4 (build-checked; hardware verification pending). Headless remains experimental and reports 1.21.0-headless. Every package records its source and configuration under [firmware](firmware). [Build SignalScout yourself](docs/build.md).

## How to use it

Turn it on. The **main menu** scans everything in a loop, and each card lights in its signal colour when something is found:

| Card | Colour | Finds |
|---|---|---|
| Analog Video | 🟨 yellow | Analog FPV video on all 48 A/B/E/F/R/L channels |
| Digital Video | 🟧 orange | Wideband digital video; *Likely DJI O4* / *Likely Avatar* / *DJI-like link* when the timing fits |
| Control Links | 🟩 green | ExpressLRS and DJI-style 2.4 GHz control links |
| Remote ID | 🟦 blue | Wi-Fi and Bluetooth Remote ID broadcasts, and drone names |

Tap a card to open its scanner for detail; leaving it puts the menu back to scanning everything.

For Mini 3 testing, use a linked controller with a live camera view and leave SignalScout on the main menu. See [DJI recognition, timing, SSID leads and coverage limits](docs/dji-recognition.md): an O2-family waveform is not an exact model identification, and neither an SSID nor Remote ID is required for waveform detection.

<p align="center">
  <img src="docs/img/1.21.0/nm-cyd-c5/scout-menu.png" width="240" alt="Scanning main menu with four signal cards">
</p>

<p align="center"><sub>Actual 1.21.0 firmware UI rendered with demo signals and video. <a href="docs/screenshots.md">Screenshots for all three display boards</a>.</sub></p>

<p align="center"><img src="docs/img/controls.svg" width="90%" alt="Controls: tap to open, double-tap the plot for full screen, swipe left for back, swipe up or down for pages, hold 1.5 seconds to mute; BOOT press turns the screen off or on, double press mutes, hold zeroes; PWR press turns the screen off, hold 3 seconds powers off"></p>

### Example: a quad flies in

These 1.21 screenshots use the Waveshare 1.69 layout with a demo R5 signal and grayscale test bars. The spoken callouts are audio; the screenshots show the visible detection and confirmation states.

1. The Analog Video card turns yellow and shows **R5 / 5806 MHz**. The screen edge and selected click sound pulse when fresh accepted detections arrive.

   <p><img src="docs/img/1.21.0/walkthrough/scout-example-detected.png" width="240" alt="1.21 main menu showing R5 at 5806 MHz with a yellow analog alert and screen-edge flash"></p>

2. After a moment's check, the voice calls out **"Analog F P V. Likely."**
3. As it gets closer: **"Analog F P V. In close proximity."**, then **"Contact imminent."**
4. **Swipe left** (or tap the card) to see the video. **Tap the video** for full-screen landscape.

   <p><img src="docs/img/1.21.0/walkthrough/scout-example-video.png" width="240" alt="1.21 R5 video scanner with a locked signal and demo grayscale video"> <img src="docs/img/1.21.0/walkthrough/scout-example-fullscreen-landscape.png" width="280" alt="1.21 full-screen landscape video with the 5806 MHz, RSSI and LQ overlay"></p>

5. Just want silence but keep watching? **Double-press BOOT** (or hold the screen 1.5 s): *"Alerts muted."* Voice, clicks and vibration stop; the flash and LED keep going.

   <p><img src="docs/img/1.21.0/walkthrough/scout-example-muted.png" width="240" alt="1.21 Alerts Muted confirmation while the yellow visual alert remains active"></p>

6. It's your own quad? **Hold BOOT** for Zero. It stays quiet and off the menu from then on.

### The main button

The same actions on every board:

| Press | What it does |
|---|---|
| **Once** | Screen off / on. Scanning, sound, LED and vibration go on, and the panel sleeps to save power |
| **Twice** | Mute / unmute voice, clicks and vibration |
| **Three times** | **Signal mute:** only what is alerting now goes quiet, for 10 minutes. Three times again, with nothing new on air: 1 hour, then until restart, then off |
| **Hold 0.8 s** | **Zero:** learns everything on air for 15 seconds and marks it friendly |

A single press now waits 0.4 s longer to make sure no third press follows.

It is **BOOT** on the NM-CYD-C5 and Waveshare 1.69, the added button on IO27 and IO9 on the Waveshare 1.47, and the click switch on the headless Mini (lights instead of screen). On the Waveshare 1.47, BOOT still changes pages. **PWR** on the Waveshare 1.69 also turns the screen off and on.

**Zero** works like a tare button. Run it from the main menu, which listens for every signal type. Friendly signals stay quiet and disappear from the menu, so a new signal is not hidden behind them. A friendly signal alerts again when it comes right up close. Hold again to add new signals. Hold while everything is quiet to clear the list; restarting clears it too.

**One signal at a time (touch boards):** hold a warning's card on the main menu for about a second (under 1.5 s, which mutes everything) and that signal becomes friendly. Hold a card that shows nothing to forget that kind's friendlies and signal mutes.

**Signal mute** is a Zero with a timer, for a nuisance you can't switch off: a friend's video channel, a fixed camera, a neighbour's link. Everything else still alerts, and a muted signal alerts again when it comes right up close. Zero's hold clears signal mutes too.

> ExpressLRS links cannot be told apart, so zeroing or muting one covers them all until one is very close. The same goes for DJI control links, and for two video transmitters on the same channel. A Remote ID drone that has sent no ID yet from a randomized Bluetooth address has nothing stable to remember, so Zero and Signal mute skip it until its ID arrives.
### What the voice says

Each callout is **type + confidence**, never a frequency:

| Type | Confidence (strongest wins) |
|---|---|
| "Analog F P V" · "Digital video" · "D J I video" · "Walksnail video" · "E-L-R-S control link" · "D J I control link" · "Remote I D drone" | "Contact imminent" › "In close proximity" › "Likely" › "Possible" |

Each type also has its own tone (digital video plays a rising chime). **Test alerts** says *"Voice alert test."*, and on a battery the 1.69 warns *"Warning. Battery low."* at 15 % (every 5 min) and *"Warning. Battery critical."* at 5 % (every minute), unless it's charging.

## Settings

**Settings** has a page per signal (Analog, with **Auto rescan**; Digital; Control; Remote ID), **Calibration** (record a known-clean reference per signal type, see the [calibration guide](https://github.com/VALE-SOLUTIONS/SignalScout/wiki/Signal-Calibration)) and **Display**.

<p align="center">
  <img src="docs/img/1.21.0/nm-cyd-c5/scout-settings.png" width="240" alt="1.21 Settings hub on the CYD">
</p>

### Alerts

Open **Alerts** from the menu. Pick a preset with one tap:

| Preset | What you get |
|---|---|
| Normal | Voice, Geiger clicks, screen flash, LED and vibration |
| Quiet | Screen flash, LED and vibration; no voice or clicks |
| Stealth | Vibration only (see Stealth below) |
| Loud | Normal with the voice repeating, volume and sensitivity high |

The preset in force is lit. **Advanced** opens every setting on its own row; change one there and no preset is lit (Advanced shows "custom"). On small screens the list continues on a second page: tap **More**. Changing a setting never sets off an alert; use **Test alerts** to hear and see them.

| Option | Choices | Tip |
|---|---|---|
| Voice | On / Off | Spoken callouts (Waveshare 1.69) |
| Voice repeat | Single / Continuous / Limited | *Single* = once per contact · *Continuous* = every 10 s · *Limited* = every N minutes |
| Repeat every | 1 / 2 / 5 / 10 / 15 min | Shown only for *Limited* |
| Callout style | Detailed / Simple | *Detailed*: "Analog F P V. Likely." · *Simple*: "Analog video signal detected." (no confidence) |
| Geiger clicks | On / Off | One pulse per fresh, accepted receive event; no simulated clicks from a retained detection |
| Click sound | Classic / Cricket / Scritch / Warble / Ticking | Short clicks · three quick chirps · raspy chatter · rising and falling notes · short dry ticks |
| Screen flash | On / Off | Coloured edge flash, like a "hit" indicator |
| LED | On / Off | Boards with an RGB LED |
| Volume | Low / Medium / High | Speaker volume on the 1.69; click length on buzzer boards |
| Vibration | Off / Alerts / + Geiger | With a vibration motor wired through a MOSFET module to IO4 on the CYD or IO5 on the 1.47. 1 buzz for *possible* / *likely*, 2 for *close*, 3 long ones for *imminent*; *+ Geiger* adds a short buzz per click. Silent when muted, apart from the short buzz that confirms a button press |
| Vibration level | Low / Medium / High | Motor strength (41 / 68 / 100 % PWM); each buzz starts with a short full-power kick so the motor always spins up |
| Sensitivity | Low / Medium / High | **Low** = only *close* and *imminent* · **Medium** = from *likely* · **High** = everything, including *possible* |
| Stealth | On / Off | Voice, clicks, screen flash and LED off, so nothing is seen or heard from a distance; vibration stays on. Your other settings come back when you turn it off |

<p align="center">
  <img src="docs/img/1.21.0/waveshare-c5-touch169/scout-alerts.png" width="240" alt="1.21 voice and sound settings on the Waveshare 1.69">
</p>

### Display

On the **Waveshare 1.47**, wake the screen and return to the main menu. Hold **BOOT for 2 seconds** and release to advance one step. The four rotations repeat mirrored, then return to normal. Four holds from any position toggle mirroring while keeping the same rotation. The device saves each step.

Open **Settings → Display** on touchscreen boards for orientation, mirroring, wallpaper, button opacity, startup page and touch calibration. **USB serial** (Off by default; turn it on for debugging) sends the `SCOUT ...` log lines out the USB port. Crash dumps print either way.

| Display option | Choices |
|---|---|
| Orientation | Portrait / Landscape |
| Flip 180 | On / Off |
| Mirror display | Reverses left and right for both the picture and touch. Off by default. Combine with Flip 180 for a vertical reflection. |
| Wallpaper | Main / All / Off (PNG or animated GIF from microSD; **Next wallpaper image** picks another) |
| Button opacity | 100 / 85 / 70 / 55 / 40 % |
| Start page | Menu, a scanner, Spectrum, Signal Log or Settings |
| Battery saver | **Off**; **Screen**: dims after 30 s and turns off after 2 min without a touch, button press or callout; **Max**: also rests the radio for 8 s between scans. Any touch or button wakes the screen. Starts at Screen on the 1.69, Off on the others |
| Calibrate touch | Re-run touch calibration |

<p align="center">
  <img src="docs/img/1.21.0/nm-cyd-c5/scout-display.png" width="240" alt="1.21 Display settings on the CYD">
</p>

### Quick recipes

- *Quiet but alert, e.g. at a field with friends:* Sensitivity **Low**, Voice repeat **Single**.
- *Watching for anything new:* Sensitivity **High**, Voice repeat **Limited**, every **2 min**.
- *Silent, visual only:* Voice **Off**, Geiger clicks **Off**, keep Screen flash **On**.
- *Not to be noticed:* **Stealth On** with a vibration motor fitted, and press the main button once to turn the screen off.

## Battery (Waveshare 1.69)

Plug a 3.7 V LiPo into the MX1.25 battery socket. The menu's top-right corner shows the charge, read from the board's fuel gauge:

```
SignalScout        [███░] 76%     green above 50 %, yellow 21-50 %, red 20 % or less, teal while charging
```

**Tap the charge** (or open Settings → Display → Battery) for the Battery page:

| Row | Meaning |
|---|---|
| Charge | Percent and mAh left |
| Time left | At the average draw of the last 10 minutes |
| Right now | Battery voltage and current; minus means discharging |
| This run | Time and mAh used since the last charge |
| Average draw, Battery life | Over all tracked use: the draw, and how long a full battery lasts at it |
| Battery size | Tap to change, or enter the exact mAh in the Configurator |

The board counts the measured current against your battery size and corrects the count slowly with the voltage. Enter the battery size first: without it the board shows the gauge chip's own estimate, which does not know your battery. An old battery holds less than its printed mAh, so it will run out sooner than shown. The history is saved every 10 minutes and survives restarts.

In landscape only the icon is shown. Without a battery the firmware version is shown there instead. Press **PWR** to blank the screen (alerts still sound; tap the screen to wake it during an alert), and hold it for **3 s** to power off.

## Other pages

### Spectrum

Live trace, peak frequency and waterfall for 2.4 or 5.8 GHz. **Hold** freezes it. A dashed orange line keeps the strongest frequency since the page opened, and **Max** names it when it differs from the peak now.

<p align="center">
  <img src="docs/img/1.21.0/nm-cyd-c5/scout-spectrum.png" width="240" alt="Spectrum page with the live sweep and waterfall">
</p>

### Video scanner

Auto-sweep, manual band/channel or a frequency from 5362 to 5945 MHz, **Continue** to skip to the next signal, and RSSI / LQ readouts.

<p align="center">
  <img src="docs/img/1.21.0/nm-cyd-c5/scout-waterfall.png" width="240" alt="Video scanner with a waterfall above full-width analog video">
</p>

### RemoteID Check

Each aircraft gets a card with its ID, maker, flight status, altitude, speed, heading, position and pilot or takeoff point, as far as it broadcasts them. **Closer** / **Further** follows the signal strength. Cards marked **Not Remote ID** are Wi-Fi or Bluetooth name matches: a lead, not proof. [Details](docs/scanner.md#remoteid-check).

### Signal Log

Up to 32 detections kept across restarts, each with the time it was first logged, last seen and lost. [Set the clock](docs/scanner.md#setting-the-clock) to get real dates and times. Drag to scroll, tap for details, save to microSD as CSV.

## What it cannot see

Enhanced Remote ID development: [operator IDs, saved fleet, friends and the no-RID alert](docs/enhanced-remote-id.md).

- **RF-silent drones.** A drone flying a preprogrammed route with its links off, or an FPV on a fiber-optic cable, sends nothing to detect. No RF detector sees them.
- **Bands outside 2.4 and 5.8 GHz.** 900 MHz control links (ELRS 900, Crossfire), and 1.2, 3.3 and 4.9 GHz video need other hardware.
- **Field is not bench.** Range, body blocking and antenna angle change everything. Results from a desk do not carry over; use the [field-test tools](tools/field-test) to measure your own.
- **Indoors and in vehicles** the small onboard antennas lose most of their range.

## Operator location

Remote ID broadcasts the pilot's or takeoff position. SignalScout shows it only on its own screen, never sends it anywhere, and keeps it out of the Signal Log and its CSV. Treat it with care: it can point to people, not just aircraft.

## Docs

- [SignalScout Wiki](https://github.com/VALE-SOLUTIONS/SignalScout/wiki)
- [Installation, recovery, calibration and controls](docs/scanner.md)
- [SmartAudio occupied-frequency output on CYD header IO8](docs/occupancy-output.md)
- [Build from source](docs/build.md) · [Manual flash images and offsets](firmware/README.md) · [Browser flasher source](tools/offline-flasher)
- [Validation and remaining hardware checks](docs/validation.md) · [Composite Bench](docs/composite-bench.md)
- [Recovered code and video provenance](docs/reused-sources.md) · [Branding and compatibility](docs/branding.md)

| Folder | Contents |
|---|---|
| [`firmware-src/`](firmware-src/) | Editable firmware source: C/Rust scanner, UI, alerts, drivers and board configurations |
| [`firmware/`](firmware/) | Ready-to-flash images, board packages, installer and checksums |
| [`tools/`](tools/) | Build, test, screenshot and voice-generation utilities |
| [`docs/`](docs/) | Guides, release notes and screenshots |

Current `main` uses `firmware-src/`. Release **v1.21.0 and earlier tags** retain the original `espsoup/` source folder; use each tag's own build instructions when reproducing a published image.

> SignalScout is a receive-only awareness tool. Detections are estimates, not proof of a drone, and digital/control-link identification is experimental. [What still needs verification on real hardware](docs/validation.md#still-to-verify-1250).

## Credits and license

The radio backend, FFT and capture engine derive from [ESPsoup](https://github.com/pit711/espsoup-firmware) by Peter Holzhauser and contributors, based on [ESPARGOS ESP-SDR](https://github.com/ESPARGOS/esp-sdr). Their GPL-3.0-or-later source notices, [LICENSE](firmware-src/LICENSE) and [NOTICE](firmware-src/NOTICE) are retained.

The LCD video renderer adapts the earlier NM-CYD-C5 port of **C5VRX by Twotoz and the C5VRX contributors**, based on upstream commit `8b60fef0f43f43a5305d941568c5975386867fc0`: [canonical source](https://github.com/Twotoz/C5VRX), [official website and Discord invite](https://twotoz.github.io/C5VRX/). It reuses snapshot FM discrimination, sync timing and grayscale line placement, with provenance and changes recorded in [recovered sources](docs/reused-sources.md). SignalScout is an independent project. The combined firmware uses [GPL-3.0-only](LICENSE). See the original [C5VRX branding terms](licenses/C5VRX-branding.md) and [component notices](docs/reused-sources.md).

Inter font assets retain their [SIL Open Font License](tools/fonts/OFL.txt), also included beside the generated atlas.
