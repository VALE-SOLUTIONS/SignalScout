/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "scout_digital.h"
#include "scout_profile_config.h"
#include "../../common/wall_clock.h"

/* Profiles = unique kind + band/channel. Intervals = detect start→end (Time list rows). */
enum { SCOUT_LOG_PROFILE_CAP = 24 };
enum { SCOUT_LOG_INTERVAL_CAP = 48 };
enum { SCOUT_LOG_CAPACITY = SCOUT_LOG_INTERVAL_CAP }; /* legacy name: max Time list depth */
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

/* Append-only preferences keep the existing v2 profile/interval layout migratable. */
typedef struct { char name[25]; uint8_t muted; } scout_log_preferences_t;
typedef struct {
    uint32_t run;
    uint8_t profile_count;
    uint8_t mode;
    scout_log_profile_t profiles[SCOUT_LOG_PROFILE_CAP];
    scout_log_interval_t intervals[SCOUT_LOG_INTERVAL_CAP];
    scout_log_preferences_t preferences[SCOUT_LOG_PROFILE_CAP];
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
typedef struct { int32_t strength; int64_t seen; bool active; } scout_log_live_t;
/* Live readings (576 B) are heap-allocated on first use: a static array would grow BSS, which the
 * C5 RF dump guard forbids. Every reader tolerates NULL (allocation failure = no live readings). */
static scout_log_live_t *scout_log_live;
static scout_log_live_t *scout_log_live_get(void) {
    if (!scout_log_live) scout_log_live = calloc(SCOUT_LOG_PROFILE_CAP, sizeof(*scout_log_live));
    return scout_log_live;
}
static void scout_log_live_clear(void) {
    if (scout_log_live) memset(scout_log_live, 0, SCOUT_LOG_PROFILE_CAP * sizeof(*scout_log_live));
}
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

static bool scout_log_set_name(unsigned index, const char *name) {
    if (index >= scout_log.profile_count || !name || strlen(name) >= sizeof(scout_log.preferences[0].name)) return false;
    for (const char *c = name; *c; c++) if ((unsigned char)*c < 32 || (unsigned char)*c > 126) return false;
    strcpy(scout_log.preferences[index].name, name);
    scout_log_dirty = scout_log_urgent = true;
    return true;
}
static bool scout_log_set_alarm(unsigned index, bool enabled) {
    if (index >= scout_log.profile_count) return false;
    scout_log.preferences[index].muted = !enabled;
    scout_log_dirty = scout_log_urgent = true;
    return true;
}
static bool scout_log_alarm(unsigned kind, unsigned mhz) {
    const unsigned i = scout_log_find_profile(kind, mhz);
    return i >= scout_log.profile_count || !scout_log.preferences[i].muted;
}
static void scout_log_wipe_names(void) {
    for (unsigned i = 0; i < scout_log.profile_count; i++) memset(scout_log.preferences[i].name,0,sizeof(scout_log.preferences[i].name));
    scout_log_dirty = scout_log_urgent = true;
}
static void scout_log_wipe_timelines(void) {
    scout_log_reset_intervals();
    for (unsigned i = 0; i < scout_log.profile_count; i++) scout_log.profiles[i].open_interval = SCOUT_LOG_NONE;
    scout_log_dirty = scout_log_urgent = true;
}
static bool scout_log_forget(unsigned victim) {
    if (victim >= scout_log.profile_count) return false;
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++) {
        if (scout_log.intervals[i].profile == victim) scout_log.intervals[i].profile = SCOUT_LOG_NONE;
        else if (scout_log.intervals[i].profile != SCOUT_LOG_NONE && scout_log.intervals[i].profile > victim)
            scout_log.intervals[i].profile--;
    }
    const unsigned tail = scout_log.profile_count - victim - 1;
    memmove(&scout_log.profiles[victim], &scout_log.profiles[victim+1], tail*sizeof(scout_log.profiles[0]));
    if (scout_log_live) memmove(&scout_log_live[victim], &scout_log_live[victim+1], tail*sizeof(scout_log_live[0]));
    memmove(&scout_log.preferences[victim], &scout_log.preferences[victim+1], tail*sizeof(scout_log.preferences[0]));
    scout_log.profile_count--;
    scout_log.preferences[scout_log.profile_count] = (scout_log_preferences_t){0};
    if (scout_log_live) scout_log_live[scout_log.profile_count] = (scout_log_live_t){0};
    scout_log_dirty = scout_log_urgent = true;
    return true;
}
static void scout_log_drop_oldest_profile(void) {
    if (!scout_log.profile_count) return;
    unsigned victim = 0;
    int64_t oldest = scout_log_stamp_key(scout_log.profiles[0].last_start);
    for (unsigned i = 1; i < scout_log.profile_count; i++) {
        const int64_t key = scout_log_stamp_key(scout_log.profiles[i].last_start);
        if (key < oldest) { oldest = key; victim = i; }
    }
    scout_log_forget(victim);
    scout_log_overflow = true;
}

