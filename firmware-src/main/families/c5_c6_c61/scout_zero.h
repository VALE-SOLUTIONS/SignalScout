/* SPDX-License-Identifier: GPL-3.0-or-later
 * Zero: whatever is on air during a short listening window becomes friendly. Friendly signals stay
 * quiet and off the main menu, so they cannot hide a new one, until they come right up close.
 * The list is kept until it is cleared or the board restarts.
 * Signal mute (triple press) puts the same kind of entry on a timer: whatever is alerting is quiet
 * for 10 minutes, a further triple press makes it an hour, then until restart, then lifts it. */
#pragma once
#include "cyd_c5.h"
#include "scout_digital.h"
#include "scout_remote_id.h"

/* Without PSRAM, static data must end below the RF dump bank (sram_guard.ld): the alert tables
 * live in LP SRAM there. RTC_DATA is reloaded on every boot but a deep-sleep wake (never used). */
#if !defined(ESP_PLATFORM) || CONFIG_SPIRAM
#define SCOUT_ALERT_RAM
#else
#include "esp_attr.h"
#define SCOUT_ALERT_RAM RTC_DATA_ATTR
#endif
#include "scout_fleet.h"

/* Confidence: 0 nothing, then possible, likely, close proximity, contact imminent. */
enum { SCOUT_LEVEL_NONE, SCOUT_LEVEL_POSSIBLE, SCOUT_LEVEL_LIKELY, SCOUT_LEVEL_CLOSE, SCOUT_LEVEL_IMMINENT };

#define SCOUT_ZERO_CAPACITY 24
#define SCOUT_ZERO_WINDOW_US 15000000LL   /* two rounds of the main menu's scans */
#define SCOUT_HUSH_FOREVER UINT32_MAX
enum { SCOUT_HUSH_OFF, SCOUT_HUSH_10_MIN, SCOUT_HUSH_HOUR, SCOUT_HUSH_RESTART };
typedef struct {
    /* until: 0 = Zero friend; otherwise a signal mute, quiet until that second of uptime. */
    struct { uint32_t key, until; uint8_t kind, level; } entry[SCOUT_ZERO_CAPACITY];
    unsigned count;
    int64_t until;   /* listening until then; 0 = not listening */
    uint8_t hush;    /* the stage the current signal mutes are at */
} scout_zero_t;
static SCOUT_ALERT_RAM scout_zero_t scout_zero;

/* Keys: analog and digital = MHz, control links = 1 ELRS / 2 DJI, Remote ID = scout_rid_key(). One
 * broadcast shows up on neighbouring channels, and a digital centre wanders between sweeps. */
static inline bool scout_zero_near(unsigned kind, uint32_t a, uint32_t b) {
    const uint32_t gap = a > b ? a - b : b - a;
    return gap <= (kind == CYD_SIGNAL_ANALOG ? 10u : kind == CYD_SIGNAL_DIGITAL ? 15u : 0u);
}

static inline uint32_t scout_seconds(int64_t now) { return now > 0 ? (uint32_t)(now / 1000000) : 0; }
static inline bool scout_hush_live(const scout_zero_t *zero, unsigned i, uint32_t second) {
    return zero->entry[i].until && second < zero->entry[i].until;
}

static inline bool scout_zero_covers(const scout_zero_t *zero, unsigned kind, uint32_t key, unsigned level, int64_t now) {
    for (unsigned i = 0; i < zero->count; i++)
        if (zero->entry[i].kind == kind && scout_zero_near(kind, key, zero->entry[i].key) &&
            (!zero->entry[i].until || scout_hush_live(zero, i, scout_seconds(now))) &&
            (level < SCOUT_LEVEL_IMMINENT || zero->entry[i].level >= SCOUT_LEVEL_IMMINENT)) return true;
    return false;
}

static inline void scout_zero_add(scout_zero_t *zero, unsigned kind, uint32_t key, unsigned level) {
    for (unsigned i = 0; i < zero->count; i++)
        if (zero->entry[i].kind == kind && scout_zero_near(kind, key, zero->entry[i].key)) {
            if (level > zero->entry[i].level) zero->entry[i].level = (uint8_t)level;
            return;
        }
    if (zero->count == SCOUT_ZERO_CAPACITY) return;
    zero->entry[zero->count].kind = (uint8_t)kind;
    zero->entry[zero->count].key = key;
    zero->entry[zero->count].until = 0;
    zero->entry[zero->count++].level = (uint8_t)level;
}

