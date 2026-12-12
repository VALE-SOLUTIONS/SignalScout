/* SPDX-License-Identifier: GPL-3.0-or-later
 * Track mode (shown as "Track"; named hunt in code because scout_track.h is the A22 track plot):
 * lock on one signal, show its level, hold the peak,
 * and let the click rate follow level so the body can be used as a shield.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint16_t mhz, bin;     /* bin: the spectrum column being hunted */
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

static inline bool scout_hunt_active(void) { return scout_hunt.active; }

/* Click spacing from the level over the noise floor (0.01 dB): 1 s at the floor, faster as it rises,
 * 80 ms from 37 dB up. The CYD has no free-pitch tone, so the rate stands in for pitch. */
static inline int64_t scout_hunt_interval_us(int32_t over_floor_cdb) {
    const int64_t us = 1000000LL - (int64_t)(over_floor_cdb > 0 ? over_floor_cdb : 0) * 250;
    return us < 80000 ? 80000 : us;
}
