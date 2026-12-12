/* SPDX-License-Identifier: GPL-3.0-or-later
 * Distance threshold (A25). Alert only when estimated range is inside the
 * user slider. The metres-to-RSSI curve comes from field-test data; until
 * then this is a pass-through with a stored value.
 */
#pragma once
#include <stdint.h>

enum { SCOUT_THRESHOLD_MIN = 5, SCOUT_THRESHOLD_MAX = 500, SCOUT_THRESHOLD_DEFAULT = 50 };

static uint16_t scout_threshold_m = SCOUT_THRESHOLD_DEFAULT;

#ifdef ESP_PLATFORM
#include "nvs.h"
static void scout_threshold_load(void) {
    nvs_handle_t nvs;
    uint16_t v = SCOUT_THRESHOLD_DEFAULT;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        nvs_get_u16(nvs, "thresh_m", &v);
        nvs_close(nvs);
    }
    if (v >= SCOUT_THRESHOLD_MIN && v <= SCOUT_THRESHOLD_MAX) scout_threshold_m = v;
}
static void scout_threshold_save(uint16_t m) {
    if (m < SCOUT_THRESHOLD_MIN) m = SCOUT_THRESHOLD_MIN;
    if (m > SCOUT_THRESHOLD_MAX) m = SCOUT_THRESHOLD_MAX;
    scout_threshold_m = m;
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_u16(nvs, "thresh_m", m);
        nvs_commit(nvs);
        nvs_close(nvs);
    }
}
#endif

static inline bool scout_threshold_allows(int estimated_m) {
    return estimated_m > 0 && estimated_m <= scout_threshold_m;
}