/* Friend one signal (a hold on its menu card). A signal mute on it becomes a friend. Returns true
 * if it was not a friend already. */
static inline bool scout_friend_add(scout_zero_t *zero, unsigned kind, uint32_t key, unsigned level) {
    for (unsigned i = 0; i < zero->count; i++)
        if (zero->entry[i].kind == kind && scout_zero_near(kind, key, zero->entry[i].key)) {
            if (level > zero->entry[i].level) zero->entry[i].level = (uint8_t)level;
            if (!zero->entry[i].until) return false;
            zero->entry[i].until = 0;
            return true;
        }
    const unsigned before = zero->count;
    scout_zero_add(zero, kind, key, level);
    return zero->count > before;
}
/* Forget every friend and signal mute of one kind. Returns how many went. */
static inline unsigned scout_zero_forget(scout_zero_t *zero, unsigned kind) {
    unsigned kept = 0;
    for (unsigned i = 0; i < zero->count; i++)
        if (zero->entry[i].kind != kind) zero->entry[kept++] = zero->entry[i];
    const unsigned gone = zero->count - kept;
    zero->count = kept;
    return gone;
}

/* Signal mute. Expired mutes give their slots back first; a Zero friend is never shortened. */
static inline void scout_hush_prune(scout_zero_t *zero, uint32_t second) {
    unsigned kept = 0;
    for (unsigned i = 0; i < zero->count; i++)
        if (!zero->entry[i].until || scout_hush_live(zero, i, second)) zero->entry[kept++] = zero->entry[i];
    zero->count = kept;
}
static inline uint32_t scout_hush_deadline(unsigned stage, uint32_t second) {
    return stage == SCOUT_HUSH_10_MIN ? second + 600 : stage == SCOUT_HUSH_HOUR ? second + 3600 :
           stage == SCOUT_HUSH_RESTART ? SCOUT_HUSH_FOREVER : 0;
}
/* Returns true if the signal was not already quiet. */
static inline bool scout_hush_add(scout_zero_t *zero, unsigned kind, uint32_t key, unsigned level, int64_t now) {
    const uint32_t second = scout_seconds(now);
    scout_hush_prune(zero, second);
    for (unsigned i = 0; i < zero->count; i++)
        if (zero->entry[i].kind == kind && scout_zero_near(kind, key, zero->entry[i].key)) {
            if (level > zero->entry[i].level) zero->entry[i].level = (uint8_t)level;
            return false;
        }
    if (zero->count == SCOUT_ZERO_CAPACITY) return false;
    scout_zero_add(zero, kind, key, level);
    zero->entry[zero->count - 1].until = scout_hush_deadline(SCOUT_HUSH_10_MIN, second);
    zero->hush = SCOUT_HUSH_10_MIN;
    return true;
}
static inline unsigned scout_hush_count(const scout_zero_t *zero, int64_t now) {
    unsigned count = 0;
    for (unsigned i = 0; i < zero->count; i++) count += scout_hush_live(zero, i, scout_seconds(now));
    return count;
}
/* The next stage for every live mute: 10 min > 1 h > until restart > off. Returns the new stage. */
static inline unsigned scout_hush_next(scout_zero_t *zero, int64_t now) {
    const uint32_t second = scout_seconds(now);
    scout_hush_prune(zero, second);
    zero->hush = zero->hush >= SCOUT_HUSH_RESTART ? SCOUT_HUSH_OFF : (uint8_t)(zero->hush + 1);
    const uint32_t until = scout_hush_deadline(zero->hush, second);
    unsigned kept = 0;
    for (unsigned i = 0; i < zero->count; i++) {
        if (zero->entry[i].until) {
            if (!until) continue;   /* off: the mutes go, Zero friends stay */
            zero->entry[i].until = until;
        }
        zero->entry[kept++] = zero->entry[i];
    }
    zero->count = kept;
    return zero->hush;
}

