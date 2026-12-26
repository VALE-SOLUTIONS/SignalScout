# DJI digital video fixtures (A27)

Each `.cs8` file holds two 16,380-sample windows at 40 MS/s (the C5 snapshot size), int8 I/Q,
packed back to IQ10 by the test with `<< 2`. `test_digital.c` asserts `scout_rf_timing` tags
every window with the right profile when all profiles are armed.

| File | Link | Expected tag |
|---|---|---|
| `o4_avata2_bw10/20/40/60.cs8` | DJI Avata 2, O4, 10/20/40/60 MHz video | O4 (33.3 us) |
| `o4_mini4_pro_bw10/20.cs8` | DJI Mini 4 Pro, O4, 10/20 MHz video | O4 (33.3 us) |
| `o3_mini3_bw10.cs8` | DJI Mini 3, [O2 per DJI](https://www.dji.com/mini-3/specs) | DJI_15 (66.7 us) |

## Source and license

The O4 files are derived from the **RFUAV** dataset: Shi et al., [arXiv 2503.09033](https://arxiv.org/abs/2503.09033),
[huggingface.co/datasets/BEBO0o/RFUAV](https://huggingface.co/datasets/BEBO0o/RFUAV), licensed
[Apache-2.0](../../../licenses/RFUAV-Apache-2.0.txt). The Mini 3 file is derived from
`dji_mini3_20m.cs8` in [airframesio/xng](https://github.com/airframesio/xng) (d106848,
[MIT](../../../licenses/xng-LICENSE-MIT.txt) OR Apache-2.0), itself cut from RFUAV.

Changes from the original: the first 100 ms of one recording (20 MS/s for the Mini 3) was mixed to
the video-link centre, resampled to 40 MS/s and packed to IQ10 (`tools/control-links/rfuav_to40.py`);
the first two windows on which `scout_rf_timing` fires were kept and requantised to 8 bits.
