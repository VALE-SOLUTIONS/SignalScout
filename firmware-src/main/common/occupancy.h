/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SCOUT_OCCUPANCY_CAPACITY = 32, SCOUT_OCCUPANCY_ANALOG = 1, SCOUT_OCCUPANCY_DIGITAL = 2, SCOUT_OCCUPANCY_TOP = 3 };
#define SCOUT_OCCUPANCY_TTL_US 2000000LL     /* stop announcing 2 s after the last evidence */
#define SCOUT_OCCUPANCY_GAP_US 60000LL       /* one frame each 60 ms, cycling the strongest 3: listeners drop after 3 s */

typedef struct {
    int64_t seen;
    uint32_t pass;
    int16_t level;   /* dB above the noise floor: ranks the top 3 */
    uint16_t mhz;    /* the latest measured frequency, not a channel-table value */
    uint8_t kind, checks;
} scout_occupied_t;
typedef struct {
    scout_occupied_t entries[SCOUT_OCCUPANCY_CAPACITY];
    int64_t next_frame;
    unsigned cursor;
} scout_occupancy_t;

static inline uint8_t scout_smartaudio_crc(const uint8_t *bytes, size_t length) {
    uint8_t crc = 0;
    for (size_t i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint8_t)((crc << 1) ^ ((crc & 0x80) ? 0xd5 : 0));
    }
    return crc;
}
static inline bool scout_smartaudio_frame(uint16_t mhz, uint8_t frame[7]) {
    if (mhz < 5362 || mhz > 5945) return false;
    frame[0] = 0xaa; frame[1] = 0x55; frame[2] = 0x09; frame[3] = 2;
    frame[4] = mhz >> 8; frame[5] = mhz & 255;
    frame[6] = scout_smartaudio_crc(frame, 6);
    return true;
}
static inline bool scout_occupied_fresh(const scout_occupied_t *entry, int64_t now) {
    return entry->mhz && now >= entry->seen && now - entry->seen < SCOUT_OCCUPANCY_TTL_US;
}
/* Only qualified observations reach this function. Repeated windows in one digital
 * sweep cannot count as two independent confirmations. No persisted log is used. */
static inline void scout_occupancy_observe(scout_occupancy_t *table, uint16_t mhz, unsigned kind,
                                          uint32_t pass, int level, int64_t now) {
    if (mhz < 5362 || mhz > 5945 || (kind != SCOUT_OCCUPANCY_ANALOG && kind != SCOUT_OCCUPANCY_DIGITAL)) return;
    unsigned slot = SCOUT_OCCUPANCY_CAPACITY;
    for (unsigned i = 0; i < SCOUT_OCCUPANCY_CAPACITY; ++i) {
        scout_occupied_t *entry = &table->entries[i];
        if (scout_occupied_fresh(entry, now) && entry->kind == kind &&
            (entry->mhz > mhz ? entry->mhz - mhz : mhz - entry->mhz) <=
                (kind == SCOUT_OCCUPANCY_DIGITAL ? 5 : 6)) {
            slot = i; break;
        }
        if (!scout_occupied_fresh(entry, now) && slot == SCOUT_OCCUPANCY_CAPACITY) slot = i;
    }
    if (slot == SCOUT_OCCUPANCY_CAPACITY) return; /* bounded: never evict a fresh occupied frequency */
    scout_occupied_t *entry = &table->entries[slot];
    if (!scout_occupied_fresh(entry, now))
        *entry = (scout_occupied_t){.kind=(uint8_t)kind};
    if (kind == SCOUT_OCCUPANCY_ANALOG) entry->checks = 2;
    else if (!entry->checks || pass != entry->pass) {
        entry->checks = entry->checks && pass == entry->pass + 1 ? 2 : 1;
    }
    entry->mhz = mhz;   /* follow the measurement, so a drifting transmitter keeps one entry */
    entry->level = (int16_t)(level < -32768 ? -32768 : level > 32767 ? 32767 : level);
    entry->pass = pass;
    entry->seen = now;
}
/* The strongest qualified frequencies, distinct, strongest first. Returns how many (at most SCOUT_OCCUPANCY_TOP). */
static inline unsigned scout_occupancy_top(const scout_occupancy_t *table, int64_t now, uint16_t top[SCOUT_OCCUPANCY_TOP]) {
    int16_t levels[SCOUT_OCCUPANCY_TOP];
    unsigned count = 0;
    for (unsigned i = 0; i < SCOUT_OCCUPANCY_CAPACITY; ++i) {
        const scout_occupied_t *entry = &table->entries[i];
        if (!scout_occupied_fresh(entry, now) || entry->checks < 2) continue;
        bool duplicate = false;
        for (unsigned j = 0; j < count; ++j) if (top[j] == entry->mhz) {
            duplicate = true;
            if (entry->level > levels[j]) levels[j] = entry->level;
        }
        if (duplicate) continue;
        unsigned at = count < SCOUT_OCCUPANCY_TOP ? count++ : SCOUT_OCCUPANCY_TOP;
        if (at == SCOUT_OCCUPANCY_TOP && entry->level <= levels[SCOUT_OCCUPANCY_TOP - 1]) continue;
        if (at == SCOUT_OCCUPANCY_TOP) at = SCOUT_OCCUPANCY_TOP - 1;
        for (; at > 0 && levels[at - 1] < entry->level; --at) { top[at] = top[at - 1]; levels[at] = levels[at - 1]; }
        top[at] = entry->mhz; levels[at] = entry->level;
    }
    return count;
}
typedef bool (*scout_occupancy_send_t)(uint16_t mhz, int64_t expires, void *context);
/* One frame per call and per gap, cycling through the strongest three. The receiver must
 * age out its own entries: SET_FREQUENCY has no deletion message. */
