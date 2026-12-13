/* SPDX-License-Identifier: GPL-3.0-or-later
 * Several signal kinds at once take turns on the LED. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define CYD_TURN_US 600000LL
#define CYD_TURN_KINDS 4
typedef struct { unsigned kind; int64_t since; } cyd_turn_t;

/* rates: flashes per second of kinds 1..4, 8 bits each from bit 0. */
static inline unsigned cyd_turn_rate(uint32_t rates, unsigned kind) {
    return kind ? rates >> (8 * (kind - 1)) & 255 : 0;
}

static inline unsigned cyd_turn_mask(uint32_t rates) {
    unsigned mask = 0;
    for (unsigned kind = 1; kind <= CYD_TURN_KINDS; kind++)
        if (cyd_turn_rate(rates, kind)) mask |= 1u << (kind - 1);
    return mask;
}

/* Moves to the next active kind when the current one ends or its time is up. True when a kind's turn
 * begins: it then flashes at once, so a slow signal still shows its colour every time round. */
static inline bool cyd_turn_step(cyd_turn_t *turn, uint32_t rates, int64_t now) {
    const bool active = cyd_turn_rate(rates, turn->kind) != 0;
    if (active && now - turn->since < CYD_TURN_US) return false;
    for (unsigned i = 1; i <= CYD_TURN_KINDS; i++) {
        const unsigned next = (turn->kind + i - 1) % CYD_TURN_KINDS + 1;
        if (!cyd_turn_rate(rates, next)) continue;
        const bool changed = next != turn->kind || !active;
        turn->kind = next;
        turn->since = now;
        return changed;
    }
    turn->kind = 0;
    return false;
}
