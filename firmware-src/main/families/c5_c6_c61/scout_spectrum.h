/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <limits.h>
#include "scout_layout.h"
/* Lowered from 5362 so the lower digital channels are covered.
 * tuning.h says the path is exact from 4790; 4990 is the practical floor
 * until a bench check confirms sensitivity at 5000-5300. */
#define SCOUT_BAND_LOW 4990
#define SCOUT_BAND_MIDDLE 5800
#define SCOUT_BAND_HIGH 5945
#define SCOUT_SWEEP_KEEP 30
#define SCOUT_SWEEP_STEPS ((SCOUT_BAND_HIGH-SCOUT_BAND_LOW+SCOUT_SWEEP_KEEP-1)/SCOUT_SWEEP_KEEP)
/* Peak hold: the strongest bin of each finished sweep, kept until the page or band changes. */
typedef struct { int16_t level; uint16_t bin; uint8_t valid; } scout_peak_t;
static inline void scout_peak_update(scout_peak_t *ever, const int16_t *plot, unsigned n) {
    unsigned bin = 0;
    for (unsigned i = 1; i < n; i++) if (plot[i] > plot[bin]) bin = i;
    if (plot[bin] == INT16_MIN || (ever->valid && plot[bin] <= ever->level)) return;
    *ever = (scout_peak_t){.level = plot[bin], .bin = (uint16_t)bin, .valid = 1};
}
/* Spectrum page < >: the next peak below (dir -1) or above (dir +1) bin from, or -1 if none. A peak is
 * the highest bin within SCOUT_PEAK_SPAN either side (the first of a flat top) and stands
 * SCOUT_PEAK_RISE (0.01 dB) over the sweep's floor, so the noise between signals is skipped. */
#define SCOUT_PEAK_SPAN 4
#define SCOUT_PEAK_RISE 300
static inline int scout_peak_next(const int16_t *plot, unsigned n, int from, int dir) {
    int16_t floor = INT16_MAX;
    for (unsigned i = 0; i < n; i++) if (plot[i] != INT16_MIN && plot[i] < floor) floor = plot[i];
    if (floor == INT16_MAX) return -1;
    for (int i = from + dir; i >= 0 && i < (int)n; i += dir) {
        if (plot[i] == INT16_MIN || plot[i] - floor < SCOUT_PEAK_RISE) continue;
        bool top = true;
        for (int j = i - SCOUT_PEAK_SPAN; top && j <= i + SCOUT_PEAK_SPAN; j++)
            if (j >= 0 && j < (int)n && j != i && (plot[j] > plot[i] || (j < i && plot[j] == plot[i]))) top = false;
        if (top) return i;
    }
    return -1;
}
#ifdef SCOUT_RUST_CORE
extern int rust_scout_frequency_x(int);
extern void rust_scout_spectrum_add(int16_t *,unsigned,const int16_t *);
extern int32_t rust_scout_signal_score(const int16_t *);
#define scout_frequency_x rust_scout_frequency_x
#define scout_spectrum_add rust_scout_spectrum_add
#define scout_signal_score rust_scout_signal_score
#else
/* Two linear halves put 5800 MHz at the physical midpoint without relabeling data. */
static int scout_frequency_x(int khz) {
    int middle=SCOUT_SPEC_W/2;
    if(khz<=SCOUT_BAND_LOW*1000)return 0;
    if(khz>=SCOUT_BAND_HIGH*1000)return SCOUT_SPEC_W-1;
    if(khz<=SCOUT_BAND_MIDDLE*1000)
        return ((khz-SCOUT_BAND_LOW*1000)*middle+(SCOUT_BAND_MIDDLE-SCOUT_BAND_LOW)*500)/((SCOUT_BAND_MIDDLE-SCOUT_BAND_LOW)*1000);
    return middle+((khz-SCOUT_BAND_MIDDLE*1000)*(SCOUT_SPEC_W-1-middle)+(SCOUT_BAND_HIGH-SCOUT_BAND_MIDDLE)*500)/((SCOUT_BAND_HIGH-SCOUT_BAND_MIDDLE)*1000);
}
static void scout_spectrum_add(int16_t *plot,unsigned centre,const int16_t *bins) {
    for(int j=32;j<224;j++) {
        int khz=(int)centre*1000+(j-128)*40000/256;
        if(khz<SCOUT_BAND_LOW*1000 || khz>SCOUT_BAND_HIGH*1000)continue;
        int x=scout_frequency_x(khz);
        if(bins[j]>plot[x])plot[x]=bins[j];
    }
}

static int32_t scout_signal_score(const int16_t *bins) {
    int32_t score = INT32_MIN;
    for (int i = 64; i <= 192; i++) {
        int offset = i < 128 ? 128 - i : i - 128;
        if (offset < 2 || bins[i] == INT16_MIN) continue;
        int32_t centered = bins[i] - 16 * offset;
        if (centered > score) score = centered;
    }
    return score;
}

#endif