static inline bool scout_occupancy_poll(scout_occupancy_t *table, int64_t now,
                                       scout_occupancy_send_t send, void *context) {
    if (now < table->next_frame) return false;
    uint16_t top[SCOUT_OCCUPANCY_TOP];
    const unsigned count = scout_occupancy_top(table, now, top);
    if (!count) return false;
    const uint16_t mhz = top[table->cursor % count];
    int64_t seen = 0;
    for (unsigned i = 0; i < SCOUT_OCCUPANCY_CAPACITY; ++i)
        if (table->entries[i].mhz == mhz && table->entries[i].seen > seen) seen = table->entries[i].seen;
    if (!send(mhz, seen + SCOUT_OCCUPANCY_TTL_US, context)) return false;
    table->cursor = (table->cursor + 1) % (SCOUT_OCCUPANCY_TOP * 2);   /* 6: a multiple of 1, 2 and 3 */
    table->next_frame = now + SCOUT_OCCUPANCY_GAP_US;
    return true;
}
/* Stop announcing one frequency at once (Manual log STOP) instead of waiting for its TTL. */
static inline void scout_occupancy_forget(scout_occupancy_t *table, uint16_t mhz) {
    for (unsigned i = 0; i < SCOUT_OCCUPANCY_CAPACITY; ++i)
        if (table->entries[i].mhz && (table->entries[i].mhz > mhz ? table->entries[i].mhz - mhz : mhz - table->entries[i].mhz) <= 6)
            table->entries[i].mhz = 0;
}

/* Manual log: LOG on a locked signal starts announcing it; LOG again, another channel, or 3 s
 * without the lock (the scanner's "Sync lost") stops it. */
#define SCOUT_MANUAL_LOG_GRACE_US 3000000LL
typedef struct { uint16_t mhz, forget; int64_t lock_at; } scout_manual_log_t;
/* lock_mhz: the locked frequency now, 0 = none. Returns true when logging started. */
static inline bool scout_manual_log_press(scout_manual_log_t *log, unsigned lock_mhz, int64_t now) {
    if (log->mhz) { log->forget = log->mhz; log->mhz = 0; return false; }
    if (!lock_mhz) return false;
    log->mhz = (uint16_t)lock_mhz;
    log->lock_at = now;
    return true;
}
/* Every scanner step: the frequency to announce now, 0 = none. */
static inline unsigned scout_manual_log_step(scout_manual_log_t *log, unsigned lock_mhz, int64_t now) {
    if (!log->mhz) return 0;
    if (lock_mhz && (lock_mhz > log->mhz ? lock_mhz - log->mhz : log->mhz - lock_mhz) <= 6) {
        log->lock_at = now;
        log->mhz = (uint16_t)lock_mhz;   /* send the latest measurement */
        return log->mhz;
    }
    if (lock_mhz || now - log->lock_at >= SCOUT_MANUAL_LOG_GRACE_US) { log->forget = log->mhz; log->mhz = 0; }
    return 0;
}
