/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>
#include "cyd_c5.h"
#include "cyd_apostle.h"

typedef struct {
    uint32_t offset;
    uint8_t width, height, baseline;
    uint16_t advance, stride;
} apostle_font_t;
#include "apostle/art_index.h"

extern const uint8_t apostle_art[] asm("_binary_art_bin_start");

static uint16_t apostle_blend(uint16_t fg, uint16_t bg, unsigned alpha) {
    fg = (fg << 8) | (fg >> 8);
    bg = (bg << 8) | (bg >> 8);
    const unsigned mix = 15 - alpha;
    const unsigned r = ((fg >> 11) * alpha + (bg >> 11) * mix + 7) / 15;
    const unsigned g = (((fg >> 5) & 63) * alpha + ((bg >> 5) & 63) * mix + 7) / 15;
    const unsigned b = ((fg & 31) * alpha + (bg & 31) * mix + 7) / 15;
    const uint16_t pixel = (r << 11) | (g << 5) | b;
    return (pixel << 8) | (pixel >> 8);
}

static void apostle_label_row(uint16_t *row, int art_y, const apostle_label_t *label) {
    const apostle_font_t *f = &apostle_fonts[label->font];
    const int glyph_y = art_y - label->baseline + f->baseline;
    if (glyph_y < 0 || glyph_y >= f->height) return;
    const int length = (int)strlen(label->text) * f->advance;
    int x = (label->x - 1) * 10;
    if (label->align == APOSTLE_CENTER) x -= length / 2;
    if (label->align == APOSTLE_RIGHT) x -= length;
    for (const char *p = label->text; *p; p++, x += f->advance) {
        const unsigned c = (unsigned char)*p;
        const unsigned glyph = (c >= 32 && c <= 126 ? c : '?') - 32;
        const uint8_t *data = apostle_art + f->offset + glyph * f->stride;
        for (int i = 0; i < f->width; ++i) {
            const int at = APOSTLE_X0 + (x + 5) / 10 + i;
            if (at < APOSTLE_X0 + 2 || at >= APOSTLE_X0 + APOSTLE_ART_W - 2) continue;
            if (at < 0 || at >= CYD_W) continue;
            const unsigned pixel = glyph_y * f->width + i;
            const unsigned alpha = pixel & 1 ? data[pixel >> 1] & 15 : data[pixel >> 1] >> 4;
            if (alpha) row[at] = apostle_blend(label->ink, row[at], alpha);
        }
    }
}

static void apostle_rle_consume(const uint8_t **run, unsigned *remaining, uint16_t *colour, unsigned pixels) {
    while (pixels) {
        if (!*remaining) {
            *remaining = (*run)[0] | (unsigned)(*run)[1] << 8;
            *colour = (*run)[2] | (unsigned)(*run)[3] << 8;
            *run += 4;
        }
        const unsigned take = *remaining < pixels ? *remaining : pixels;
        *remaining -= take;
        pixels -= take;
    }
}

void cyd_apostle_draw(apostle_screen_t screen, unsigned focus, const apostle_label_t *labels, size_t count) {
    const unsigned page = screen == APOSTLE_SETTINGS ? screen + focus % 5 : screen;
    const uint8_t *run = apostle_art + apostle_images[page];
    uint16_t *buffer = cyd_band(), colour = 0;
    unsigned remaining = 0;
    apostle_rle_consume(&run, &remaining, &colour, (unsigned)APOSTLE_Y0 * APOSTLE_ART_W);
    for (int y = 0; y < CYD_H; y += CYD_BAND_LINES) {
        const int rows = CYD_H - y < CYD_BAND_LINES ? CYD_H - y : CYD_BAND_LINES;
        for (int j = 0; j < rows; ++j) {
            uint16_t *row = buffer + CYD_W * j;
            for (int x = 0; x < CYD_W; ++x) row[x] = 0;
            for (int x = 0; x < APOSTLE_ART_W; ++x) {
                if (!remaining) {
                    remaining = run[0] | (unsigned)run[1] << 8;
                    colour = run[2] | (unsigned)run[3] << 8;
                    run += 4;
                }
                row[APOSTLE_X0 + x] = colour;
                --remaining;
            }
            const int art_y = y + j + APOSTLE_Y0;
            for (size_t k = 0; k < count; ++k) apostle_label_row(row, art_y, &labels[k]);
        }
        cyd_blit(0, y, CYD_W, rows, buffer);
    }
}

void cyd_apostle_home(const char *status, uint16_t status_ink, const char *action,
                      const char *const values[4], const char *const ages[4], unsigned pending) {
    const uint16_t amber = CYD_RGB(255,184,46), dim = CYD_RGB(197,143,67);
    apostle_label_t labels[14] = {
        {86,43,status,status_ink,APOSTLE_9_BOLD,APOSTLE_CENTER},
        {86,301,action,amber,APOSTLE_9_BOLD,APOSTLE_CENTER},
    };
    size_t count = 2;
    for (unsigned i = 0; i < 4; ++i) {
        const int y = 66 + 49 * i;
        const bool received = values[i][0] != '\0';
        labels[count++] = (apostle_label_t){14,y+32,received ? values[i] : "No recent hit",
                                           received ? CYD_RGB(255,227,169) : dim,APOSTLE_12,APOSTLE_LEFT};
        labels[count++] = (apostle_label_t){154,y+30,ages[i],dim,APOSTLE_9,APOSTLE_RIGHT};
        if (pending & (1u << i))
            labels[count++] = (apostle_label_t){153,y+14,"NEW",amber,APOSTLE_9_BOLD,APOSTLE_RIGHT};
    }
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    labels[1].text = "HOLD: SETTINGS · TAP LANES";
#endif
    cyd_apostle_draw(APOSTLE_MONITOR, 0, labels, count);
}
