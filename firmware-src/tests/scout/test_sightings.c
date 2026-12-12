/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../../main/families/c5_c6_c61/scout_sightings.h"

#define GAP 90000000LL

int main(void) {
    /* First packet counts; packets within the gap are the same visit. */
    assert(scout_sighting_contact("1581F5BKD223", 1000, GAP, 10) == 1);
    assert(scout_sighting_contact("1581F5BKD223", 2000000, GAP, 12) == 0);
    assert(scout_sighting_contact("1581F5BKD223", 80000000, GAP, 90) == 0);
    /* Each packet extends the visit: 80 s + 85 s is still within 90 s of the last one. */
    assert(scout_sighting_contact("1581F5BKD223", 165000000, GAP, 175) == 0);
    /* Gone longer than the gap: a second visit. */
    assert(scout_sighting_contact("1581F5BKD223", 300000000, GAP, 310) == 2);
    assert(scout_sightings.entry[scout_sighting_find("1581F5BKD223")].last_seen_s == 310);
    /* Another ID is counted on its own; an empty ID never is. */
    assert(scout_sighting_contact("ABC", 300000000, GAP, 310) == 1);
    assert(scout_sighting_contact("", 300000000, GAP, 310) == 0);
    assert(scout_sighting_contact(NULL, 300000000, GAP, 310) == 0);
    assert(scout_sightings.count == 2 && scout_sightings_dirty);
    /* A full list ignores new IDs but keeps counting the ones it has. */
    char id[8];
    for (unsigned i = 2; i < SCOUT_SIGHTING_CAPACITY; i++) { snprintf(id, sizeof(id), "ID%u", i); assert(scout_sighting_contact(id, 1, GAP, 1) == 1); }
    assert(scout_sighting_contact("NEW", 1, GAP, 1) == 0);
    assert(scout_sighting_contact("ABC", 900000000, GAP, 900) == 2);
    puts("sightings ok");
    return 0;
}
