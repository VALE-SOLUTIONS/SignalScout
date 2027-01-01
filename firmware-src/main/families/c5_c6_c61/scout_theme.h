/* SPDX-License-Identifier: GPL-3.0-or-later
 * Colours only, no layout or behaviour. The firmware holds one default set; the Flasher writes the theme
 * chosen in the Configurator (seven colours, device_options.h) and the rest are shades of those.
 * Signal-type and warning colours are not listed here and pass through unchanged.
 * The 1.69 watch defaults to Apostle; other boards keep their stock colours unless a theme was flashed. */
#pragma once

enum { THEME_INK, THEME_MUTED, THEME_DIM, THEME_LINE, THEME_ACCENT, THEME_BG, THEME_DEEP, THEME_PANEL,
       THEME_PANEL_LOW, THEME_PANEL_HI, THEME_GRID, THEME_SELECTED, THEME_HEADER, THEME_SLOTS };
#define SCOUT_RAW_RGB(r, g, b) ((uint16_t)((((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)) >> 8) | \
    ((((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)) & 0xFF) << 8)))
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
static bool scout_theme_on = true, scout_theme_flashed;
static uint16_t scout_theme[THEME_SLOTS] = {
    SCOUT_RAW_RGB(255,227,169), SCOUT_RAW_RGB(197,143,67), SCOUT_RAW_RGB(150,108,55), SCOUT_RAW_RGB(60,52,32),
    SCOUT_RAW_RGB(255,184,46),  SCOUT_RAW_RGB(7,11,9),     SCOUT_RAW_RGB(4,8,6),      SCOUT_RAW_RGB(17,32,25),
    SCOUT_RAW_RGB(13,24,19),    SCOUT_RAW_RGB(24,36,28),   SCOUT_RAW_RGB(28,44,34),   SCOUT_RAW_RGB(74,52,22),
    SCOUT_RAW_RGB(211,139,53)};
static uint16_t scout_theme_bg565 = 0x0841, scout_theme_accent565 = 0xFDC5;   /* waterfall ramp ends */
#else
static bool scout_theme_on, scout_theme_flashed;
static uint16_t scout_theme[THEME_SLOTS];
static uint16_t scout_theme_bg565, scout_theme_accent565;
#endif

#define SCOUT_RGB_IS(r,g,b,x,y,z) ((r)==(x) && (g)==(y) && (b)==(z))
#define SCOUT_SLOT(slot, r, g, b) (scout_theme_on ? scout_theme[slot] : SCOUT_RAW_RGB(r, g, b))
/* Apostle shades written out in the UI code: they change only when a theme was flashed. */
#define SCOUT_LIT(slot, r, g, b) (scout_theme_flashed ? scout_theme[slot] : SCOUT_RAW_RGB(r, g, b))
#undef CYD_RGB
#define CYD_RGB(r,g,b) ( \
    SCOUT_RGB_IS(r,g,b,238,243,250) ? SCOUT_SLOT(THEME_INK, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,145,161,182) ? SCOUT_SLOT(THEME_MUTED, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,100,110,120) || SCOUT_RGB_IS(r,g,b,100,108,116) ? SCOUT_SLOT(THEME_DIM, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,69,78,88)    ? SCOUT_SLOT(THEME_LINE, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,64,218,190)  ? SCOUT_SLOT(THEME_ACCENT, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,10,14,20) || SCOUT_RGB_IS(r,g,b,9,13,19) ? SCOUT_SLOT(THEME_BG, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,6,9,14) || SCOUT_RGB_IS(r,g,b,8,12,16)   ? SCOUT_SLOT(THEME_DEEP, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,27,38,54) || SCOUT_RGB_IS(r,g,b,26,37,53) ? SCOUT_SLOT(THEME_PANEL, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,17,24,35) || SCOUT_RGB_IS(r,g,b,13,19,28) ? SCOUT_SLOT(THEME_PANEL_LOW, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,20,30,44)    ? SCOUT_SLOT(THEME_PANEL_HI, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,25,36,49)    ? SCOUT_SLOT(THEME_GRID, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,17,58,53) || SCOUT_RGB_IS(r,g,b,17,48,44) ? SCOUT_SLOT(THEME_SELECTED, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,211,139,53)  ? SCOUT_SLOT(THEME_HEADER, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,255,184,46)  ? SCOUT_LIT(THEME_ACCENT, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,255,227,169) ? SCOUT_LIT(THEME_INK, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,197,143,67) || SCOUT_RGB_IS(r,g,b,213,161,91) || SCOUT_RGB_IS(r,g,b,194,138,62) ? SCOUT_LIT(THEME_MUTED, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,150,108,55)  ? SCOUT_LIT(THEME_DIM, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,119,85,42) || SCOUT_RGB_IS(r,g,b,161,108,45) || SCOUT_RGB_IS(r,g,b,60,52,32) ? SCOUT_LIT(THEME_LINE, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,183,125,48)  ? SCOUT_LIT(THEME_HEADER, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,7,11,9) || SCOUT_RGB_IS(r,g,b,8,11,9) || SCOUT_RGB_IS(r,g,b,8,6,4) ? SCOUT_LIT(THEME_BG, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,17,32,25)    ? SCOUT_LIT(THEME_PANEL, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,16,26,18) || SCOUT_RGB_IS(r,g,b,24,32,22) ? SCOUT_LIT(THEME_PANEL_LOW, r,g,b) : \
    SCOUT_RGB_IS(r,g,b,38,31,16)    ? SCOUT_LIT(THEME_SELECTED, r,g,b) : \
    SCOUT_RAW_RGB(r,g,b))

/* Blend of two RGB565 colours (not byte-swapped), `part` of 255 towards b; returns the wire order. */
static uint16_t scout_theme_mix(uint16_t a, uint16_t b, unsigned part) {
    const unsigned r = (((a >> 11) & 31) * (255 - part) + ((b >> 11) & 31) * part + 127) / 255;
    const unsigned g = (((a >> 5) & 63) * (255 - part) + ((b >> 5) & 63) * part + 127) / 255;
    const unsigned l = ((a & 31) * (255 - part) + (b & 31) * part + 127) / 255;
    const uint16_t v = (uint16_t)(r << 11 | g << 5 | l);
    return (uint16_t)(v >> 8 | v << 8);
}

/* c: background, panel, line, text, muted, accent, selected (plain RGB565, as the Flasher writes them). */
static void scout_theme_apply(const uint16_t c[7]) {
    const uint16_t bg = c[0], panel = c[1], line = c[2], muted = c[4], accent = c[5];
    const uint16_t from[THEME_SLOTS][2] = {{c[3], c[3]}, {muted, muted}, {muted, bg}, {line, line}, {accent, accent},
        {bg, bg}, {bg, 0}, {panel, panel}, {bg, panel}, {panel, line}, {panel, line}, {c[6], c[6]}, {accent, bg}};
    static const uint8_t part[THEME_SLOTS] = {0, 0, 64, 0, 0, 0, 96, 0, 128, 32, 64, 0, 40};
    for (unsigned i = 0; i < THEME_SLOTS; ++i) scout_theme[i] = scout_theme_mix(from[i][0], from[i][1], part[i]);
    scout_theme_bg565 = bg;
    scout_theme_accent565 = accent;
    scout_theme_on = scout_theme_flashed = true;
}

/* Waterfall colour for a level of 0..255: background to accent. */
static uint16_t scout_theme_ramp(unsigned level) {
    return scout_theme_mix(scout_theme_bg565, scout_theme_accent565, level);
}
