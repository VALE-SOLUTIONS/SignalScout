# Build SignalScout

To install without compiling, use the [online installer](https://vale-solutions.github.io/SignalScout/)
and select your exact C5 board, or download its universal offline HTML. Both
contain packages for all four C5 variants. The three display-board packages are firmware 1.30.0, from the stable personal-build
line (user-reported); 1.30.0 is build-checked and awaits hardware verification. Headless is 1.21.0-headless and remains experimental.
Every package records source, configuration and checksums under [`firmware`](../firmware).

Use [ESP-IDF 6.0.2](https://github.com/espressif/esp-idf/tree/7101770dc6db2667b3c477cc31365dd1acd6db4e) at commit `7101770dc6db2667b3c477cc31365dd1acd6db4e`, with its recursive submodules and ESP32-C5 tools installed. The 1.21.0 release uses Rust 1.100.0 and Espressif's RISC-V GCC 15.2 toolchain (`esp-15.2.0_20251204`). Put Cargo on PATH in the activated ESP-IDF shell. CMake builds the core offline from the committed lockfile.

Current `main` stores source in `firmware-src/`; the commands below use that path. For v1.21.0 and earlier tags, use the original `espsoup/` path and that tag's build guide. Ready-to-flash release packages remain under `firmware/`.

After updating an older checkout, use a fresh build directory: existing CMake build directories can cache the former source path. Keep any SDK configuration you want to reuse and copy it into the new build directory.

Run from the repository root in PowerShell.

```powershell
rustup target add --toolchain 1.100.0 riscv32imac-unknown-none-elf
$env:RUSTUP_TOOLCHAIN = '1.100.0'
New-Item -ItemType Directory -Force build-scout
Copy-Item firmware/sdkconfig.scout build-scout/sdkconfig
$config = (Resolve-Path build-scout/sdkconfig).Path
$build = Split-Path $config
$defaults = 'sdkconfig.defaults;sdkconfig.defaults.esp32c5;sdkconfig.defaults.cyd-c5'
idf.py -C firmware-src -B $build -DIDF_TARGET=esp32c5 "-DSDKCONFIG=$config" "-DSDKCONFIG_DEFAULTS=$defaults" -DSCOUT_VIDEO_PROBE=OFF build
```

### Waveshare ESP32-C5-LCD-1.47 (stable personal-build baseline)

The same source builds for the Waveshare 1.47" board (ESP32-C5HF4, 4 MB flash, no PSRAM, 172 x 320, no touch). Add its defaults file:

```powershell
$defaults = 'sdkconfig.defaults;sdkconfig.defaults.esp32c5;sdkconfig.defaults.cyd-c5;sdkconfig.defaults.waveshare-c5-lcd147'
idf.py -C firmware-src -B build-waveshare -DIDF_TARGET=esp32c5 "-DSDKCONFIG=build-waveshare/sdkconfig" "-DSDKCONFIG_DEFAULTS=$defaults" -DSCOUT_VIDEO_PROBE=OFF build
```

Controls: BOOT short press = next page; hold ~1 s and release = the page's left button; hold 2 s = its right button (on the menu: rotate the screen). An optional rotary encoder (A IO15, B IO27, push TX/GPIO11) turns pages and scrolls the Signal Log; turn on `CYD_C5_ENCODER` and set the Alert button to `-1` to use it. Without PSRAM there is no scan-page waterfall or fullscreen video. To flash, hold BOOT, tap RESET, release BOOT, then `esptool --before no-reset --after watchdog-reset write-flash @flash_args`.

### Added buttons, buzzer and vibration motor

These are build options (`idf.py menuconfig`, "NM-CYD-C5 display"). `-1` turns one off:

| Option | Part |
|---|---|
| `CYD_C5_ALERT_BUTTON_GPIO` | The main button: press = screen on / off, double press = mute / unmute, hold = Zero |
| `CYD_C5_BACK_BUTTON_GPIO` | Press = previous page, hold = main menu |
| `..._BUTTON_RETURN` | For a button wired between two GPIOs: the pin held low as its ground (`-1` = wired to GND) |
| `CYD_C5_BUZZER_GPIO` | Passive buzzer for the Geiger clicks |
| `CYD_C5_VIBRATION_GPIO` | Vibration motor, through a transistor or MOSFET module: buzzes on alerts, Geiger clicks and added-button presses |
| `CYD_C5_SOUND_DEFAULT`, `CYD_C5_VOLUME_DEFAULT`, `CYD_C5_VIBRATION_DEFAULT` | Starting values for boards that cannot open the Alerts page |

The Waveshare 1.47" board defaults to a button across GPIO27 and GPIO9, one across GPIO1 and GPIO3, and a vibration motor on GPIO5. The NM-CYD-C5 defaults to a motor on GPIO4. To use other pins, add an extra defaults file to the end of `$defaults`. These are the 1.47" values:

```
CONFIG_CYD_C5_ALERT_BUTTON_GPIO=27
CONFIG_CYD_C5_ALERT_BUTTON_RETURN=9
CONFIG_CYD_C5_BACK_BUTTON_GPIO=1
CONFIG_CYD_C5_BACK_BUTTON_RETURN=3
CONFIG_CYD_C5_VIBRATION_GPIO=5
CONFIG_CYD_C5_VIBRATION_DEFAULT=2
# CONFIG_CYD_C5_ENCODER is not set
```

Keep GPIO13 and GPIO14 free: they are the USB data lines. The encoder must be off when a button uses one of its pins. On the 1.47" board GPIO5 is also the microSD data line, so a buzzer there disables the card; a motor is paused during each card access.

### Waveshare ESP32-C5-Touch-LCD-1.69 (stable personal-build baseline)

The Waveshare 1.69" touch board (ESP32-C5HR8, 8 MB PSRAM, 16 MB flash, 240 x 280, CST816S touch) runs the full touch UI, with voice alerts, tones and Geiger clicks on its speaker (ES8311 codec), the PWR key (screen off / hold 3 s to power off) and a LiPo charge indicator from its BQ27220 fuel gauge. It has no RGB LED:

```powershell
$defaults = 'sdkconfig.defaults;sdkconfig.defaults.esp32c5;sdkconfig.defaults.cyd-c5;sdkconfig.defaults.waveshare-c5-touch169'
idf.py -C firmware-src -B build-ws169 -DIDF_TARGET=esp32c5 "-DSDKCONFIG=build-ws169/sdkconfig" "-DSDKCONFIG_DEFAULTS=$defaults" -DSCOUT_VIDEO_PROBE=OFF build
```

UI layout for this board (240×280, 4-R5 mm AA corners) and Apostle-on-watch rules: **[UI design SOP](ui-design-sop.md)**.

### LilyGO T-Display C5 and T-Dongle C5 (local bench builds)

Both profiles use native USB and the 16 MB flash / 8 MB PSRAM configuration.
CST816S touch on the T-Display is optional hardware; SignalScout treats the
board as buttons-only when the controller is absent (`touch=0` on
`SCOUT BOARD?`). A tap on GPIO0 toggles the screen, a double tap toggles mute,
and a hold starts Zero. On the T-Display, BOOT short-tap walks Home → Scan →
Spectrum → Remote ID → Signal Log; a ~0.7 s hold opens the Settings hub (or
the on-screen overlay action while a notice/fault is open); a 2 s hold goes
back.

The T-Display uses the supplied VALE APOSTLE portrait artwork for monitoring,
events, receiver faults, Remote ID, spectrum and the settings hub. The
reference is 172 × 320 and the physical panel omits the outer column on each
side. BOOT short-taps advance the detail pages. A ~0.7 s hold opens Settings
(from Home or any detail page) or performs the overlay action while a notice
is open. A two-second hold goes back. Live RF data fills the slots that hold
example values and plots in the SVGs.
The editable originals and generated RGB565 assets live in
[`firmware-src/components/cyd_c5/apostle`](../firmware-src/components/cyd_c5/apostle).
With Node.js and `sharp` installed, run
`node firmware-src/components/cyd_c5/apostle/generate.cjs` to regenerate the
embedded artwork after editing an SVG. Do **not** stretch that 170×320 art onto
the Waveshare 1.69 (240×280); see the [UI design SOP](ui-design-sop.md).

The screen-equipped T-Dongle shows analog, digital, control-link and Remote ID
activity on its 160 × 80 dashboard. Its BOOT button is the main button (screen,
mute and Zero). The onboard APA102 uses the same alert colors as the other
boards. Both profiles use internal radio capture over USB.
The T-Display battery gauge and T-Dongle SD log export still need board-specific
support.

```powershell
$board = 'lilygo-t-display-c5'  # or 'lilygo-t-dongle-c5'
$build = Join-Path $PWD "build-$board"
$defaults = "sdkconfig.defaults;sdkconfig.defaults.esp32c5;sdkconfig.defaults.cyd-c5;sdkconfig.defaults.$board"
idf.py -C firmware-src -B $build -DIDF_TARGET=esp32c5 "-DSDKCONFIG=$build/sdkconfig" "-DSDKCONFIG_DEFAULTS=$defaults" build
```

On first boot, send `SCOUT BOARD?` over USB serial to check the model, LCD
dimensions, UI readiness and touch availability. Check the panel orientation
and buttons directly on the device. Use LilyGO’s board pinouts for hardware
reference. [T-Display C5](https://github.com/Xinyuan-LilyGO/T-Display-C5)
[T-Dongle C5](https://github.com/Xinyuan-LilyGO/T-Dongle-C5)

The output contains `signal_scout.bin`, `bootloader/bootloader.bin` and `partition_table/partition-table.bin`. Build timestamps and image metadata can differ between machines. See the [release flash layout and checksums](../firmware) and the [offline installer build](../tools/offline-flasher).

In an MSVC Developer Command Prompt with Cargo on PATH, run `tools\test_rust.cmd`. With a host C compiler available, also run `python tools/test_navigation_runtime.py` and `python tools/test_signal_log_storage.py`. Install the image-test dependency with `python -m pip install -r tools/requirements-fonts.txt` before running `python tools/test_wallpaper.py`. See [validation](validation.md) for the hardware checks.
