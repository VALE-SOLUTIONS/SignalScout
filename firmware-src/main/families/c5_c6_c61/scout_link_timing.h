/* SPDX-License-Identifier: GPL-3.0-or-later
 * Control-link family from burst timing (A26): the Rust core boxes bursts in a spectrogram of one
 * 10 MHz slice, finds each emitter's frame period across hops and names it against the periodic
 * emitters of xng's drone-rf profiles (rust-scout/src/bursts.rs, link_profiles.rs).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    uint32_t period_us, burst_us, bw_khz;
    uint16_t bursts, hops;
    int8_t family, device;   /* -1: not named */
    uint8_t score, _pad;
} scout_link_timing_t;
_Static_assert(sizeof(scout_link_timing_t) == 20, "matches LinkTiming in bursts.rs");

/* The timing dwell: 10 MS/s, a 128-point FFT every 512 samples, max-hold u8 lines. */
#define SCOUT_LINK_RATE_IDX 3u          /* hw_rates[3] = 10 MS/s */
#define SCOUT_LINK_NFFT 128u
#define SCOUT_LINK_STEP 512u
#define SCOUT_LINK_BIN_HZ (10000000u / SCOUT_LINK_NFFT)
#define SCOUT_LINK_LINE_US (SCOUT_LINK_STEP / 10u)
#define SCOUT_LINK_SLICES 8u            /* 2405 ... 2475 MHz */
#define SCOUT_LINK_DWELL_US 1000000   /* Futaba's 15 ms frame needs about a second in one slice */

extern size_t scout_bursts_size(void);
extern bool scout_bursts_init(void *state, uint32_t nfft, uint32_t bin_hz, uint32_t line_us);
extern void scout_bursts_line(void *state, const uint8_t *line, uint32_t t_us);
extern bool scout_bursts_result(const void *state, scout_link_timing_t *out);
extern const char *scout_link_family_name(int family);
extern const char *scout_link_device_name(int device);

static inline unsigned scout_link_slice_mhz(unsigned slice) { return 2405u + 10u * (slice % SCOUT_LINK_SLICES); }

/* "FrSky 9.04 ms", or "" when nothing is named. */
static inline void scout_link_text(const scout_link_timing_t *t, char *out, size_t size) {
    if (!size) return;
    out[0] = 0;
    if (t->family < 0 || !t->period_us) return;
    const unsigned hundredths = (unsigned)((t->period_us + 5) / 10);
    snprintf(out, size, "%s %u.%02u ms", scout_link_family_name(t->family), hundredths / 100, hundredths % 100);
}
