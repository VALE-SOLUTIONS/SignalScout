/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "scout_digital.h"
#include "../../common/wall_clock.h"

/* Profiles = unique kind + band/channel. Intervals = detect start→end (Chrono rows). */
enum { SCOUT_LOG_PROFILE_CAP = 24 };
enum { SCOUT_LOG_INTERVAL_CAP = 48 };
enum { SCOUT_LOG_CAPACITY = SCOUT_LOG_INTERVAL_CAP }; /* legacy name: max Chrono list depth */
#define SCOUT_LOG_NO_LEVEL INT32_MIN
#define SCOUT_LOG_NONE 0xFFu
enum {
    SCOUT_LOG_ANALOG, SCOUT_LOG_DIGITAL, SCOUT_LOG_O4, SCOUT_LOG_AVATAR,
    SCOUT_LOG_ELRS, SCOUT_LOG_DJI_CONTROL, SCOUT_LOG_RID_WIFI, SCOUT_LOG_RID_BLE,
    SCOUT_LOG_DJI_LINK, SCOUT_LOG_DRONE_NAME   /* add at the end: saved logs store these numbers */
};
enum { SCOUT_LOG_MODE_CHRONO = 0, SCOUT_LOG_MODE_SIGNAL = 1 };

typedef struct {
    uint32_t run, seconds;
} scout_log_stamp_t;

typedef struct {
    uint8_t kind;
    uint16_t mhz;
    int32_t strength;
    scout_log_stamp_t first;
    scout_log_stamp_t last_start;
    scout_log_stamp_t last_end;
    uint8_t open_interval;
} scout_log_profile_t;

typedef struct {
    uint8_t profile;
    scout_log_stamp_t start;
    scout_log_stamp_t end;
} scout_log_interval_t;

typedef struct {
    uint32_t run;
    uint8_t profile_count;
    uint8_t mode;
    scout_log_profile_t profiles[SCOUT_LOG_PROFILE_CAP];
    scout_log_interval_t intervals[SCOUT_LOG_INTERVAL_CAP];
} scout_log_t;

typedef struct {
    uint8_t profile;
    uint8_t interval;
    uint8_t kind;
    uint16_t mhz;
    int32_t strength;
    scout_log_stamp_t start;
    scout_log_stamp_t end;
} scout_log_row_t;

#if defined(ESP_PLATFORM) && !CONFIG_SPIRAM
#include "esp_attr.h"
#define SCOUT_LOG_RAM RTC_DATA_ATTR
#else
#define SCOUT_LOG_RAM
#endif
static SCOUT_LOG_RAM scout_log_t scout_log = { .run = 1, .mode = SCOUT_LOG_MODE_CHRONO };
static bool scout_log_dirty, scout_log_urgent;
static bool scout_log_overflow;
static bool scout_log_intervals_ready;
static SCOUT_LOG_RAM wall_clock_t scout_clock;

static void scout_log_reset_intervals(void) {
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++) {
        scout_log.intervals[i].profile = SCOUT_LOG_NONE;
        scout_log.intervals[i].start = (scout_log_stamp_t){0};
        scout_log.intervals[i].end = (scout_log_stamp_t){0};
    }
    scout_log_intervals_ready = true;
}

static void scout_log_ensure(void) {
    if (!scout_log_intervals_ready) scout_log_reset_intervals();
}

static const char *const scout_log_names[] = {
    "Analog video", "Digital signal", "Likely DJI O4", "Likely Avatar",
    "Likely ExpressLRS", "Likely DJI control", "Remote ID / Wi-Fi", "Remote ID / Bluetooth",
    "DJI-like link", "Drone name match"
};

static bool scout_log_video_digital(unsigned kind) {
    return (kind >= SCOUT_LOG_DIGITAL && kind <= SCOUT_LOG_AVATAR) || kind == SCOUT_LOG_DJI_LINK;
}

static bool scout_log_remote_id(unsigned kind) {
    return kind == SCOUT_LOG_RID_WIFI || kind == SCOUT_LOG_RID_BLE || kind == SCOUT_LOG_DRONE_NAME;
}

static unsigned scout_log_rf_kind(unsigned rf) {
    return rf == SCOUT_RF_DJI ? SCOUT_LOG_DJI_LINK : SCOUT_LOG_DIGITAL + rf - SCOUT_RF_UNKNOWN;
}

static bool scout_log_stamp_set(scout_log_stamp_t s) { return s.run != 0; }

static int64_t scout_log_stamp_key(scout_log_stamp_t s) {
    return ((int64_t)s.run << 32) | (int64_t)s.seconds;
}

static const char *scout_log_band(unsigned kind, unsigned mhz) {
    if (kind == SCOUT_LOG_ANALOG || scout_log_video_digital(kind)) return "5.8 GHz";
    if (mhz >= 5000) return "5 GHz";
    if (mhz || kind != SCOUT_LOG_RID_WIFI) return "2.4 GHz";
    return "Wi-Fi";
}

