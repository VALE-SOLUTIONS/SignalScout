/* SPDX-License-Identifier: GPL-3.0-or-later
 * Repeat sightings: "this serial was seen N times".
 * Bounded list, NVS-backed, retention limit on the SD history is enforced
 * by the caller (scout_log_storage).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#ifndef SCOUT_ALERT_RAM   /* as in scout_zero.h: RTC RAM on boards without PSRAM, where main RAM is full */
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#if !defined(ESP_PLATFORM) || CONFIG_SPIRAM
#define SCOUT_ALERT_RAM
#else
#include "esp_attr.h"
#define SCOUT_ALERT_RAM RTC_DATA_ATTR
#endif
#endif
#define SCOUT_SIGHTING_CAPACITY 24
#define SCOUT_SIGHTING_ID_LEN 21

typedef struct {
    char id[SCOUT_SIGHTING_ID_LEN];
    uint16_t count;
    uint32_t last_seen_s;
} scout_sighting_t;

typedef struct {
    uint8_t version, count;
    scout_sighting_t entry[SCOUT_SIGHTING_CAPACITY];
} scout_sightings_t;

static SCOUT_ALERT_RAM scout_sightings_t scout_sightings;
static bool scout_sightings_dirty;

static inline int scout_sighting_find(const char *id) {
    if (!id || !id[0]) return -1;
    for (unsigned i = 0; i < scout_sightings.count; i++)
        if (!strcmp(scout_sightings.entry[i].id, id)) return (int)i;
    return -1;
}

/* Returns the new count, or 0 if ignored. */
static inline uint16_t scout_sighting_observe(const char *id, uint32_t now_s) {
    if (!id || !id[0]) return 0;
    int slot = scout_sighting_find(id);
    if (slot < 0) {
        if (scout_sightings.count >= SCOUT_SIGHTING_CAPACITY) return 0;
        slot = (int)scout_sightings.count++;
        memset(&scout_sightings.entry[slot], 0, sizeof(scout_sighting_t));
        strncpy(scout_sightings.entry[slot].id, id, SCOUT_SIGHTING_ID_LEN - 1);
    }
    scout_sightings.entry[slot].count++;
    scout_sightings.entry[slot].last_seen_s = now_s;
    scout_sightings.version = 1;
    scout_sightings_dirty = true;
    return scout_sightings.entry[slot].count;
}

/* One sighting per visit: an ID heard again within gap_us of its last packet is the same visit.
 * Returns the new count when this is a new visit, else 0. The visit times are RAM only, so after a
 * restart the first packet of each ID counts again. */
static SCOUT_ALERT_RAM int64_t scout_sighting_heard_us[SCOUT_SIGHTING_CAPACITY];
static inline uint16_t scout_sighting_contact(const char *id, int64_t now_us, int64_t gap_us, uint32_t now_s) {
    int slot = scout_sighting_find(id);
    if (slot >= 0 && scout_sighting_heard_us[slot] && now_us - scout_sighting_heard_us[slot] < gap_us) {
        scout_sighting_heard_us[slot] = now_us;
        return 0;
    }
    /* shortcut: a full list ignores new IDs; evict the least recent if 24 proves too few. */
    const uint16_t count = scout_sighting_observe(id, now_s);
    slot = scout_sighting_find(id);
    if (slot >= 0) scout_sighting_heard_us[slot] = now_us;
    return count;
}

#ifdef ESP_PLATFORM
#include "nvs.h"
static bool scout_sightings_save(void) {
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READWRITE, &nvs) != ESP_OK) return false;
    scout_sightings.version = 1;
    esp_err_t err = nvs_set_blob(nvs, "sight_v1", &scout_sightings, sizeof(scout_sightings));
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err == ESP_OK) scout_sightings_dirty = false;
    return err == ESP_OK;
}
static void scout_sightings_load(void) {
    nvs_handle_t nvs;
    size_t size = sizeof(scout_sightings);
    if (nvs_open("cyd", NVS_READONLY, &nvs) != ESP_OK) return;
    esp_err_t err = nvs_get_blob(nvs, "sight_v1", &scout_sightings, &size);
    nvs_close(nvs);
    bool valid = err == ESP_OK && size == sizeof(scout_sightings) &&
                 scout_sightings.version == 1 &&
                 scout_sightings.count <= SCOUT_SIGHTING_CAPACITY;
    if (!valid) scout_sightings = (scout_sightings_t){0};
}
#endif
