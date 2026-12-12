/* SPDX-License-Identifier: GPL-3.0-or-later
 * Line-alternating scrambler: some cheap modules invert every other line.
 * Detect by comparing sync polarity per line; if it alternates, flip the
 * odd rows on display. A $29 module defeats a polarity-locked receiver.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool alternating;
    bool last_inverted;
    unsigned flips;
} scout_scrambler_t;

static scout_scrambler_t scout_scrambler;

/* Call once per line with the detected polarity. Returns true if this line
 * should be flipped for display. */
static inline bool scout_scrambler_line(bool inverted) {
    if (scout_scrambler.flips) {
        if (inverted != scout_scrambler.last_inverted) scout_scrambler.alternating = true;
        else scout_scrambler.alternating = false;
    }
    scout_scrambler.last_inverted = inverted;
    scout_scrambler.flips++;
    return scout_scrambler.alternating && (scout_scrambler.flips & 1);
}

static inline void scout_scrambler_reset(void) { scout_scrambler = (scout_scrambler_t){0}; }
static inline bool scout_scrambler_active(void) { return scout_scrambler.alternating; }
