# Occupied video frequency output

SignalScout sends its recent 5.8 GHz analog and digital video detections to a
custom listener or logger using SmartAudio `SET_FREQUENCY` frames. It is **on by
default in the RockBase NM-CYD-C5 build** (header IO8) and off on the Waveshare
boards, where `CONFIG_SCOUT_SMARTAUDIO=y` turns it on. No receive handshake or
acknowledgement is needed.

These are actual frequency-setting commands. A normal SmartAudio VTX **will** retune
if connected, so never wire IO8 to a VTX. Connect the output to the custom occupancy listener's input.
The radio in SignalScout remains receive-only.

## Wiring

| Display board | Default occupancy TX | Connection |
| --- | --- | --- |
| RockBase NM-CYD-C5 | GPIO8 | Header IO8 to listener RX |
| Waveshare ESP32-C5-Touch-LCD-1.69 | GPIO4 | Exposed IO4 pad to listener RX |
| Waveshare ESP32-C5-LCD-1.47 | GPIO0 | Header IO0 to listener RX |

Connect the grounds too. Use a 3.3 V logic input. Between frames TX is an input
held low by the C5's internal pull-down (about 45 kOhm), so no external resistor
is needed. No RX connection to SignalScout is used. UART1 carries
this output; the existing burst transport stays on UART0 where enabled.

These pins are free in normal scanning with the recorded board configurations.
USB PARLIO diagnostics also use these header pads. Before handing the radio to
the host, SignalScout waits for its current output frame, clears queued output
and releases TX. It resumes when the host releases the receiver or its lease
expires. Output also pauses during calibration, Composite Bench and power-off.

`CONFIG_SCOUT_SMARTAUDIO_TX_GPIO` can override the default. The compiler rejects
overlap with the configured display, touch, SD, audio, vibration, encoder,
UART0, USB and flash/PSRAM pins. Keep other external devices off the selected
pad. Changing a pin does not check external wiring or a different board revision.

The headless C5 Mini remains on standby: its current firmware measures broad RF
energy without the display firmware's qualified analog/digital video detections.
This feature does not relabel those energy peaks as video.

## Manual and Auto log

**Settings → Analog** (or **Digital**) **→ SmartAudio log** switches between the
two modes; the choice is saved and shared by both pages.

