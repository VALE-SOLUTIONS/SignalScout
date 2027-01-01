/* SPDX-License-Identifier: GPL-3.0-or-later
 * The parts a board has fitted, chosen in the web Configurator. The Flasher writes one 32-byte record
 * into the unused flash between the PHY partition and the app; without a valid one for this board the
 * firmware keeps its build defaults. Kept free of IDF calls so the host tests can run it.
 * tools/offline-flasher/installer.html.in writes the same layout (little endian). */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define DEVICE_OPTIONS_OFFSET 0x12000
#define DEVICE_OPTIONS_BYTES 32
enum { DEVICE_CYD = 1, DEVICE_TOUCH169 = 2, DEVICE_LCD147 = 3, DEVICE_T_DISPLAY_C5 = 4, DEVICE_T_DONGLE_C5 = 5 };
enum { PART_DEFAULT, PART_NONE, PART_FITTED };
typedef struct {
    uint8_t speaker, buzzer, motor;   /* PART_* */
    uint16_t battery_mah;             /* 0 = not set */
    uint32_t crc;                     /* identifies the record; 0 = none */
    bool themed;                      /* the record carries colours */
    uint16_t theme[7];                /* RGB565: background, panel, line, text, muted, accent, selected */
} device_options_t;

static inline uint32_t device_options_crc(const uint8_t *p, unsigned n) {
    uint32_t crc = UINT32_MAX;
    while (n--) {
        crc ^= *p++;
        for (unsigned j = 0; j < 8; j++) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

/* "SSOP", version 1, board, speaker, buzzer, motor, theme flag, mAh (2 bytes), seven theme colours (2 bytes
 * each, zero without the flag), zeros, CRC-32 of the first 28 bytes. */
static inline device_options_t device_options_parse(const uint8_t raw[DEVICE_OPTIONS_BYTES], unsigned board) {
    const device_options_t none = {0};
    const uint32_t crc = raw[28] | (uint32_t)raw[29] << 8 | (uint32_t)raw[30] << 16 | (uint32_t)raw[31] << 24;
    if (memcmp(raw, "SSOP", 4) || raw[4] != 1 || raw[5] != board || crc != device_options_crc(raw, 28)) return none;
    if (raw[6] > PART_FITTED || raw[7] > PART_FITTED || raw[8] > PART_FITTED) return none;
    device_options_t o = {.speaker = raw[6], .buzzer = raw[7], .motor = raw[8], .crc = crc};
    const unsigned mah = raw[10] | raw[11] << 8;
    if (mah >= 50 && mah <= 20000) o.battery_mah = (uint16_t)mah;
    o.themed = raw[9] == 1;
    for (unsigned i = 0; o.themed && i < 7; i++) o.theme[i] = (uint16_t)(raw[12 + 2 * i] | raw[13 + 2 * i] << 8);
    return o;
}
