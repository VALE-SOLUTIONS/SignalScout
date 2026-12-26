/* SPDX-License-Identifier: GPL-3.0-or-later
 * Additional drone Wi-Fi names and maker OUIs.
 * Generated from DRF-SR (`drfsr export --target signalscout`).
 * Generic "FPV" / "DRONE" are deliberately omitted.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static const char *const scout_drone_ssids[] = {
    "Mavic", "Spark-", "Phantom", "FIMI", "Mini 2", "Mini 3", "Air 2", "Air 3",
    "Mavic 3", "Mavic Air", "Phantom 4", "FIMI X8", "FIMI Mini",
    "ANAFI", "Bebop", "Skydio", "Autel", "Potensic", "HolyStone",
    "Hubsan", "HOVERAir", "HoverX1", "TELLO-",
    NULL
};

/* First three octets of verified maker MA-L OUIs (IEEE Registration Authority / DRF-SR). */
static const uint8_t scout_drone_ouis[][3] = {
    {0x00, 0x12, 0x1c},   /* Parrot */
    {0x00, 0x26, 0x7e},   /* Parrot */
    {0x04, 0xa8, 0x5a},   /* DJI */
    {0x0c, 0x9a, 0xe6},   /* DJI */
    {0x34, 0xd2, 0x62},   /* DJI */
    {0x38, 0x1d, 0x14},   /* Skydio */
    {0x48, 0x1c, 0xb9},   /* DJI */
    {0x4c, 0x43, 0xf6},   /* DJI */
    {0x58, 0xb8, 0x58},   /* DJI */
    {0x60, 0x60, 0x1f},   /* DJI */
    {0x84, 0x83, 0x19},   /* ZeroZero Robotics */
    {0x90, 0x03, 0xb7},   /* Parrot */
    {0x90, 0x3a, 0xe6},   /* Parrot */
    {0xa0, 0x14, 0x3d},   /* Parrot */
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
    if (!mac || (mac[0] & 0x02)) return false;
    for (unsigned i = 0; i < SCOUT_DRONE_OUI_COUNT; i++)
        if (!memcmp(mac, scout_drone_ouis[i], 3)) return true;
    return false;
}
