/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { SCOUT_OCCUPANCY_CAPACITY = 32, SCOUT_OCCUPANCY_ANALOG = 1, SCOUT_OCCUPANCY_DIGITAL = 2 };
#define SCOUT_OCCUPANCY_TTL_US 2000000LL     /* stop announcing 2 s after the last evidence */
#define SCOUT_OCCUPANCY_REFRESH_US 1000000LL /* repeat each live frequency every second: listeners drop after 3 s */
#define SCOUT_OCCUPANCY_GAP_US 60000LL

typedef struct {
    int64_t seen, sent;
    uint32_t pass;
    uint16_t mhz;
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
static inline void scout_occupancy_observe(scout_occupancy_t *table, uint16_t mhz,
                                          unsigned kind, uint32_t pass, int64_t now) {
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
        *entry = (scout_occupied_t){.mhz=mhz,.kind=(uint8_t)kind,.sent=now-SCOUT_OCCUPANCY_REFRESH_US};
    if (kind == SCOUT_OCCUPANCY_ANALOG) entry->checks = 2;
    else if (!entry->checks || pass != entry->pass) {
        entry->checks = entry->checks && pass == entry->pass + 1 ? 2 : 1;
    }
    entry->pass = pass;
    entry->seen = now;
}
typedef bool (*scout_occupancy_send_t)(uint16_t mhz, int64_t expires, void *context);
/* One frame per call, with a global gap and a per-frequency renewal limit. The
 * receiver must age out its own entries: SET_FREQUENCY has no deletion message. */
static inline bool scout_occupancy_poll(scout_occupancy_t *table, int64_t now,
                                       scout_occupancy_send_t send, void *context) {
    if (now < table->next_frame) return false;
    for (unsigned n = 0; n < SCOUT_OCCUPANCY_CAPACITY; ++n) {
        const unsigned index = (table->cursor + n) % SCOUT_OCCUPANCY_CAPACITY;
        scout_occupied_t *entry = &table->entries[index];
        if (!scout_occupied_fresh(entry, now) || entry->checks < 2 ||
            now - entry->sent < SCOUT_OCCUPANCY_REFRESH_US) continue;
        bool duplicate = false;
        for (unsigned j = 0; j < SCOUT_OCCUPANCY_CAPACITY; ++j)
            if (j != index && table->entries[j].mhz == entry->mhz &&
                scout_occupied_fresh(&table->entries[j], now) && table->entries[j].checks >= 2 &&
                now - table->entries[j].sent < SCOUT_OCCUPANCY_REFRESH_US) duplicate = true;
        if (duplicate) continue;
        if (!send(entry->mhz, entry->seen + SCOUT_OCCUPANCY_TTL_US, context)) return false;
        entry->sent = now;
        table->next_frame = now + SCOUT_OCCUPANCY_GAP_US;
        table->cursor = (index + 1) % SCOUT_OCCUPANCY_CAPACITY;
        return true;
    }
    return false;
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
        return log->mhz;
    }
    if (lock_mhz || now - log->lock_at >= SCOUT_MANUAL_LOG_GRACE_US) { log->forget = log->mhz; log->mhz = 0; }
    return 0;
}
