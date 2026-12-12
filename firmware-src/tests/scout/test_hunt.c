/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../../main/families/c5_c6_c61/scout_hunt.h"

int main(void) {
    /* The best level is held while the current one follows, and nothing moves once stopped. */
    assert(!scout_hunt_active());
    scout_hunt_update(-3000, 1);
    assert(!scout_hunt_active());
    scout_hunt_start(5806, -6000, 10);
    assert(scout_hunt_active() && scout_hunt.rssi == -6000 && scout_hunt.peak == -6000);
    scout_hunt_update(-5200, 20);
    scout_hunt_update(-5800, 30);
    assert(scout_hunt.rssi == -5800 && scout_hunt.peak == -5200);
    scout_hunt_stop();
    scout_hunt_update(-1000, 40);
    assert(!scout_hunt_active() && scout_hunt.peak == -5200);
    /* Click spacing: 1 s at or below the floor, shorter as the level rises, never under 80 ms. */
    assert(scout_hunt_interval_us(-500) == 1000000);
    assert(scout_hunt_interval_us(0) == 1000000);
    assert(scout_hunt_interval_us(2000) == 500000);
    assert(scout_hunt_interval_us(2000) < scout_hunt_interval_us(1000));
    assert(scout_hunt_interval_us(3680) == 80000);
    assert(scout_hunt_interval_us(30000) == 80000);
    puts("hunt ok");
    return 0;
}