static const char *scout_log_strength_unit(unsigned kind) {
    if (scout_log_remote_id(kind)) return "dBm";
    if (kind == SCOUT_LOG_ELRS || kind == SCOUT_LOG_DJI_CONTROL) return "dBFS";
    return "dB above floor";
}

static unsigned scout_log_find_profile(unsigned kind, unsigned mhz) {
    for (unsigned index = 0; index < scout_log.profile_count; index++) {
        const scout_log_profile_t *entry = &scout_log.profiles[index];
        if (entry->kind == kind && entry->mhz == mhz) return index;
        if (scout_log_remote_id(kind) && entry->kind == kind) return index;
        if (kind == SCOUT_LOG_ANALOG && entry->kind == kind && abs((int)entry->mhz - (int)mhz) <= 10) return index;
        if (scout_log_video_digital(kind) && scout_log_video_digital(entry->kind) &&
            abs((int)entry->mhz - (int)mhz) <= 5) return index;
    }
    return scout_log.profile_count;
}

static unsigned scout_log_interval_used(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++)
        if (scout_log.intervals[i].profile != SCOUT_LOG_NONE) n++;
    return n;
}

static unsigned scout_log_list_count(void) {
    return scout_log.mode == SCOUT_LOG_MODE_SIGNAL ? scout_log.profile_count : scout_log_interval_used();
}

/* Compat for existing UI/status checks that read scout_log.count */
#define scout_log_has_entries() (scout_log_list_count() != 0)

static unsigned scout_log_alloc_interval(void) {
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++)
        if (scout_log.intervals[i].profile == SCOUT_LOG_NONE) return i;
    unsigned victim = SCOUT_LOG_INTERVAL_CAP;
    int64_t oldest = 0;
    bool have = false;
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++) {
        const scout_log_interval_t *iv = &scout_log.intervals[i];
        if (iv->profile == SCOUT_LOG_NONE || !scout_log_stamp_set(iv->end)) continue;
        const int64_t key = scout_log_stamp_key(iv->start);
        if (!have || key < oldest) { oldest = key; victim = i; have = true; }
    }
    if (!have) {
        for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++) {
            const scout_log_interval_t *iv = &scout_log.intervals[i];
            if (iv->profile == SCOUT_LOG_NONE) continue;
            const int64_t key = scout_log_stamp_key(iv->start);
            if (!have || key < oldest) { oldest = key; victim = i; have = true; }
        }
    }
    if (!have || victim >= SCOUT_LOG_INTERVAL_CAP) return SCOUT_LOG_INTERVAL_CAP;
    const uint8_t owner = scout_log.intervals[victim].profile;
    if (owner < scout_log.profile_count && scout_log.profiles[owner].open_interval == victim)
        scout_log.profiles[owner].open_interval = SCOUT_LOG_NONE;
    scout_log.intervals[victim].profile = SCOUT_LOG_NONE;
    scout_log_overflow = true;
    return victim;
}

static void scout_log_drop_oldest_profile(void) {
    if (!scout_log.profile_count) return;
    unsigned victim = 0;
    int64_t oldest = scout_log_stamp_key(scout_log.profiles[0].last_start);
    for (unsigned i = 1; i < scout_log.profile_count; i++) {
        const int64_t key = scout_log_stamp_key(scout_log.profiles[i].last_start);
        if (key < oldest) { oldest = key; victim = i; }
    }
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++) {
        if (scout_log.intervals[i].profile == victim) scout_log.intervals[i].profile = SCOUT_LOG_NONE;
        else if (scout_log.intervals[i].profile != SCOUT_LOG_NONE && scout_log.intervals[i].profile > victim)
            scout_log.intervals[i].profile--;
    }
    memmove(&scout_log.profiles[victim], &scout_log.profiles[victim + 1],
            (scout_log.profile_count - victim - 1) * sizeof(scout_log.profiles[0]));
    scout_log.profile_count--;
    scout_log_overflow = true;
}

