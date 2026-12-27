# DJI recognition: evidence and scanner limits

SignalScout recognizes compatible radio patterns. A timing-family label is not a decoded model name, an aircraft count, or proof that a particular aircraft is present. This guide incorporates reviewed points from owner-supplied notes; unsupported example SSIDs remain research leads.

## What each layer establishes

| Observation | Useful evidence | Limit |
|---|---|---|
| Repeated OFDM cyclic-prefix timing | A waveform compatible with a tested timing family | Other transmitters can share timing; bandwidth or a single correlation is insufficient |
| Control-link bursts and repetition | A candidate control-link family or activity pattern | A controller may transmit without its aircraft; this does not decode telemetry |
| Wi-Fi/Bluetooth name or registered MAC prefix | A possible product family or manufacturer | Names can change; address registration is not a model/serial mapping; DJI also makes cameras and other equipment |
| Decoded Remote ID | Received identifier type/value, aircraft category and available location/system fields | Basic ID does not supply a universal model-name field or an operator's personal name; product mapping needs other evidence |

The [OpenDroneID data structures](https://github.com/opendroneid/opendroneid-core-c/blob/master/libopendroneid/opendroneid.h) distinguish the broadcast identifier, UA type, operator identifier and other message fields. A friendly label inferred from one of these should retain its provenance.

## Timing used by this implementation

These are the profiles in [digital.rs](../firmware-src/rust-scout/src/digital.rs), at **40 million complex samples/second**, supported by the committed reference recordings. They are implementation profiles, not a universal fingerprint for every mode of each product.

| Profile | Useful-symbol lag | Full symbol including prefix | Prefix length |
|---|---|---|---|
| Mini 3 / pre-O4 DJI-like | 2667 samples, about 66.675 microseconds | 2854 samples, 71.35 microseconds | 188 samples |
| DJI O4-like | 1333 samples, about 33.325 microseconds | 1427 samples, 35.675 microseconds | 94 samples |
| Avatar-like | 3657 samples, about 91.425 microseconds | 4114 samples, 102.85 microseconds | 457 samples |

The cyclic prefix copies the tail of the **same OFDM symbol**. Useful-symbol duration and full-symbol duration are different. The secondary O4 lag of 5708 samples mentioned in the [capture analysis](../tools/control-links/o4_lags.py) is 142.7 microseconds, or four full 1427-sample symbols; it is not the primary symbol period.

The detector requires high prefix coherence, a lower off-prefix comparison and consistent correlation phase across symbols. O4 uses four consecutive symbols; pre-O4 DJI and Avatar use three. Preserve negative interference tests and weak-signal positive fixtures when changing these rules. The legacy fixture filename `o3_mini3_bw10.cs8` is not evidence that the Mini 3 uses O3: DJI identifies that model's link as O2.

Do not require movement of the carrier to call a signal valid: a drone link can remain on one channel. Conversely, independently timing-matched same-family observations can move within a supported band. Combining those observations is **family tracking**, not identifying one aircraft across hops.

## Mini 3, Flip and coverage

[DJI's Mini 3 specifications](https://www.dji.com/mini-3/specs) identify O2 and list the 2.4 GHz and 5.725–5.850 GHz link bands. Test with the aircraft linked to its controller and a working camera view. A powered aircraft alone does not establish that the same video-link mode is active.

[DJI's Flip specifications](https://www.dji.com/flip/specs) identify O4 and include 5.170–5.250 GHz in addition to the 2.4 and 5.8 GHz bands, with regional qualifications. The current digital waveform recognizer accepts centres from **5650 to 5925 MHz**; its DJI timing profiles are armed at **5725–5850 MHz**. Its separate 2.4 GHz control path also calls the DJI/O4 timing matcher. It is inaccurate to say these bands use wholly unrelated waveform tests.

There is currently a **5.2 GHz waveform-classification gap**. Do not interpret silence there as an absence of a drone. Remote ID/name reception is a separate path with its own channel schedule; the waveform gap does not imply every kind of reception in that band is disabled. The main menu shares one radio among scan types, so accepted-hit pulses can arrive in groups separated by scan gaps.

[DJI's Remote ID compatibility guidance](https://support.dji.com/help/content?customId=en-us03400007747&lang=en&re=US&spaceId=34) says Mini 3 FAA Remote ID is automatically enabled with the Intelligent Flight Battery Plus from aircraft firmware V01.00.04.10. This is model-, firmware- and region-specific; do not transfer the same rule to Mini 3 Pro. Missing Remote ID must not disable the O2 waveform detector or be treated as evidence that no aircraft is transmitting.

## SSID leads that still need verification

The following examples came from the supplied notes. Their exact default spelling, suffix format, applicable models and firmware have **not** been verified here against a manufacturer document or a labelled capture. They are not newly verified database signatures.

| Candidate pattern | Current handling / required evidence |
|---|---|
| `DJI_XXXXXX` | Generic `DJI` name matching already exists; verify actual default names and suffix constraints |
| `DJI-MINI3-...`, `DJI-MINI3-PRO-...`, `DJI-FLIP-...` and similar model tokens | Already fall under generic DJI matching; a token is not proof of model; obtain labelled beacon captures |
| `MAVIC_AIR_...` | Existing case-insensitive `Mavic` prefix covers the lead; exact default remains unverified |
| `PHANTOM3_...` / `PHANTOM3-...` | Existing `Phantom` prefix covers the lead; verify per variant |
| `TELLO-...` | Existing `TELLO` prefix covers the lead; verify per variant |
| `OSMO_ACTION_...` | Camera-related lead, not a drone signature; do not add it as an aircraft detector |

The existing [name parser](../firmware-src/rust-scout/src/remote_id.rs) already excludes several DJI handheld-product terms and keeps manufacturer/name evidence labelled as possible. Do not add unsupported OUI lists or a default Wi-Fi password as drone-identification evidence. A registered prefix is a manufacturer clue, not a model or a unique aircraft ID. No SSID is required for OcuSync waveform detection.

## Live diagnosis

`SCOUT ACTIVITY?` reports accepted event counts, digital probe/timing counts, confirmation progress, the latest family/frequency, LTE-range mute state and sensitivity without pausing scanning. Compare both powered-off and linked/live-view conditions. A timing count with no accepted events points to later confirmation/filtering; zero timing counts require checking band coverage, burst sampling, centring and the matcher. Screen history and live receive activity deliberately have separate lifetimes.

Keep local ambient I/Q private unless its owner explicitly chooses to publish it. Report the sample size and operating conditions; a short successful test is not a field false-alarm or detection-rate measurement.
