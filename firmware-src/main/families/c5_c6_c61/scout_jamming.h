/* SPDX-License-Identifier: GPL-3.0-or-later
 * Jamming detector: a broad, sustained rise in the spectrum floor is not a
 * drone. Narrow peaks (analog channel, digital link) are ignored.
 * Conservative: many bins elevated above a slow baseline for several seconds.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <limits.h>
#ifndef SCOUT_ALERT_RAM   /* as in scout_zero.h: RTC RAM on boards without PSRAM, where main RAM is full */
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if !defined(ESP_PLATFORM) || CONFIG_SPIRAM
#define SCOUT_ALERT_RAM
#else
#include "esp_attr.h"
#define SCOUT_ALERT_RAM RTC_DATA_ATTR
#endif
#endif
#define SCOUT_JAM_BINS 64
#define SCOUT_JAM_ELEVATED_PERMILLE 400   /* 40 % of bins must be up */
#define SCOUT_JAM_RISE_CDB 800            /* 8 dB over baseline */
#define SCOUT_JAM_HOLD_US 5000000LL       /* 5 s sustained */
#define SCOUT_JAM_BASELINE_ALPHA 8        /* slow follow, ~10 s class */

typedef struct {
    int16_t baseline[SCOUT_JAM_BINS];
    int64_t elevated_since;
    bool active, seeded;
} scout_jamming_t;

static SCOUT_ALERT_RAM scout_jamming_t scout_jamming;

/* Feed one finished sweep (plot in 0.01 dB, INT16_MIN = empty). Returns true if jamming is active. */
static inline bool scout_jamming_update(const int16_t *plot, unsigned n, int64_t now) {
    if (!plot || n < 8) return scout_jamming.active;
    unsigned elevated = 0, valid = 0;
    const unsigned step = n > SCOUT_JAM_BINS ? n / SCOUT_JAM_BINS : 1;
    for (unsigned i = 0, b = 0; i < n && b < SCOUT_JAM_BINS; i += step, b++) {
        const int16_t v = plot[i];
        if (v == INT16_MIN) continue;
        valid++;
        int16_t *base = &scout_jamming.baseline[b];
        if (!scout_jamming.seeded) *base = v;
        /* An elevated bin keeps its baseline: following it would absorb a real rise before the hold ends. */
        if (v > *base + SCOUT_JAM_RISE_CDB) elevated++;
        else *base += (v - *base) / SCOUT_JAM_BASELINE_ALPHA;
    }
    if (valid) scout_jamming.seeded = true;
    const bool broad = valid >= 8 && elevated * 1000 / valid >= SCOUT_JAM_ELEVATED_PERMILLE;
    if (broad) {
        if (!scout_jamming.elevated_since) scout_jamming.elevated_since = now;
        if (now - scout_jamming.elevated_since >= SCOUT_JAM_HOLD_US) scout_jamming.active = true;
    } else {
        scout_jamming.elevated_since = 0;
        scout_jamming.active = false;
    }
    return scout_jamming.active;
}

static inline bool scout_jamming_active(void) { return scout_jamming.active; }
static inline void scout_jamming_reset(void) { scout_jamming = (scout_jamming_t){0}; }
