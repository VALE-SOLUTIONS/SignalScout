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
