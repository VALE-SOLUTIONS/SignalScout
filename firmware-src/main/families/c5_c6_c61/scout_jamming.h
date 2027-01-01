/* SPDX-License-Identifier: GPL-3.0-or-later
 * Jamming detector: a broad, sustained rise in the spectrum floor is not a
 * drone. Narrow peaks (analog channel, digital link) are ignored.
 * Conservative: many bins elevated above a slow baseline for several seconds.
 * 5.8 GHz is fed by the wideband sweep, 2.4 GHz by the ELRS looks. Being relative to a baseline, it cannot
 * see interference that was already there when the scanner started.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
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
#define SCOUT_JAM_24_PERMILLE 700         /* 2.4 GHz: one busy 40 MHz Wi-Fi channel is already 44 % of the band */
#define SCOUT_JAM_STALE_US 30000000LL     /* a band not measured for this long says nothing */
#define SCOUT_JAM_RISE_CDB 800            /* 8 dB over baseline */
#define SCOUT_JAM_HOLD_US 5000000LL       /* 5 s sustained */
#define SCOUT_JAM_BASELINE_ALPHA 8        /* slow follow, ~10 s class */

typedef struct {
    int16_t baseline[SCOUT_JAM_BINS];
    int64_t elevated_since, updated_at;
    bool active, seeded;
} scout_jamming_t;

static SCOUT_ALERT_RAM scout_jamming_t scout_jamming;      /* 5.8 GHz */
static SCOUT_ALERT_RAM scout_jamming_t scout_jamming_24;

/* Feed one finished measurement (plot in 0.01 dB, INT16_MIN = empty). Returns true if jamming is active. */
static inline bool scout_jamming_feed(scout_jamming_t *j, const int16_t *plot, unsigned n, int64_t now,
                                      unsigned permille) {
    if (!plot || n < 8) return j->active;
    if (j->updated_at && now - j->updated_at > SCOUT_JAM_STALE_US) { j->elevated_since = 0; j->active = false; }
    j->updated_at = now;
    unsigned elevated = 0, valid = 0;
    const unsigned step = (n + SCOUT_JAM_BINS - 1) / SCOUT_JAM_BINS;   /* covers the whole band */
    for (unsigned i = 0, b = 0; i < n; i += step, b++) {
        const int16_t v = plot[i];
        if (v == INT16_MIN) continue;
        valid++;
        int16_t *base = &j->baseline[b];
        if (!j->seeded) *base = v;
        /* An elevated bin keeps its baseline: following it would absorb a real rise before the hold ends. */
        if (v > *base + SCOUT_JAM_RISE_CDB) elevated++;
        else *base += (v - *base) / SCOUT_JAM_BASELINE_ALPHA;
    }
    if (valid) j->seeded = true;
    const bool broad = valid >= 8 && elevated * 1000 / valid >= permille;
    if (broad) {
        if (!j->elevated_since) j->elevated_since = now;
        if (now - j->elevated_since >= SCOUT_JAM_HOLD_US) j->active = true;
    } else {
        j->elevated_since = 0;
        j->active = false;
    }
    return j->active;
}
static inline bool scout_jamming_update(const int16_t *plot, unsigned n, int64_t now) {
    return scout_jamming_feed(&scout_jamming, plot, n, now, SCOUT_JAM_ELEVATED_PERMILLE);
}
static inline bool scout_jamming_update_24(const int16_t *plot, unsigned n, int64_t now) {
    return scout_jamming_feed(&scout_jamming_24, plot, n, now, SCOUT_JAM_24_PERMILLE);
}
/* The warning to show now, or NULL. */
static inline const char *scout_jamming_text(int64_t now) {
    const bool high = scout_jamming.active && now - scout_jamming.updated_at <= SCOUT_JAM_STALE_US;
    const bool low = scout_jamming_24.active && now - scout_jamming_24.updated_at <= SCOUT_JAM_STALE_US;
    return high && low ? "2.4 + 5.8 GHz JAMMING" : high ? "5.8 GHz JAMMING" : low ? "2.4 GHz JAMMING" : NULL;
}
/* What to speak now: 0 nothing, 1 = 2.4 GHz, 2 = 5.8 GHz, 3 = both. A band speaks when it starts, not when it
 * flickers back within 30 s. Call on every jamming step. */
#define SCOUT_JAM_REPEAT_US 30000000LL
static SCOUT_ALERT_RAM int64_t scout_jam_heard[2];
static inline unsigned scout_jamming_announce(int64_t now) {
    const unsigned bands =
        (scout_jamming.active && now - scout_jamming.updated_at <= SCOUT_JAM_STALE_US ? 2u : 0u) |
        (scout_jamming_24.active && now - scout_jamming_24.updated_at <= SCOUT_JAM_STALE_US ? 1u : 0u);
    bool fresh = false;
    for (unsigned b = 0; b < 2; b++) {
        if (!(bands >> b & 1)) continue;
        if (!scout_jam_heard[b] || now - scout_jam_heard[b] > SCOUT_JAM_REPEAT_US) fresh = true;
        scout_jam_heard[b] = now;
    }
    return fresh ? bands : 0;
}
static inline void scout_jamming_reset(void) {
    scout_jamming = (scout_jamming_t){0};
    scout_jamming_24 = (scout_jamming_t){0};
    scout_jam_heard[0] = scout_jam_heard[1] = 0;
}
