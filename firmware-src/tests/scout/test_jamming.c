/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../../main/families/c5_c6_c61/scout_jamming.h"

#define W 216
#define SWEEP_US 500000LL   /* a full 5.8 GHz sweep every ~0.5 s */
static int16_t plot[W];
static int64_t t;

static void fill(int16_t level) { for (unsigned i = 0; i < W; i++) plot[i] = level; }
/* Feeds sweeps for the given time and returns whether jamming was active at the end. */
static bool run(int64_t us) {
    bool active = false;
    for (int64_t end = t + us; t < end; t += SWEEP_US) active = scout_jamming_update(plot, W, t);
    return active;
}

int main(void) {
    /* A sustained broad +10 dB rise is reported once it has held for 5 s, and clears when it ends. */
    scout_jamming_reset(); t = 1;
    fill(-9000);
    assert(!run(10000000));
    fill(-8000);
    assert(!run(4000000));
    assert(run(2500000));
    fill(-9000);
    assert(!run(SWEEP_US));

    /* A narrow peak (one analog channel, about 8 % of the band) never triggers. */
    scout_jamming_reset(); t = 1;
    fill(-9000);
    run(10000000);
    for (unsigned i = 100; i < 118; i++) plot[i] = -5000;
    assert(!run(20000000));

    /* A slow drift of the whole floor (+10 dB over a minute) is followed, not reported. */
    scout_jamming_reset(); t = 1;
    fill(-9000);
    run(10000000);
    for (int step = 0; step < 120; step++) { fill((int16_t)(-9000 + step * 1000 / 120)); assert(!run(SWEEP_US)); }

    /* Empty sweeps change nothing. */
    scout_jamming_reset(); t = 1;
    fill(INT16_MIN);
    assert(!run(10000000));
    puts("jamming ok");
    return 0;
}
