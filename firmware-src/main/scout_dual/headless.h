/* SPDX-License-Identifier: GPL-3.0-or-later
 * Headless C5 Mini logic, kept free of IDF calls so tools/test_scout_headless.c can run it on a PC. */
#pragma once
#include "ui_state.h"   /* ui_floor: median of the sweep */

#define HL_THRESHOLD_MIN 6       /* dB above the noise floor before anything lights or clicks */
#define HL_THRESHOLD_MAX 30
#define HL_THRESHOLD_DEFAULT 10
#define HL_BAR_DB 6              /* each further LED is 6 dB stronger */
#define HL_BATTERY_EMPTY_MV 3300
#define HL_BATTERY_FULL_MV 4150
#define HL_BATTERY_LOW_MV 3450

/* Mouse-wheel encoder (A, common, B). Valid Gray-code moves add +-1; one step is reported per two
 * moves, which is one detent on the usual half-cycle wheels. Bounce cancels itself. */
typedef struct { uint8_t last; int8_t moves; } hl_encoder_t;
static inline int hl_encoder_push(hl_encoder_t *e, unsigned a, unsigned b) {
    static const int8_t table[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
    unsigned now = (a ? 2u : 0u) | (b ? 1u : 0u);
    e->moves += table[(e->last << 2) | now];
    e->last = (uint8_t)now;
    if (e->moves >= 2) { e->moves = 0; return 1; }
    if (e->moves <= -2) { e->moves = 0; return -1; }
    if (now == 0 || now == 3) e->moves = 0;   /* at rest: drop half a step of bounce */
    return 0;
}

/* Strongest bin minus the median, 0 when the sweep is unusable. */
static inline unsigned hl_contrast(const scout_sweep_t *s) {
    int peak = scout_peak(s), floor = ui_floor(s);
    return peak >= 0 && floor != SCOUT_MISSING && s->level[peak] > floor ? (unsigned)(s->level[peak] - floor) : 0;
}

/* Zero: the strongest level of each bin over a few sweeps is friendly. After that only a bin that rises
 * HL_ZERO_RISE_DB above its friendly level counts. */
#define HL_ZERO_RISE_DB 10
#define HL_ZERO_SWEEPS 6
typedef struct { int8_t level[SCOUT_BINS]; unsigned sweeps; bool on; } hl_zero_t;   /* sweeps left to learn */
static inline void hl_zero_start(hl_zero_t *z) {
    memset(z->level, SCOUT_MISSING, sizeof(z->level));
    z->sweeps = HL_ZERO_SWEEPS;
    z->on = true;
}
static inline void hl_zero_learn(hl_zero_t *z, const scout_sweep_t *s) {
    if (!z->sweeps) return;
    for (unsigned i = 0; i < SCOUT_BINS; i++) if (s->level[i] > z->level[i]) z->level[i] = s->level[i];
    z->sweeps--;
}
/* Contrast of the strongest bin that is not friendly; nothing while learning. */
static inline unsigned hl_zero_contrast(const hl_zero_t *z, const scout_sweep_t *s) {
    if (!z->on) return hl_contrast(s);
    if (z->sweeps) return 0;
    const int floor = ui_floor(s);
    unsigned best = 0;
    for (unsigned i = 0; floor != SCOUT_MISSING && i < SCOUT_BINS; i++)
        if (s->level[i] > floor && s->level[i] >= z->level[i] + HL_ZERO_RISE_DB && (unsigned)(s->level[i] - floor) > best)
            best = (unsigned)(s->level[i] - floor);
    return best;
}

/* LEDs lit for a contrast: none below the threshold, then one more per HL_BAR_DB, at most 4. */
static inline unsigned hl_bar(unsigned contrast, unsigned threshold) {
    if (contrast < threshold) return 0;
    unsigned n = 1 + (contrast - threshold) / HL_BAR_DB;
    return n > 4 ? 4 : n;
}

/* Clicks per second: 2 at the threshold rising to 30, like the watch's Geiger sound. */
static inline unsigned hl_click_rate(unsigned contrast, unsigned threshold) {
    if (contrast < threshold) return 0;
    unsigned rate = 2 + (contrast - threshold) * 28 / 24;
    return rate > 30 ? 30 : rate;
}

/* Battery as 0..4 LEDs (linear between empty and full, at least one while above empty). */
static inline unsigned hl_battery_leds(int millivolts) {
    if (millivolts <= HL_BATTERY_EMPTY_MV) return 0;
    if (millivolts >= HL_BATTERY_FULL_MV) return 4;
    return 1 + (unsigned)(millivolts - HL_BATTERY_EMPTY_MV) * 3 / (HL_BATTERY_FULL_MV - HL_BATTERY_EMPTY_MV);
}

static inline unsigned hl_clamp_threshold(int threshold) {
    return threshold < HL_THRESHOLD_MIN ? HL_THRESHOLD_MIN : threshold > HL_THRESHOLD_MAX ? HL_THRESHOLD_MAX : (unsigned)threshold;
}