static void scout_log_record(unsigned kind, unsigned mhz, int32_t strength, int64_t now) {
    scout_log_ensure();
    const unsigned group = kind == SCOUT_LOG_ANALOG ? 0 : scout_log_video_digital(kind) ? 1 : scout_log_remote_id(kind) ? 3 : 2;
    if (!(scout_profile_config.enabled_types & (1u << group))) return;
    if (mhz >= 5000 && (!(scout_profile_config.bands & 1) || mhz < scout_profile_config.min_mhz || mhz > scout_profile_config.max_mhz)) return;
    if (mhz < 5000 && !(scout_profile_config.bands & 2)) return;
    unsigned index = scout_log_find_profile(kind, mhz);
    const scout_log_stamp_t stamp = { scout_log.run, (uint32_t)(now / 1000000) };
    if (index == scout_log.profile_count) {
        if (scout_log.profile_count >= scout_profile_config.profile_limit) scout_log_drop_oldest_profile();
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
    scout_log_live_t *live_slot = scout_log_live_get();
    if (live_slot) live_slot[index] = (scout_log_live_t){strength, now, true};
    scout_log_profile_t *profile = &scout_log.profiles[index];
    if (profile->open_interval != SCOUT_LOG_NONE &&
        profile->last_start.run == stamp.run && profile->last_start.seconds == stamp.seconds &&
        (strength == SCOUT_LOG_NO_LEVEL || profile->strength == strength)) return;

    profile->kind = (uint8_t)kind;
    profile->mhz = (uint16_t)mhz;
    if (strength != SCOUT_LOG_NO_LEVEL && strength > profile->strength) profile->strength = strength;
    if (!scout_log_stamp_set(profile->first)) profile->first = stamp;

    if (profile->open_interval == SCOUT_LOG_NONE) {
        unsigned count=0, oldest=SCOUT_LOG_INTERVAL_CAP;
        for (unsigned i=0;i<SCOUT_LOG_INTERVAL_CAP;i++) if (scout_log.intervals[i].profile==index) {
            count++;
            if (oldest==SCOUT_LOG_INTERVAL_CAP || scout_log_stamp_key(scout_log.intervals[i].start)<scout_log_stamp_key(scout_log.intervals[oldest].start)) oldest=i;
        }
        while (count>=scout_profile_config.timeline_limit && oldest<SCOUT_LOG_INTERVAL_CAP) {
            scout_log.intervals[oldest].profile=SCOUT_LOG_NONE;count--;
            oldest=SCOUT_LOG_INTERVAL_CAP;
            for (unsigned i=0;i<SCOUT_LOG_INTERVAL_CAP;i++) if(scout_log.intervals[i].profile==index &&
                (oldest==SCOUT_LOG_INTERVAL_CAP || scout_log_stamp_key(scout_log.intervals[i].start)<scout_log_stamp_key(scout_log.intervals[oldest].start)))oldest=i;
        }
        profile->last_start = stamp;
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
    if (scout_log_live) scout_log_live[index].active = false;
    scout_log_profile_t *profile = &scout_log.profiles[index];
    const scout_log_stamp_t stamp = { scout_log.run, (uint32_t)(now / 1000000) };
    if (profile->last_start.run != scout_log.run) return;
    if (profile->open_interval == SCOUT_LOG_NONE) return;
    profile->last_end = stamp;
    if (profile->open_interval != SCOUT_LOG_NONE) {
        scout_log.intervals[profile->open_interval].end = stamp;
        profile->open_interval = SCOUT_LOG_NONE;
    }
    scout_log_dirty = scout_log_urgent = true;
}

/* Receiver-side "no sync/hits right now" hints close a timeline entry only once the Detection
 * Timeout has passed since the last detection; scout_log_expire() closes it at last-seen + timeout. */
static void scout_log_lost_timeout(unsigned kind, unsigned mhz, int64_t now) {
    const unsigned index = scout_log_find_profile(kind, mhz);
    if (index == scout_log.profile_count) return;
    if (scout_log_live && scout_log_live[index].active &&
        now - scout_log_live[index].seen < (int64_t)scout_profile_config.detection_timeout_s*1000000) return;
    scout_log_lost(kind, mhz, now);
}

/* Normalized receiver display scale, not a calibrated cross-radio power measurement. */
static unsigned scout_log_strength_percent(unsigned kind, int32_t strength) {
    if (strength==SCOUT_LOG_NO_LEVEL) return 0;
    int value = scout_log_remote_id(kind) || kind==SCOUT_LOG_ELRS || kind==SCOUT_LOG_DJI_CONTROL ?
        (strength+100)*100/65 : strength*100/40;
    return value<1 ? 1 : value>100 ? 100 : (unsigned)value;
}
typedef struct { uint8_t kind, percent; bool active; int32_t strength; uint16_t mhz; } scout_type_reading_t;
static void scout_log_type_readings(int64_t now, scout_type_reading_t out[10]) {
    for (unsigned k=0;k<10;k++) out[k]=(scout_type_reading_t){.kind=k};
    for (unsigned i=0;scout_log_live && i<scout_log.profile_count;i++) {
        const scout_log_profile_t *p=&scout_log.profiles[i];
        const scout_log_live_t *live=&scout_log_live[i];
        if (!live->active || now<live->seen || now-live->seen >= (int64_t)scout_profile_config.detection_timeout_s*1000000) continue;
        const unsigned percent=scout_log_strength_percent(p->kind,live->strength);
        if (!out[p->kind].active || live->strength>out[p->kind].strength)
            out[p->kind]=(scout_type_reading_t){p->kind,percent,true,live->strength,p->mhz};
    }
    /* Insertion sort: inactive rows retain deterministic kind order, ties are stable. */
    for (unsigned i=1;i<10;i++) {
        const scout_type_reading_t row=out[i]; unsigned j=i;
        while(j && (row.active>out[j-1].active || (row.active && out[j-1].active && row.percent>out[j-1].percent))) {out[j]=out[j-1];j--;}
        out[j]=row;
    }
}
static void scout_log_expire(int64_t now) {
    for (unsigned i=0;scout_log_live && i<scout_log.profile_count;i++) {
        const scout_log_live_t live=scout_log_live[i];
        if (live.active && now-live.seen >= (int64_t)scout_profile_config.detection_timeout_s*1000000)
            scout_log_lost(scout_log.profiles[i].kind,scout_log.profiles[i].mhz,live.seen+(int64_t)scout_profile_config.detection_timeout_s*1000000);
    }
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
