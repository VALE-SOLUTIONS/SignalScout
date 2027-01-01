/* SPDX-License-Identifier: GPL-3.0-or-later
 * Apostle theme for the Waveshare 1.69: colours only, no layout or behaviour.
 * Remaps the stock UI chrome colours at compile time, so it stays a constant
 * expression. Signal-type colours (yellow/orange/green/blue) are not listed and
 * pass through unchanged. */
#pragma once
#define SCOUT_RGB_IS(r,g,b,x,y,z) ((r)==(x) && (g)==(y) && (b)==(z))
#define SCOUT_RAW_RGB(r, g, b) ((uint16_t)((((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)) >> 8) | \
    ((((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)) & 0xFF) << 8)))
#undef CYD_RGB
#define CYD_RGB(r,g,b) ( \
    SCOUT_RGB_IS(r,g,b,238,243,250) ? SCOUT_RAW_RGB(255,227,169) :  /* text */ \
    SCOUT_RGB_IS(r,g,b,145,161,182) ? SCOUT_RAW_RGB(197,143,67)  :  /* muted */ \
    SCOUT_RGB_IS(r,g,b,100,110,120) ? SCOUT_RAW_RGB(150,108,55)  : \
    SCOUT_RGB_IS(r,g,b,100,108,116) ? SCOUT_RAW_RGB(150,108,55)  : \
    SCOUT_RGB_IS(r,g,b,69,78,88)    ? SCOUT_RAW_RGB(60,52,32)    : \
    SCOUT_RGB_IS(r,g,b,64,218,190)  ? SCOUT_RAW_RGB(255,184,46)  :  /* accent */ \
    SCOUT_RGB_IS(r,g,b,10,14,20)    ? SCOUT_RAW_RGB(7,11,9)      :  /* background */ \
    SCOUT_RGB_IS(r,g,b,9,13,19)     ? SCOUT_RAW_RGB(7,11,9)      : \
    SCOUT_RGB_IS(r,g,b,6,9,14)      ? SCOUT_RAW_RGB(4,8,6)       : \
    SCOUT_RGB_IS(r,g,b,8,12,16)     ? SCOUT_RAW_RGB(4,8,6)       : \
    SCOUT_RGB_IS(r,g,b,27,38,54)    ? SCOUT_RAW_RGB(17,32,25)    :  /* buttons, cards */ \
    SCOUT_RGB_IS(r,g,b,26,37,53)    ? SCOUT_RAW_RGB(17,32,25)    : \
    SCOUT_RGB_IS(r,g,b,17,24,35)    ? SCOUT_RAW_RGB(13,24,19)    : \
    SCOUT_RGB_IS(r,g,b,13,19,28)    ? SCOUT_RAW_RGB(13,24,19)    : \
    SCOUT_RGB_IS(r,g,b,20,30,44)    ? SCOUT_RAW_RGB(24,36,28)    : \
    SCOUT_RGB_IS(r,g,b,25,36,49)    ? SCOUT_RAW_RGB(28,44,34)    :  /* grid */ \
    SCOUT_RGB_IS(r,g,b,17,58,53)    ? SCOUT_RAW_RGB(74,52,22)    :  /* selected */ \
    SCOUT_RGB_IS(r,g,b,17,48,44)    ? SCOUT_RAW_RGB(74,52,22)    : \
    SCOUT_RAW_RGB(r,g,b))
