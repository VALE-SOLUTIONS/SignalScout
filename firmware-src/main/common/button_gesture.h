/* SPDX-License-Identifier: GPL-3.0-or-later
 * The main button, the same on every board: press = screen on / off, double press = mute / unmute,
 * hold = Zero. Kept free of IDF calls so the host tests can run it. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GESTURE_DEBOUNCE_US 30000LL
#define GESTURE_HOLD_US 800000LL
#define GESTURE_DOUBLE_US 400000LL   /* a single press waits this long for a second one */
enum { GESTURE_NONE, GESTURE_PRESS, GESTURE_DOUBLE, GESTURE_HOLD };
typedef struct { bool down, held, pending; int64_t down_at, up_at; } gesture_t;

static inline unsigned gesture_step(gesture_t *g, bool down, int64_t now) {
    unsigned result = GESTURE_NONE;
    if (down && !g->down) { g->down_at = now; g->held = false; }
    if (down && !g->held && now - g->down_at >= GESTURE_HOLD_US) {
        g->held = true;
        g->pending = false;
        result = GESTURE_HOLD;
    } else if (!down && g->down && !g->held && now - g->down_at >= GESTURE_DEBOUNCE_US) {
        if (g->pending) result = GESTURE_DOUBLE;
        g->pending = !g->pending;
        g->up_at = now;
    } else if (!down && g->pending && now - g->up_at >= GESTURE_DOUBLE_US) {
        g->pending = false;
        result = GESTURE_PRESS;
    }
    g->down = down;
    return result;
}