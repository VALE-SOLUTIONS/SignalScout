/* SPDX-License-Identifier: GPL-3.0-or-later
 * Adaptive baseline: slow floor follow so steady emitters disappear.
 * New energy is the excess over the baseline. Peak decay is faster than
 * the floor so a brief hit does not raise the floor permanently.
 */
#pragma once
#include <stdint.h>
#include <limits.h>

#define SCOUT_BASELINE_BINS 128
#define SCOUT_BASELINE_FLOOR_ALPHA 16   /* ~10 s at 1 Hz sweeps */
#define SCOUT_BASELINE_PEAK_ALPHA  8    /* ~5 s decay */

typedef struct {
    int16_t floor[SCOUT_BASELINE_BINS];
    int16_t peak[SCOUT_BASELINE_BINS];
} scout_baseline_t;

static scout_baseline_t scout_baseline;

static inline void scout_baseline_update(const int16_t *plot, unsigned n) {
    if (!plot || !n) return;
    const unsigned step = n > SCOUT_BASELINE_BINS ? n / SCOUT_BASELINE_BINS : 1;
    for (unsigned i = 0, b = 0; i < n && b < SCOUT_BASELINE_BINS; i += step, b++) {
        const int16_t v = plot[i];
        if (v == INT16_MIN) continue;
        int16_t *f = &scout_baseline.floor[b];
        int16_t *p = &scout_baseline.peak[b];
        if (*f == 0) *f = v;
        else *f += (v - *f) / SCOUT_BASELINE_FLOOR_ALPHA;
        if (v > *p) *p = v;
        else *p -= (*p - v) / SCOUT_BASELINE_PEAK_ALPHA;
    }
}

/* Excess over the slow floor in 0.01 dB. Positive = new energy. */
static inline int scout_baseline_excess(unsigned bin) {
    if (bin >= SCOUT_BASELINE_BINS) return 0;
    const int16_t f = scout_baseline.floor[bin];
    const int16_t p = scout_baseline.peak[bin];
    return (int)p - (int)f;
}

static inline void scout_baseline_reset(void) { scout_baseline = (scout_baseline_t){0}; }
