/* SPDX-License-Identifier: GPL-3.0-or-later
 * Hunt mode: lock on one signal, show a big RSSI, hold the peak,
 * and let pitch follow level so the body can be used as a shield.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t mhz;
    int16_t rssi;          /* current, 0.01 dB or dBFS */
    int16_t peak;          /* strongest seen this hunt */
    int64_t locked_at;
    bool active;
} scout_hunt_t;

static scout_hunt_t scout_hunt;

static inline void scout_hunt_start(uint16_t mhz, int16_t rssi, int64_t now) {
    scout_hunt = (scout_hunt_t){.mhz = mhz, .rssi = rssi, .peak = rssi, .locked_at = now, .active = true};
}

static inline void scout_hunt_update(int16_t rssi, int64_t now) {
    if (!scout_hunt.active) return;
    scout_hunt.rssi = rssi;
    if (rssi > scout_hunt.peak) scout_hunt.peak = rssi;
    (void)now;
}

static inline void scout_hunt_stop(void) { scout_hunt.active = false; }

/* Pitch in Hz: higher when closer. Base 400 Hz, +2 Hz per 0.1 dB over -80. */
static inline unsigned scout_hunt_pitch(void) {
    if (!scout_hunt.active) return 0;
    const int over = scout_hunt.rssi + 8000;   /* -80 dB = 0 */
    return over > 0 ? 400 + (unsigned)over / 5 : 400;
}

static inline bool scout_hunt_active(void) { return scout_hunt.active; }
