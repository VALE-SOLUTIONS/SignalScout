/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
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

    /* 2.4 GHz: a wide Wi-Fi channel (half the band) is not jamming; the whole band rising is, and it is named. */
    scout_jamming_reset(); t = 1;
    fill(-9000);
    for (int i = 0; i < 20; i++) { scout_jamming_update_24(plot, W, t); t += 7000000; }
    for (unsigned i = 0; i < W / 2; i++) plot[i] = -6000;
    for (int i = 0; i < 4; i++) { assert(!scout_jamming_update_24(plot, W, t)); t += 7000000; }
    fill(-7000);
    assert(!scout_jamming_update_24(plot, W, t)); t += 7000000;   /* one measurement is not enough */
    assert(scout_jamming_update_24(plot, W, t));
    assert(!strcmp(scout_jamming_text(t), "2.4 GHz JAMMING"));
    for (int i = 0; i < 3; i++) { scout_jamming_update(plot, W, t); t += 1000000; }
    assert(!scout_jamming_text(t + SCOUT_JAM_STALE_US + 1));        /* not measured for a while: say nothing */

    /* The 80-channel form used by boards without the wide looks, then both bands at once. */
    scout_jamming_reset(); t = 1;
    fill(-9000);
    scout_jamming_update_24(plot, 80, t); scout_jamming_update(plot, W, t); t += 7000000;
    fill(-7000);
    scout_jamming_update_24(plot, 80, t); scout_jamming_update(plot, W, t); t += 7000000;
    scout_jamming_update_24(plot, 80, t); scout_jamming_update(plot, W, t);
    assert(!strcmp(scout_jamming_text(t), "2.4 + 5.8 GHz JAMMING"));

    /* Voice: once when a band starts, again for a second band, not for a flicker, again after 30 s quiet. */
    scout_jamming_reset(); t = 1;
    assert(scout_jamming_announce(t) == 0);
    scout_jamming.active = true; scout_jamming.updated_at = t;
    assert(scout_jamming_announce(t) == 2);
    assert(scout_jamming_announce(t + 5000000) == 0);
    scout_jamming.active = false;
    assert(scout_jamming_announce(t + 10000000) == 0);
    scout_jamming.active = true; scout_jamming.updated_at = t + 15000000;
    assert(scout_jamming_announce(t + 15000000) == 0);             /* flickered back */
    scout_jamming_24.active = true; scout_jamming_24.updated_at = t + 16000000;
    assert(scout_jamming_announce(t + 16000000) == 3);             /* the other band joins */
    scout_jamming.active = scout_jamming_24.active = false;
    assert(scout_jamming_announce(t + 20000000) == 0);
    scout_jamming_24.active = true; scout_jamming_24.updated_at = t + 60000000;
    assert(scout_jamming_announce(t + 60000000) == 1);             /* long quiet: speak again */
    puts("jamming ok");
    return 0;
}