/* Is this detection friendly? While listening every detection becomes so. */
static inline bool scout_friendly(unsigned kind, uint32_t key, unsigned level, int64_t now) {
    if (now < scout_zero.until) { scout_zero_add(&scout_zero, kind, key, level); return true; }
    return scout_zero_covers(&scout_zero, kind, key, level, now);
}

/* A friendly analog transmitter is wide enough to pass for a digital one at its edges. */
static inline bool scout_friendly_analog_near(unsigned mhz, int64_t now) {
    for (unsigned i = 0; i < scout_zero.count; i++)
        if (scout_zero.entry[i].kind == CYD_SIGNAL_ANALOG &&
            (!scout_zero.entry[i].until || scout_hush_live(&scout_zero, i, scout_seconds(now))) && mhz + 25 >= scout_zero.entry[i].key &&
            mhz <= scout_zero.entry[i].key + 25) return true;
    return false;
}

/* Confidence from the uncalibrated display scales (digital: 0.01 dB over the band floor, control: dBFS,
 * Remote ID: dBm). shortcut: thresholds not field-measured; tune with real flights. */
static inline unsigned scout_digital_level(const scout_rf_hit_t *hit) {
    return hit->contrast >= 2800 ? SCOUT_LEVEL_IMMINENT : hit->contrast >= 2000 ? SCOUT_LEVEL_CLOSE :
           hit->kind == SCOUT_RF_UNKNOWN ? SCOUT_LEVEL_POSSIBLE : SCOUT_LEVEL_LIKELY;
}
static inline unsigned scout_control_level(int dbfs) {
    return dbfs >= -18 ? SCOUT_LEVEL_IMMINENT : dbfs >= -30 ? SCOUT_LEVEL_CLOSE :
           dbfs >= -55 ? SCOUT_LEVEL_LIKELY : SCOUT_LEVEL_POSSIBLE;
}
static inline unsigned scout_rid_level(int dbm) {
    return dbm >= -55 ? SCOUT_LEVEL_IMMINENT : dbm >= -70 ? SCOUT_LEVEL_CLOSE :
           dbm >= -85 ? SCOUT_LEVEL_LIKELY : SCOUT_LEVEL_POSSIBLE;
}

static inline uint32_t scout_rid_key(const scout_rid_packet_t *packet) {
    if (!packet->title && packet->report.operator_id[0]) {
        const uint32_t id = scout_rid_hash((const uint8_t *)packet->report.operator_id, strlen(packet->report.operator_id));
        return id ^ ((uint32_t)packet->report.operator_type << 24);
    }
    uint32_t hash = 2166136261u;   /* FNV-1a of the ID, or of the radio address until one arrives */
    if (packet->report.id[0]) for (const char *c = packet->report.id; *c; c++) hash = (hash ^ (uint8_t)*c) * 16777619u;
    else for (unsigned i = 0; i < sizeof(packet->source); i++) hash = (hash ^ packet->source[i]) * 16777619u;
    return hash;
}
/* A randomized (locally administered) radio address changes every few minutes, so until an ID
 * arrives such a sender has no identity that Zero could remember. */
static inline bool scout_rid_stable(const scout_rid_packet_t *packet) {
    return packet->report.operator_id[0] || packet->report.id[0] || !(packet->source[0] & 2);
}
/* A recent aircraft (or name match) that is not friendly. */
static inline bool scout_rid_wanted(const scout_rid_entry_t *entry, int64_t now) {
    if (!scout_rid_fresh(entry, now)) return false;
    const uint32_t key = scout_rid_key(&entry->packet);
    const unsigned level = scout_rid_level(entry->packet.rssi);
    if (level < SCOUT_LEVEL_IMMINENT && scout_fleet_friend(&entry->packet)) return false;
    if (!scout_rid_stable(&entry->packet)) return now < scout_zero.until ? false : !scout_zero_covers(&scout_zero, CYD_SIGNAL_REMOTE_ID, key, level, now);
    return !scout_friendly(CYD_SIGNAL_REMOTE_ID, key, level, now);
}
static inline unsigned scout_rid_wanted_count(const scout_rid_entry_t *list, int64_t now) {
    unsigned count = 0;
    for (unsigned i = 0; list && i < SCOUT_RID_CAPACITY; ++i) if (scout_rid_wanted(&list[i], now)) ++count;
    return count;
}