- **Manual** (default): nothing is sent until you ask. When the Analog page is
  **Locked** on a channel, or tuned to a digital signal opened from the menu,
  the left bottom button splits into **Auto | LOG**. Tap **LOG** to send that
  signal's measured frequency; the button lights up and it repeats rapidly. Tap **LOG**
  again to stop at once. It also stops when another channel locks, or when the
  lock has been gone for 3 seconds (the scanner's "Sync lost"); a shorter
  dropout keeps it going. A digital signal sent with LOG skips the
  two-sweep confirmation below, because you confirmed it.
- **Auto**: every qualified detection is sent as described below, with no button.

## What is announced (Auto)

- Analog channels must pass the existing H/V-sync comparison, with at least
  **70% H-sync coverage** by default. Independently qualified comparison
  contenders are collected, starting with the scanner's chosen exact channel.
  A locked or manually tuned channel needs six quality samples before renewal.
- Digital candidates pass the existing shifted-LO confirmation and analog
  rejection. Default minimum contrast is **12 dB above the local floor**, and
  the frequency must recur in **two consecutive 5.8 GHz sweeps**. One approximate
  center is sent per detection, without filling its entire bandwidth with frames.
- Frames carry the **measured** frequency, not the channel table. Analog: the
  channel plus the carrier offset measured from the mean FM discriminator
  output of the capture (the VTX's PLL holds its average frequency on channel),
  so a VTX sitting 2 MHz off R5 is sent as 5804 or 5808. Digital: the measured
  centre of the occupied band, confirmed at a second LO position. SmartAudio
  carries whole MHz, so that is the resolution; the C5's crystal adds about
  0.1 MHz of error, and the analog estimate is only trusted within 8 MHz of the
  tuned channel (else the channel is sent).
- Analog readings within 6 MHz are one transmitter and follow its latest
  measurement; digital centres within 5 MHz share a track. One frequency found
  by both detectors is sent once.

The volatile table holds up to **32** frequencies. Observations expire after
**2 seconds** without qualifying evidence. Old saved log entries never enter
the table. This exports the scanner's qualified observations; the existing
three-contender analog comparison limit and reception limits still apply.
It is not a simultaneous measurement of every transmitter in the band.

Only the **3 strongest** live frequencies (dB above the noise floor) are sent,
cycling one frame every **60 ms** or so (the scanner loop sets the real pace), so
each of the three repeats several times a second. A weaker signal takes a slot
as soon as a stronger one goes. A separate
bounded UART task waits for transmission to finish and releases TX, keeping the
serial wait out of video decoding. Queued entries are checked for expiry again
before sending. A full table retains its fresh entries until space expires.
The table is allocated from the heap after required receiver drivers initialize.
TX uses the pinned ESP-IDF C5 UART FIFO interface without installing a receive
interrupt driver; the no-PSRAM board retains its RF SRAM linker guard.

The listener must expire its own table **3 seconds after the last announcement**
of a frequency. Each of the top 3 repeats several times a second, and a lost
one goes quiet within 2 seconds, so a
signal is dropped 2 to 5 seconds after its last detection. Evidence only arrives
while the radio scans: the all-signal menu cycles through other bands, and the
**Max** power saver turns the radio off for 8 seconds per cycle, so a steady
transmitter can drop out there. A locked channel on the Analog page renews it
continuously. There is no deletion or empty-set packet in this minimal format.
No frame means no renewal; it does not mean that the entire RF band is clear.
Muting or dismissing sound does not remove actual RF occupancy.

## Frame and serial settings

4800 baud, 8 data bits, no parity, **2 stop bits**. R5 / 5806 MHz:

```text
AA 55 09 02 16 AE 15
```

The two frequency bytes are big-endian. CRC8-DVB-S2 starts at zero and covers
`AA` through the last payload byte, using polynomial `D5`. The wire includes a
leading `00` dummy byte to establish the low preamble required by SmartAudio;
that byte is outside the frame and its CRC. A listener should synchronize on
`AA 55`, check command `09`, payload length `02` and CRC, then renew that MHz entry.

Only frequencies from 5362 through 5945 MHz are accepted. No mode, power, pit-mode,
quiet-channel suggestion or RF transmission command is sent.

Framing and the low preamble follow the [TBS SmartAudio revision 09 specification](https://www.team-blacksheep.com/media/files/tbs_smartaudio_rev09.pdf),
with the command encoding cross-checked against [Betaflight's implementation](https://github.com/betaflight/betaflight/blob/master/src/main/io/vtx_smartaudio.c).

## Build and verify

Follow [Build from source](build.md), using the recorded configuration for your
board. In `menuconfig`, enable **SignalScout occupied-video output**, or append
`sdkconfig.defaults.occupancy` to the project-relative defaults list. That file
lives under `firmware-src/` in the repository.

The menu also exposes the TX pin, minimum analog coverage, and digital contrast.
Do not overwrite a published release package with a development build.

The host regression is `firmware-src/tests/scout/test_occupancy.c`; it covers
the published TBS CRC examples, R5's packet, consecutive digital sweeps,
expiry, aliases, duplicate suppression, pacing, queue backpressure and capacity.
It is included in `tools/test_rust.cmd`. A standalone host compiler can run it:

```sh
cc -std=c11 -Wall -Wextra -Werror firmware-src/tests/scout/test_occupancy.c -o test-occupancy
./test-occupancy
```

Compilation and host tests do not establish pin voltage, UART timing or reception
on physical boards. Check the selected pad with a logic analyzer and the intended
listener before relying on the occupancy stream.
