/* SPDX-License-Identifier: GPL-3.0-or-later
 * Track plot: home point + estimated range from calibrated RSSI.
 * Bearing is unknown without a second unit or GPS. Geofence is a radius
 * around home; cross it and the alert level rises.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

typedef struct {
    bool set;
    int32_t lat_e7, lon_e7;   /* 1e-7 degrees, 0 if unknown */
    int16_t range_m;          /* last estimated range */
    uint16_t geofence_m;
} scout_track_t;

static scout_track_t scout_track = {.geofence_m = 500};

static inline void scout_track_set_home(int32_t lat_e7, int32_t lon_e7) {
    scout_track.lat_e7 = lat_e7;
    scout_track.lon_e7 = lon_e7;
    scout_track.set = true;
}

/* Rough range from RSSI using the calibration curve. Replace with a real fit. */
static inline int scout_track_range_from_rssi(int rssi_dbfs) {
    if (rssi_dbfs >= -40) return 5;
    if (rssi_dbfs >= -50) return 15;
    if (rssi_dbfs >= -60) return 40;
    if (rssi_dbfs >= -70) return 100;
    return 250;
}

static inline void scout_track_update(int rssi_dbfs) {
    scout_track.range_m = (int16_t)scout_track_range_from_rssi(rssi_dbfs);
}

static inline bool scout_track_geofence_crossed(void) {
    return scout_track.set && scout_track.range_m > 0 &&
           scout_track.range_m <= scout_track.geofence_m;
}
