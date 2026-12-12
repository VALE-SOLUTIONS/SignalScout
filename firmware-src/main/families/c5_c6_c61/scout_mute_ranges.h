/* SPDX-License-Identifier: GPL-3.0-or-later
 * Custom frequency mute ranges for false-alarm control.
 * A digital (or later spectrum) hit whose centre falls inside any live range
 * is suppressed for alerting. LTE band 46 (5150-5925 MHz) is a one-tap preset
 * because it can pass the DJI-like timing check.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define SCOUT_MUTE_RANGE_CAPACITY 8
#define SCOUT_LTE_START_MHZ 5150
#define SCOUT_LTE_STOP_MHZ  5925

typedef struct {
    uint16_t start_mhz, stop_mhz;   /* inclusive; 0/0 = unused slot */
} scout_mute_range_t;

typedef struct {
    uint8_t version, count;
    scout_mute_range_t range[SCOUT_MUTE_RANGE_CAPACITY];
} scout_mute_ranges_t;

static scout_mute_ranges_t scout_mute_ranges;
static bool scout_mute_ranges_dirty;

static inline bool scout_mute_range_valid(uint16_t start, uint16_t stop) {
    return start && stop && start <= stop && stop <= 6000;
}

static inline bool scout_mute_covers(uint16_t mhz) {
    if (!mhz) return false;
    for (unsigned i = 0; i < scout_mute_ranges.count && i < SCOUT_MUTE_RANGE_CAPACITY; i++) {
        const scout_mute_range_t *r = &scout_mute_ranges.range[i];
        if (r->start_mhz && mhz >= r->start_mhz && mhz <= r->stop_mhz) return true;
    }
    return false;
}

/* Add or replace. Returns true if the table changed. */
static inline bool scout_mute_add(uint16_t start, uint16_t stop) {
    if (!scout_mute_range_valid(start, stop)) return false;
    for (unsigned i = 0; i < scout_mute_ranges.count; i++) {
        scout_mute_range_t *r = &scout_mute_ranges.range[i];
        if (r->start_mhz == start && r->stop_mhz == stop) return false;   /* already present */
    }
    if (scout_mute_ranges.count >= SCOUT_MUTE_RANGE_CAPACITY) return false;
    scout_mute_ranges.range[scout_mute_ranges.count++] = (scout_mute_range_t){start, stop};
    scout_mute_ranges.version = 1;
    scout_mute_ranges_dirty = true;
    return true;
}

static inline bool scout_mute_remove(uint16_t start, uint16_t stop) {
    for (unsigned i = 0; i < scout_mute_ranges.count; i++) {
        if (scout_mute_ranges.range[i].start_mhz == start &&
            scout_mute_ranges.range[i].stop_mhz == stop) {
            memmove(&scout_mute_ranges.range[i], &scout_mute_ranges.range[i + 1],
                    (scout_mute_ranges.count - i - 1) * sizeof(scout_mute_range_t));
            scout_mute_ranges.count--;
            scout_mute_ranges_dirty = true;
            return true;
        }
    }
    return false;
}

static inline bool scout_mute_lte_on(void) {
    for (unsigned i = 0; i < scout_mute_ranges.count && i < SCOUT_MUTE_RANGE_CAPACITY; i++)
        if (scout_mute_ranges.range[i].start_mhz == SCOUT_LTE_START_MHZ && scout_mute_ranges.range[i].stop_mhz == SCOUT_LTE_STOP_MHZ) return true;
    return false;
}

static inline bool scout_mute_lte_preset(bool enable) {
    if (enable) return scout_mute_add(SCOUT_LTE_START_MHZ, SCOUT_LTE_STOP_MHZ);
    return scout_mute_remove(SCOUT_LTE_START_MHZ, SCOUT_LTE_STOP_MHZ);
}

#ifdef ESP_PLATFORM
#include "nvs.h"
static bool scout_mute_ranges_save(void) {
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READWRITE, &nvs) != ESP_OK) return false;
    scout_mute_ranges.version = 1;
    esp_err_t err = nvs_set_blob(nvs, "mute_v1", &scout_mute_ranges, sizeof(scout_mute_ranges));
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err == ESP_OK) scout_mute_ranges_dirty = false;
    return err == ESP_OK;
}
static void scout_mute_ranges_load(void) {
    nvs_handle_t nvs;
    size_t size = sizeof(scout_mute_ranges);
    if (nvs_open("cyd", NVS_READONLY, &nvs) != ESP_OK) return;
    esp_err_t err = nvs_get_blob(nvs, "mute_v1", &scout_mute_ranges, &size);
    nvs_close(nvs);
    bool valid = err == ESP_OK && size == sizeof(scout_mute_ranges) &&
                 scout_mute_ranges.version == 1 &&
                 scout_mute_ranges.count <= SCOUT_MUTE_RANGE_CAPACITY;
    for (unsigned i = 0; valid && i < scout_mute_ranges.count; i++)
        valid = scout_mute_range_valid(scout_mute_ranges.range[i].start_mhz,
                                       scout_mute_ranges.range[i].stop_mhz);
    if (!valid) scout_mute_ranges = (scout_mute_ranges_t){0};
}
#endif
