/* SPDX-License-Identifier: GPL-3.0-or-later
 * The main button, the same on every board: press = screen on / off, double press = mute / unmute,
 * triple press = mute the signals on air for a while, hold = Zero. Kept free of IDF calls so the host tests can run it. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GESTURE_DEBOUNCE_US 30000LL
#define GESTURE_HOLD_US 800000LL
#define GESTURE_DOUBLE_US 400000LL   /* a press waits this long for another one */
enum { GESTURE_NONE, GESTURE_PRESS, GESTURE_DOUBLE, GESTURE_HOLD, GESTURE_TRIPLE };
typedef struct { bool down, held; uint8_t taps; int64_t down_at, up_at; } gesture_t;

static inline unsigned gesture_step(gesture_t *g, bool down, int64_t now) {
    unsigned result = GESTURE_NONE;
    if (down && !g->down) { g->down_at = now; g->held = false; }
    if (down && !g->held && now - g->down_at >= GESTURE_HOLD_US) {
        g->held = true;
        g->taps = 0;
        result = GESTURE_HOLD;
    } else if (!down && g->down && !g->held && now - g->down_at >= GESTURE_DEBOUNCE_US) {
        g->up_at = now;
        if (++g->taps == 3) { g->taps = 0; result = GESTURE_TRIPLE; }
    } else if (!down && g->taps && now - g->up_at >= GESTURE_DOUBLE_US) {
        result = g->taps == 1 ? GESTURE_PRESS : GESTURE_DOUBLE;
        g->taps = 0;
    }
    g->down = down;
    return result;
}

/* A resistive panel loses contact for a few ms mid-drag (seen on the NM-CYD-C5: one swipe arrived as
 * up to eight touches of 0-30 ms). The touch counts as lifted only after this long without contact. */
#define TOUCH_LIFT_US 60000LL
typedef struct { bool down, lost; int64_t lost_at; } touch_lift_t;
static inline bool touch_lift_step(touch_lift_t *t, bool raw, int64_t now) {
    if (raw) { t->down = true; t->lost = false; }
    else if (t->down) {
        if (!t->lost) { t->lost = true; t->lost_at = now; }
        else if (now - t->lost_at >= TOUCH_LIFT_US) t->down = false;
    }
    return t->down;
}

/* Single or double tap from raw contact samples taken every few ms (capacitive panel: a short lift is a real
 * lift, unlike TOUCH_LIFT_US above). A contact already there when the detector starts does not count; one
 * held for TAP2_HOLD_US is not a tap. SINGLE is reported once no second tap can follow. */
#define TAP2_LIFT_US 12000LL
#define TAP2_QUIET_US 800000LL   /* after a double: extra panic taps do nothing (one alone would be a SINGLE) */
#define TAP2_HOLD_US 600000LL
#define TAP2_GAP_US 500000LL
typedef struct { bool armed, down, lost; int64_t down_at, lost_at, first_at, quiet_until; } touch_tap2_t;
enum { TAP2_NONE, TAP2_SINGLE, TAP2_DOUBLE };
static inline int touch_tap2_step(touch_tap2_t *t, bool raw, int64_t now) {
    if (now < t->quiet_until) { t->armed = t->down = t->lost = false; t->first_at = 0; return TAP2_NONE; }
    if (!t->armed) { t->armed = !raw; return TAP2_NONE; }
    if (raw) {
        if (!t->down) { t->down = true; t->down_at = now; }
        t->lost = false;
    } else if (t->down) {
        if (!t->lost) { t->lost = true; t->lost_at = now; }
        else if (now - t->lost_at >= TAP2_LIFT_US) {
            t->down = t->lost = false;
            if (t->lost_at - t->down_at >= TAP2_HOLD_US) t->first_at = 0;
            else if (t->first_at && t->down_at - t->first_at < TAP2_GAP_US) {
                t->first_at = 0; t->quiet_until = now + TAP2_QUIET_US; return TAP2_DOUBLE;
            }
            else t->first_at = t->lost_at;
        }
    }
    if (!t->down && t->first_at && now - t->first_at >= TAP2_GAP_US) { t->first_at = 0; return TAP2_SINGLE; }
    return TAP2_NONE;
}
