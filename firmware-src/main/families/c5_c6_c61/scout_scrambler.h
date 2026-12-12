/* SPDX-License-Identifier: GPL-3.0-or-later
 * Line-alternating scrambler: some cheap modules invert every other line.
 * A single-polarity lock loses them. This notes when the two polarities
 * alternate so the renderer can flip alternate rows.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint8_t last_polarity;   /* 0 or 1 */
    uint8_t flips;
    bool alternating;
} scout_scrambler_t;

static inline void scout_scrambler_reset(scout_scrambler_t *s) { *s = (scout_scrambler_t){0}; }

/* Call once per line with the polarity that locked (0 or 1). */
static inline bool scout_scrambler_line(scout_scrambler_t *s, uint8_t polarity) {
    if (s->flips && polarity != s->last_polarity) s->flips++;
    else s->flips = 1;
    s->last_polarity = polarity;
    s->alternating = s->flips >= 4;   /* four consecutive flips = alternating */
    return s->alternating;
}

static inline bool scout_scrambler_active(const scout_scrambler_t *s) { return s->alternating; }
