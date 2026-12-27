/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "scout_mute_ranges.h"

/* SCOUT_RF_DJI: the 15 kHz OFDM of OcuSync before O4. LTE in the same band has the same timing, hence "-like". */
enum { SCOUT_RF_NONE, SCOUT_RF_UNKNOWN, SCOUT_RF_O4, SCOUT_RF_AVATAR, SCOUT_RF_DJI };
static inline const char *scout_rf_name(unsigned kind) {
    static const char *const names[] = {"", "Digital signal", "Likely DJI O4", "Likely Avatar", "DJI-like link"};
    return names[kind];
}
enum { SCOUT_TIMING_O4 = 1, SCOUT_TIMING_AVATAR = 2, SCOUT_TIMING_DJI_15 = 4 };

typedef struct {
    int32_t offset_khz;
    uint32_t width_khz, contrast;
} scout_rf_shape_t;

typedef struct { uint32_t power, coherence; } scout_rf_quality_t;

typedef struct {
    uint16_t mhz, width_khz;
    uint16_t contrast;
    uint8_t kind;
} scout_rf_hit_t;

typedef struct {
    scout_rf_hit_t best, shown;
    uint16_t tracking_mhz;
    uint8_t seen, family_checks, family, missed;
} scout_rf_track_t;

#if defined(SCOUT_RUST_CORE)
extern void scout_rf_shape(const int16_t *, scout_rf_shape_t *);
extern uint32_t scout_rf_timing(const uint32_t *, size_t, uint32_t, scout_rf_quality_t *);
extern unsigned scout_elrs_chirps(const uint32_t *, size_t, const int16_t *, scout_rf_quality_t *);
#endif

static inline bool scout_rf_near(unsigned a, unsigned b) {
    return a > b ? a - b <= 5 : b - a <= 5;
}

/* These are family observations, not an aircraft identity. Independently matched DJI
 * waveforms may change channel inside the video band; generic energy may not. */
static inline bool scout_rf_hop_family(unsigned kind) {
    return kind == SCOUT_RF_O4 || kind == SCOUT_RF_DJI;
}
static inline bool scout_rf_same_family(unsigned kind, unsigned other, unsigned mhz, unsigned previous) {
    return scout_rf_hop_family(kind) && kind == other &&
           mhz >= 5725 && mhz <= 5850 && previous >= 5725 && previous <= 5850;
}

/* True if this digital centre is inside any user mute range (including the LTE preset). */
static inline bool scout_rf_muted(uint16_t mhz) {
    return scout_mute_covers(mhz);
}

static inline bool scout_rf_finish_sweep(scout_rf_track_t *track) {
    const scout_rf_hit_t hit = track->best, before = track->shown;
    track->best = (scout_rf_hit_t){0};
    const bool hopping = scout_rf_same_family(hit.kind,track->family,hit.mhz,track->tracking_mhz);
    if (!hit.kind || (!scout_rf_near(hit.mhz, track->tracking_mhz) && !hopping)) {
        track->tracking_mhz = hit.mhz;
        track->seen = track->family_checks = 0;
        track->family = SCOUT_RF_NONE;
    }
    if (hopping) track->tracking_mhz = hit.mhz;
    if (hit.kind) {
        if (track->seen < 3) track->seen++;
        if (hit.kind == SCOUT_RF_UNKNOWN) {
            if (track->family_checks) track->family_checks--;
        } else {
            if (track->family != hit.kind) track->family_checks = 0;
            track->family = hit.kind;
            if (track->family_checks < 3) track->family_checks++;
        }
    }
    if (track->seen >= 2) {
        const bool same = before.kind && (scout_rf_near(hit.mhz, before.mhz) ||
                          scout_rf_same_family(hit.kind,before.kind,hit.mhz,before.mhz));
        const bool named = track->family_checks >= 3 ||
                           (same && before.kind == track->family && track->family_checks == 2);
        if (!same || hopping) track->shown = hit;
        track->shown.kind = named ? track->family : SCOUT_RF_UNKNOWN;
        track->missed = 0;
    } else if (track->shown.kind && ++track->missed >= 2) {
        track->shown = (scout_rf_hit_t){0};
        track->missed = 0;
    }
    return track->shown.kind != before.kind || track->shown.mhz != before.mhz;
}

/* Minimum dwell: a digital link must stay on air this long before it clicks, flashes or speaks.
 * Wi-Fi bursts pass the sweep checks now and then but rarely hold a frequency for seconds. */
#define SCOUT_RF_DWELL_US 2000000LL
typedef struct { uint16_t mhz; uint8_t family; int64_t since; } scout_rf_dwell_t;
static inline bool scout_rf_dwelt(scout_rf_dwell_t *d, unsigned mhz, int64_t now) {
    if (!mhz || scout_rf_muted(mhz)) { *d = (scout_rf_dwell_t){0}; return false; }
    const unsigned gap = mhz > d->mhz ? mhz - d->mhz : d->mhz - mhz;
    if (!d->mhz || gap > 15) d->since = now;   /* a centre wanders a few MHz between sweeps */
    d->mhz = (uint16_t)mhz;
    return now - d->since >= SCOUT_RF_DWELL_US;
}

static inline bool scout_rf_dwelt_hit(scout_rf_dwell_t *d, scout_rf_hit_t hit, int64_t now) {
    if (!scout_rf_muted(hit.mhz) && scout_rf_same_family(hit.kind,d->family,hit.mhz,d->mhz))
        d->mhz = hit.mhz;   /* retain dwell across independently confirmed same-family hops */
    const bool ready = scout_rf_dwelt(d,hit.kind ? hit.mhz : 0,now);
    d->family = d->mhz ? hit.kind : SCOUT_RF_NONE;
    return ready;
}
