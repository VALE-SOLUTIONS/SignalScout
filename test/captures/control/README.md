# Control-link timing fixtures (A26)

Each `.lt` file is about 0.4-1 s of one radio's 2.4 GHz control link, seen the way the C5 timing
dwell sees it: a 10 MHz slice at 10 MS/s, a 128-point FFT line every 51.2 us. The suffix is the
slice centre in MHz from the recording centre (`p30` = +30, `m20` = -20).

| File | Radio | Detector result (test asserts) |
|---|---|---|
| `flysky_fs_i6x_p30.lt` | FlySky FS-i6X | FlySky, 3850 us |
| `frsky_x9d_p00.lt` | FrSky X9D+ 2019 | FrSky, 9036 us |
| `futaba_t18sz_m20.lt` | Futaba T18SZ | Futaba, 15000 us |
| `elrs_jumper_t14_p00.lt` | Jumper T14 (ExpressLRS) | ExpressLRS, 20000 us |
| `radiolink_at9s_p30.lt` | RadioLink AT9S Pro | RadioLink, 6003 us |
| `wfly_et16s_p00.lt` | WFLY ET16S | WFLY, 3601 us |

## Source and license

Derived from the **RFUAV** dataset: Shi et al., "RFUAV: A Benchmark Dataset for Unmanned Aerial
Vehicle Detection and Identification", [arXiv 2503.09033](https://arxiv.org/abs/2503.09033),
[huggingface.co/datasets/BEBO0o/RFUAV](https://huggingface.co/datasets/BEBO0o/RFUAV), licensed
[Apache-2.0](../../../licenses/RFUAV-Apache-2.0.txt).

Changes from the original: the first second of one recording per radio was cut
(`tools/control-links/rfuav_fetch.py`), mixed to the slice centre, resampled from 100 to 10 MS/s,
packed to 10-bit IQ and turned into u8 spectrogram lines (`rfuav_dwell.py`). `make_fixture.py`
then kept only the per-bin noise floor and the cells 13 dB or more above it; the test regenerates
the noise below that with a fixed seed. These files are not the original recordings.
