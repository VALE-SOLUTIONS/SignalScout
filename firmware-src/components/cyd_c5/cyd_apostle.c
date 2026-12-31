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

/* T-Display / 1.47 path: Apostle RLE + Apostle glyph atlas at native 170×320. */
static void apostle_label_row(uint16_t *row, int screen_y, const apostle_label_t *label) {
    const apostle_font_t *f = &apostle_fonts[label->font];
    const int baseline = label->baseline;
    const int glyph_y = screen_y - baseline + f->baseline;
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
            const int at = (x + 5) / 10 + i;
            if (at < 2 || at >= CYD_W - 2) continue;
            const unsigned pixel = glyph_y * f->width + i;
            const unsigned alpha = pixel & 1 ? data[pixel >> 1] & 15 : data[pixel >> 1] >> 4;
            if (alpha) row[at] = apostle_blend(label->ink, row[at], alpha);
        }
    }
}

void cyd_apostle_draw(apostle_screen_t screen, unsigned focus, const apostle_label_t *labels, size_t count) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    /* Watch secondary Apostle pages still letterbox 170×320 art 1:1 (no stretch).
     * Home does not use this path — see cyd_apostle_home. */
    (void)focus;
    const unsigned page = screen == APOSTLE_SETTINGS ? screen + focus % 5 : screen;
    const uint8_t *run = apostle_art + apostle_images[page];
    uint16_t *buffer = cyd_band(), colour = 0;
    unsigned remaining = 0;
    for (int art_y = 0; art_y < APOSTLE_Y0; ++art_y) {
        for (int x = 0; x < APOSTLE_ART_W; ++x) {
            if (!remaining) {
                remaining = run[0] | (unsigned)run[1] << 8;
                colour = run[2] | (unsigned)run[3] << 8;
                run += 4;
            }
            --remaining;
        }
    }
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
            /* Labels: stock Inter fonts at 1:1 screen coords mapped from art space. */
            for (size_t k = 0; k < count; ++k) {
                const apostle_label_t *label = &labels[k];
                if (!label->text || !label->text[0]) continue;
                cyd_font_t font = CYD_FONT_SMALL;
                int height = 15;
                if (label->font >= APOSTLE_27_BOLD) { font = CYD_FONT_NUMBER; height = 44; }
                else if (label->font >= APOSTLE_22_BOLD) { font = CYD_FONT_TITLE; height = 23; }
                else if (label->font >= APOSTLE_11_BOLD) { font = CYD_FONT_UI; height = 18; }
                const int top = apostle_art_to_screen_y(label->baseline) - height + 3;
                const int width = cyd_label_width(label->text, font);
                int x = apostle_art_to_screen_x(label->x);
                if (label->align == APOSTLE_CENTER) x -= width / 2;
                if (label->align == APOSTLE_RIGHT) x -= width;
                cyd_label_overlay_row(row, 0, y + j, CYD_W, x, top, label->text, label->ink, font);
            }
        }
        cyd_blit(0, y, CYD_W, rows, buffer);
    }
#else
    const unsigned page = screen == APOSTLE_SETTINGS ? screen + focus % 5 : screen;
    const uint8_t *run = apostle_art + apostle_images[page];
    uint16_t *buffer = cyd_band(), colour = 0;
    unsigned remaining = 0;
    for (int y = 0; y < CYD_H; y += CYD_BAND_LINES) {
        const int rows = CYD_H - y < CYD_BAND_LINES ? CYD_H - y : CYD_BAND_LINES;
        for (int j = 0; j < rows; ++j) {
            uint16_t *row = buffer + CYD_W * j;
            for (int x = 0; x < CYD_W; ++x) {
                if (!remaining) {
                    remaining = run[0] | (unsigned)run[1] << 8;
                    colour = run[2] | (unsigned)run[3] << 8;
                    run += 4;
                }
                row[x] = colour;
                --remaining;
            }
            for (size_t k = 0; k < count; ++k) apostle_label_row(row, y + j, &labels[k]);
        }
        cyd_blit(0, y, CYD_W, rows, buffer);
    }