static void scout_log_record(unsigned kind, unsigned mhz, int32_t strength, int64_t now) {
    scout_log_ensure();
    unsigned index = scout_log_find_profile(kind, mhz);
    const scout_log_stamp_t stamp = { scout_log.run, (uint32_t)(now / 1000000) };
    if (index == scout_log.profile_count) {
        if (scout_log.profile_count == SCOUT_LOG_PROFILE_CAP) scout_log_drop_oldest_profile();
        if (scout_log.profile_count == SCOUT_LOG_PROFILE_CAP) return;
        index = scout_log.profile_count++;
        scout_log.profiles[index] = (scout_log_profile_t){
            .kind = (uint8_t)kind,
            .mhz = (uint16_t)mhz,
            .strength = SCOUT_LOG_NO_LEVEL,
            .first = stamp,
            .open_interval = SCOUT_LOG_NONE,
        };
        scout_log_urgent = true;
    } else if (kind == SCOUT_LOG_ANALOG) {
        mhz = scout_log.profiles[index].mhz;
    }
    scout_log_profile_t *profile = &scout_log.profiles[index];
    if (profile->open_interval != SCOUT_LOG_NONE &&
        profile->last_start.run == stamp.run && profile->last_start.seconds == stamp.seconds &&
        (strength == SCOUT_LOG_NO_LEVEL || profile->strength == strength)) return;

    profile->kind = (uint8_t)kind;
    profile->mhz = (uint16_t)mhz;
    if (strength != SCOUT_LOG_NO_LEVEL) profile->strength = strength;
    profile->last_start = stamp;
    if (!scout_log_stamp_set(profile->first)) profile->first = stamp;

    if (profile->open_interval == SCOUT_LOG_NONE) {
        const unsigned slot = scout_log_alloc_interval();
        if (slot < SCOUT_LOG_INTERVAL_CAP) {
            scout_log.intervals[slot] = (scout_log_interval_t){ .profile = (uint8_t)index, .start = stamp };
            profile->open_interval = (uint8_t)slot;
        }
    }
    scout_log_dirty = true;
}

static void scout_log_lost(unsigned kind, unsigned mhz, int64_t now) {
    const unsigned index = scout_log_find_profile(kind, mhz);
    if (index == scout_log.profile_count) return;
    scout_log_profile_t *profile = &scout_log.profiles[index];
    const scout_log_stamp_t stamp = { scout_log.run, (uint32_t)(now / 1000000) };
    if (profile->last_start.run != scout_log.run) return;
    if (scout_log_stamp_set(profile->last_end) && profile->last_end.run == stamp.run &&
        profile->last_end.seconds >= profile->last_start.seconds) return;
    profile->last_end = stamp;
    if (profile->open_interval != SCOUT_LOG_NONE) {
        scout_log.intervals[profile->open_interval].end = stamp;
        profile->open_interval = SCOUT_LOG_NONE;
    }
    scout_log_dirty = scout_log_urgent = true;
}

static int scout_log_row_cmp(const void *a, const void *b) {
    const scout_log_row_t *ra = a, *rb = b;
    const int64_t ka = scout_log_stamp_key(ra->start), kb = scout_log_stamp_key(rb->start);
    if (ka < kb) return 1;
    if (ka > kb) return -1;
    return (int)ra->profile - (int)rb->profile;
}

static unsigned scout_log_build_rows(scout_log_row_t *rows, unsigned capacity) {
    unsigned n = 0;
    if (scout_log.mode == SCOUT_LOG_MODE_SIGNAL) {
        for (unsigned i = 0; i < scout_log.profile_count && n < capacity; i++) {
            const scout_log_profile_t *p = &scout_log.profiles[i];
            rows[n++] = (scout_log_row_t){
                .profile = (uint8_t)i,
                .interval = SCOUT_LOG_NONE,
                .kind = p->kind,
                .mhz = p->mhz,
                .strength = p->strength,
                .start = p->last_start,
                .end = p->last_end,
            };
        }
        qsort(rows, n, sizeof(rows[0]), scout_log_row_cmp);
        return n;
    }
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP && n < capacity; i++) {
        const scout_log_interval_t *iv = &scout_log.intervals[i];
        if (iv->profile == SCOUT_LOG_NONE || iv->profile >= scout_log.profile_count) continue;
        const scout_log_profile_t *p = &scout_log.profiles[iv->profile];
        rows[n++] = (scout_log_row_t){
            .profile = iv->profile,
            .interval = (uint8_t)i,
            .kind = p->kind,
            .mhz = p->mhz,
            .strength = p->strength,
            .start = iv->start,
            .end = iv->end,
        };
    }
    qsort(rows, n, sizeof(rows[0]), scout_log_row_cmp);
    return n;
}

static void scout_log_set_mode(unsigned mode) {
    const uint8_t next = mode ? SCOUT_LOG_MODE_SIGNAL : SCOUT_LOG_MODE_CHRONO;
    if (scout_log.mode == next) return;
    scout_log.mode = next;
    scout_log_dirty = scout_log_urgent = true;
}

static unsigned scout_log_profile_intervals(unsigned profile, uint8_t *out, unsigned capacity) {
    scout_log_row_t tmp[SCOUT_LOG_INTERVAL_CAP];
    unsigned built = 0;
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++) {
        const scout_log_interval_t *iv = &scout_log.intervals[i];
        if (iv->profile != profile) continue;
        tmp[built++] = (scout_log_row_t){
            .profile = (uint8_t)profile, .interval = (uint8_t)i, .start = iv->start, .end = iv->end
        };
    }
    qsort(tmp, built, sizeof(tmp[0]), scout_log_row_cmp);
    unsigned n = 0;
    for (unsigned i = 0; i < built && n < capacity; i++) out[n++] = tmp[i].interval;
    return n;
}
