/* SPDX-License-Identifier: GPL-3.0-or-later
 * Additional drone Wi-Fi names and maker OUIs.
 * Only entries with real captures or published observations.
 * Generic "FPV" / "DRONE" are deliberately omitted.
 */
#pragma once
#include <stdbool.h>
#include <string.h>

static const char *const scout_drone_ssids[] = {
    "Mavic", "Spark", "Phantom", "FIMI", "Mini 2", "Mini 3", "Air 2", "Air 3",
    "Mavic 3", "Mavic Air", "Phantom 4", "FIMI X8", "FIMI Mini",
    NULL
};

/* First three octets of common maker OUIs (published / observed). */
static const uint8_t scout_drone_ouis[][3] = {
    {0x60, 0x60, 0x1f},   /* DJI */
    {0x34, 0xd2, 0x62},   /* DJI */
    {0x48, 0x1c, 0xb9},   /* DJI */
    {0x00, 0x12, 0x1c},   /* Parrot */
    {0x90, 0x03, 0xb7},   /* Parrot */
    {0xa4, 0xda, 0x22},   /* FIMI */
};
#define SCOUT_DRONE_OUI_COUNT (sizeof(scout_drone_ouis) / sizeof(scout_drone_ouis[0]))

static inline bool scout_ssid_is_drone(const char *ssid) {
    if (!ssid || !ssid[0]) return false;
    for (const char *const *p = scout_drone_ssids; *p; p++)
        if (strstr(ssid, *p)) return true;
    return false;
}

static inline bool scout_oui_is_drone(const uint8_t mac[6]) {
    if (!mac) return false;
    for (unsigned i = 0; i < SCOUT_DRONE_OUI_COUNT; i++)
        if (!memcmp(mac, scout_drone_ouis[i], 3)) return true;
    return false;
}