#endif
}

#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* Watch: one native chrome for every page — Inter text + Apostle TL/BR chamfer boxes.
 * Panel 4-R5 mm fillet is masked globally (scout_watch_mask_corners). */
enum { WATCH_CHAMFER = 6 };

static void watch_chamfer_stroke(int x, int y, int w, int h, uint16_t colour) {
    int cut = WATCH_CHAMFER;
    if (cut > w / 3) cut = w / 3;
    if (cut > h / 3) cut = h / 3;
    if (cut < 2) cut = 2;
    cyd_hline(x + cut, y, w - cut, colour);
    cyd_hline(x, y + h - 1, w - cut, colour);
    cyd_vline(x, y + cut, h - cut, colour);
    cyd_vline(x + w - 1, y, h - cut, colour);
    for (int i = 0; i <= cut; ++i) cyd_hline(x + i, y + cut - i, 1, colour);
    for (int i = 0; i <= cut; ++i) cyd_hline(x + w - 1 - i, y + h - 1 - (cut - i), 1, colour);
}

/* Sample at pixel centres. A constant inset keeps all corner arcs
 * concentric with the panel, including where the arcs meet the straight edges. */
static int watch_edge_inset(int radius, int row) {
    if (row >= radius) return 0;
    const int d = 2 * radius - 1 - 2 * row;
    int inset = 0;
    while (inset < radius) {
        const int x = 2 * radius - 1 - 2 * inset;
        if (x * x + d * d <= 4 * radius * radius) break;
        ++inset;
    }
    return inset;
}

/* Rasterize a one-pixel ring as outer shape minus inner shape, so there are
 * no gaps on the corner diagonals and no background fill over the content. */
static void watch_bezel_frame(uint16_t stroke) {
    const int gap = WATCH_BEZEL_GAP, radius = WATCH_PANEL_R - gap;
    const int w = CYD_W - 2 * gap, h = CYD_H - 2 * gap;
    for (int row = 0; row < radius; ++row) {
        const int outer = watch_edge_inset(radius, row);
        const int band = row ? 1 + watch_edge_inset(radius - 1, row - 1) - outer : w - 2 * outer;
        const int top = gap + row, bottom = CYD_H - 1 - top;
        cyd_hline(gap + outer, top, band, stroke);
        cyd_hline(gap + outer, bottom, band, stroke);
        if (row) {
            cyd_hline(CYD_W - gap - outer - band, top, band, stroke);
            cyd_hline(CYD_W - gap - outer - band, bottom, band, stroke);
        }
    }
    cyd_vline(gap, gap + radius, h - 2 * radius, stroke);
    cyd_vline(CYD_W - 1 - gap, gap + radius, h - 2 * radius, stroke);
}

enum { WATCH_EDGE_BAR_R = WATCH_PANEL_R - WATCH_SAFE, WATCH_HEAD_PAD = 16 };

/* A footer button can cover either end of the band. Trim only the pixels that
 * this particular draw touched, so it cannot erase a neighbouring button. */
static void watch_trim_footer(int x, int w) {
    for (int row = 0; row < WATCH_HOME_FOOT_H; ++row) {
        const int y = WATCH_HOME_FOOT_Y + WATCH_HOME_FOOT_H - 1 - row;
        const int inset = watch_edge_inset(WATCH_EDGE_BAR_R, row);
        const int left = WATCH_SAFE + inset, right = CYD_W - WATCH_SAFE - inset;
        const int a = x + w < left ? x + w : left;
        const int b = x > right ? x : right;
        if (a > x) cyd_hline(x, y, a - x, WATCH_BG);
        if (x + w > b) cyd_hline(b, y, x + w - b, WATCH_BG);
    }
}

static void watch_header_fill(int x, int w, uint16_t colour) {
    for (int row = 0; row < WATCH_HOME_HEAD_H; ++row) {
        const int inset = watch_edge_inset(WATCH_EDGE_BAR_R, row);
        const int a = x > WATCH_SAFE + inset ? x : WATCH_SAFE + inset;
        const int b = x + w < CYD_W - WATCH_SAFE - inset ? x + w : CYD_W - WATCH_SAFE - inset;
        if (b > a) cyd_hline(a, WATCH_HOME_HEAD_Y + row, b - a, colour);
    }
}

