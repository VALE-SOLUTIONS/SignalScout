/* SPDX-License-Identifier: GPL-3.0-or-later
 * Battery saver rules. Screen: dims, then turns off when nobody uses it. Max: the radio also rests
 * between scans, so a signal can be found up to SAVER_REST_US later. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { SAVER_OFF, SAVER_SCREEN, SAVER_MAX, SAVER_COUNT };
enum { SCREEN_FULL, SCREEN_DIM, SCREEN_OFF };
#define SAVER_DIM_US 30000000LL
#define SAVER_DARK_US 120000000LL
#define SAVER_REST_US 8000000LL
#define SAVER_TRACK_US 30000000LL   /* keep scanning without rests this long after an alert */

static inline unsigned saver_screen(unsigned mode, int64_t idle_us) {
    if (mode == SAVER_OFF || idle_us < SAVER_DIM_US) return SCREEN_FULL;
    return idle_us < SAVER_DARK_US ? SCREEN_DIM : SCREEN_OFF;
}
static inline unsigned saver_touch_screen(unsigned mode, uint16_t timeout_seconds, int64_t idle_us) {
    if (!timeout_seconds) return SCREEN_FULL;
    if (idle_us >= (int64_t)timeout_seconds * 1000000) return SCREEN_OFF;
    return mode != SAVER_OFF && idle_us >= SAVER_DIM_US ? SCREEN_DIM : SCREEN_FULL;
}
/* Called only when the detector has accepted a callout. Distance upgrades and repeats stay dark. */
static inline bool saver_wake_on_detection(bool enabled, bool display_dark, bool stealth, bool new_contact) {
    return enabled && display_dark && !stealth && new_contact;
}
static inline bool saver_may_rest(unsigned mode, int64_t now, int64_t alert_at, bool zeroing) {
    return mode == SAVER_MAX && !zeroing && (!alert_at || now - alert_at >= SAVER_TRACK_US);
}