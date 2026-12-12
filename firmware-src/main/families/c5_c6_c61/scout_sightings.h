/* SPDX-License-Identifier: GPL-3.0-or-later
 * Repeat sightings: count how often a stable ID has been seen.
 * Bounded table; oldest drops when full. Retention limit is the caller's job.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define SCOUT_SIGHTING_CAPACITY 32

typedef struct {
    uint32_t key;          /* hash of serial or radio */
    uint16_t count;
    int64_t last;
} scout_sighting_t;

typedef struct {
    scout_sighting_t entry[SCOUT_SIGHTING_CAPACITY];
    unsigned count;
} scout_sightings_t;

static scout_sightings_t scout_sightings;

static inline uint16_t scout_sighting_note(uint32_t key, int64_t now) {
    if (!key) return 0;
    for (unsigned i = 0; i < scout_sightings.count; i++) {
        if (scout_sightings.entry[i].key == key) {
            scout_sightings.entry[i].count++;
            scout_sightings.entry[i].last = now;
            return scout_sightings.entry[i].count;
        }
    }
    if (scout_sightings.count >= SCOUT_SIGHTING_CAPACITY) {
        /* drop oldest */
        unsigned oldest = 0;
        for (unsigned i = 1; i < scout_sightings.count; i++)
            if (scout_sightings.entry[i].last < scout_sightings.entry[oldest].last) oldest = i;
        scout_sightings.entry[oldest] = (scout_sighting_t){0};
        /* compact later; for now overwrite */
        scout_sightings.entry[oldest] = (scout_sighting_t){.key = key, .count = 1, .last = now};
        return 1;
    }
    scout_sightings.entry[scout_sightings.count++] = (scout_sighting_t){.key = key, .count = 1, .last = now};
    return 1;
}

static inline uint16_t scout_sighting_count(uint32_t key) {
    for (unsigned i = 0; i < scout_sightings.count; i++)
        if (scout_sightings.entry[i].key == key) return scout_sightings.entry[i].count;
    return 0;
}