void cyd_watch_back(void) {
    const uint16_t head = CYD_RGB(211,139,53);
    watch_header_fill(WATCH_SAFE, WATCH_HEADER_BACK_W, head);
    cyd_label(WATCH_SAFE + WATCH_HEAD_PAD, WATCH_HOME_HEAD_Y + 3, "< Back", WATCH_INK_DARK, head, CYD_FONT_SMALL);
}

void cyd_watch_box(int x, int y, int w, int h, uint16_t fill, uint16_t stroke) {
    if (w <= 0 || h <= 0) return;
    cyd_fill(x, y, w, h, fill);
    watch_chamfer_stroke(x, y, w, h, stroke);
    if (y == WATCH_HOME_FOOT_Y && h == WATCH_HOME_FOOT_H) watch_trim_footer(x, w);
}

void cyd_watch_chrome(const char *banner, uint16_t banner_ink, const char *foot) {
    const uint16_t head = CYD_RGB(211,139,53), border = CYD_RGB(151,99,36);
    const uint16_t status_bg = CYD_RGB(16,26,18), foot_bg = CYD_RGB(38,31,16);
    const int width = CYD_W, height = CYD_H, inner = width - 2 * WATCH_SAFE;
    char upper[40];
    size_t n = 0;
    for (const char *p = banner ? banner : ""; *p && n + 1 < sizeof(upper); ++p)
        upper[n++] = (*p >= 'a' && *p <= 'z') ? (char)(*p - 32) : *p;
    upper[n] = 0;

    cyd_fill(0, 0, width, height, WATCH_BG);
    watch_bezel_frame(border);

    watch_header_fill(WATCH_SAFE, inner, head);
    cyd_label(WATCH_SAFE + WATCH_HEAD_PAD, WATCH_HOME_HEAD_Y + (WATCH_HOME_HEAD_H - 15) / 2,
              "VALE", WATCH_INK_DARK, head, CYD_FONT_SMALL);
    cyd_label(width - WATCH_SAFE - WATCH_HEAD_PAD - cyd_label_width("SIGNALSCOUT", CYD_FONT_SMALL),
              WATCH_HOME_HEAD_Y + (WATCH_HOME_HEAD_H - 15) / 2,
              "SIGNALSCOUT", WATCH_INK_DARK, head, CYD_FONT_SMALL);

    cyd_watch_box(WATCH_SAFE, WATCH_HOME_STATUS_Y, inner, WATCH_HOME_STATUS_H, status_bg, banner_ink);
    {
        const cyd_font_t font = cyd_label_width(upper, CYD_FONT_UI) <= inner - 12 ? CYD_FONT_UI : CYD_FONT_SMALL;
        const int fh = font == CYD_FONT_UI ? 18 : 15;
        cyd_label((width - cyd_label_width(upper, font)) / 2,
                  WATCH_HOME_STATUS_Y + (WATCH_HOME_STATUS_H - fh) / 2,
                  upper, banner_ink, status_bg, font);
    }

    cyd_watch_box(WATCH_SAFE, WATCH_HOME_FOOT_Y, inner, WATCH_HOME_FOOT_H, foot_bg, CYD_RGB(161,108,45));
    if (foot && foot[0])
        cyd_label((width - cyd_label_width(foot, CYD_FONT_SMALL)) / 2,
                  WATCH_HOME_FOOT_Y + (WATCH_HOME_FOOT_H - 15) / 2,
                  foot, WATCH_AMBER, foot_bg, CYD_FONT_SMALL);
}

/* Word-wrap into width w; returns the y after the last drawn line. */
int cyd_watch_wrap(int x, int y, int w, const char *text, uint16_t fg, uint16_t bg,
                   cyd_font_t font, int line_h, int max_lines) {
    char line[64];
    const char *p = text ? text : "";
    int lines = 0;
    while (*p && lines < max_lines) {
        while (*p == ' ') ++p;
        size_t len = 0, fit = 0;
        while (p[len] && len + 1 < sizeof(line)) {
            memcpy(line, p, len + 1);
            line[len + 1] = 0;
            if (cyd_label_width(line, font) > w) break;
            ++len;
            if (p[len] == ' ' || p[len] == 0) fit = len;
        }
        if (!fit) fit = len ? len : 1;   /* one long word: hard break */
        memcpy(line, p, fit);
        line[fit] = 0;
        cyd_label(x, y, line, fg, bg, font);
        p += fit;
        y += line_h;
        ++lines;
    }
    return y;
}

void cyd_apostle_home(const char *status, uint16_t status_ink, const char *action,
                      const char *const values[], const char *const ages[], unsigned pending) {
    static const char *const tags[WATCH_HOME_LANE_COUNT] = {"VIDEO", "CONTROL LINK", "REMOTE ID"};
    const int lane_h = WATCH_HOME_LANE_H;
    const bool frame = cyd_frame_begin();

    cyd_watch_chrome(status, status_ink, action && action[0] ? action : "HOLD: SETTINGS");
    for (unsigned i = 0; i < WATCH_HOME_LANE_COUNT; ++i) {
        const int y = WATCH_HOME_LANE_Y + (int)i * WATCH_HOME_LANE_PITCH;
        const bool received = values[i] && values[i][0];
        const int tag_y = y + 3;
        const int val_y = y + 3 + 15 + (lane_h - 3 - 15 - 18) / 2;
        cyd_watch_box(WATCH_HOME_LANE_X, y, WATCH_HOME_LANE_W, lane_h, WATCH_LANE_BG, WATCH_STROKE);
        cyd_label(WATCH_HOME_LANE_X + 8, tag_y, tags[i], WATCH_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        cyd_label(WATCH_HOME_LANE_X + 8, val_y,
                  received ? values[i] : "No recent hit",
                  received ? WATCH_VALUE : WATCH_DIM, WATCH_LANE_BG, CYD_FONT_UI);
        if (ages[i] && ages[i][0])
            cyd_label(WATCH_HOME_LANE_X + WATCH_HOME_LANE_W - 8 - cyd_label_width(ages[i], CYD_FONT_SMALL),
                      val_y + 1, ages[i], WATCH_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        if (pending & (1u << i))
            cyd_label(WATCH_HOME_LANE_X + WATCH_HOME_LANE_W - 8 - cyd_label_width("NEW", CYD_FONT_SMALL),
                      tag_y, "NEW", WATCH_AMBER, WATCH_LANE_BG, CYD_FONT_SMALL);
    }
    if (frame) cyd_frame_end(0, 0);
}
#else
void cyd_apostle_home(const char *status, uint16_t status_ink, const char *action,
                      const char *const values[4], const char *const ages[4], unsigned pending) {
    const uint16_t amber = CYD_RGB(255,184,46), dim = CYD_RGB(197,143,67);
    apostle_label_t labels[14] = {
        {86,43,status,status_ink,APOSTLE_9_BOLD,APOSTLE_CENTER},
        {86,301,action,amber,APOSTLE_9_BOLD,APOSTLE_CENTER},
    };
    size_t count = 2;
    for (unsigned i = 0; i < WATCH_HOME_LANE_COUNT; ++i) {
        const int y = 66 + 49 * i;
        const bool received = values[i][0] != '\0';
        labels[count++] = (apostle_label_t){14,y+32,received ? values[i] : "No recent hit",
                                           received ? CYD_RGB(255,227,169) : dim,APOSTLE_12,APOSTLE_LEFT};
        labels[count++] = (apostle_label_t){154,y+30,ages[i],dim,APOSTLE_9,APOSTLE_RIGHT};
        if (pending & (1u << i))
            labels[count++] = (apostle_label_t){153,y+14,"NEW",amber,APOSTLE_9_BOLD,APOSTLE_RIGHT};
    }
    cyd_apostle_draw(APOSTLE_MONITOR, 0, labels, count);
}
#endif
