/* SPDX-License-Identifier: GPL-3.0-or-later
 * Video background and the shared text plaque.
 *
 * When analog video has been decoded into the existing PSRAM picture (sv_picture), the page BODY background (the plain
 * fill behind the content, below the shared header) shows that picture, dimmed, in place of the flat colour. Buttons,
 * row boxes, plaques, the header and every other widget are drawn on top exactly as before.
 *
 * Nothing here owns memory: the picture is the video decoder's own buffer (allocated once at start, never freed, and
 * only written on the UI/scan task that also draws), the flags live in scout_cold (LP SRAM on boards without PSRAM).
 * Boards without PSRAM never allocate sv_picture, so scout_vbg_supported() is false there and every call is a no-op.
 *
 * Text drawn straight on the body background gets a small solid dark plaque while the video is active. That is done
 * once, in scout_label(), which replaces cyd_label() for the whole UI (see the macro at the end of this file); a label is
 * "plain" when the background colour it is drawn on equals the body colour of the page (scout_cold.body_colour). */
#pragma once
#define SCOUT_VBG_DIM 38                  /* percent brightness of the video behind the UI */
#define SCOUT_PLAQUE_PAD 2                /* px around the measured text */
#define SCOUT_PLAQUE_COLOUR CYD_RGB(6,9,14)
#define SCOUT_VBG_AGE_US SCOUT_ALL_ANALOG_AGE_US   /* the last decoded picture stays usable this long */
#define SCOUT_UI_ALERT_US 10000000LL
#define SCOUT_UI_FLASH_US 500000LL        /* one colour of the Home exclamation point: at most 2 colour changes a second */      /* Home shows the alert marker this long after the last alert hit */

static void scout_round(int x, int y, int w, int h, int radius, uint16_t colour);
/* Header height: the shared header (date/time, centre signals, battery, title) is painted by scout_profile_banner. */
static int scout_header_h(void) { return cyd_height() < 120 ? 22 : 40; }
static int scout_font_h(cyd_font_t f) { return f == CYD_FONT_SMALL ? 15 : f == CYD_FONT_UI ? 18 : f == CYD_FONT_TITLE ? 23 : 44; }

/* Capability: a board can show video backgrounds exactly when it can keep a decoded picture (PSRAM). */
static bool scout_vbg_supported(void) { return sv_picture != NULL; }
/* A complete recent picture is available and the user has not turned the feature off. */
static bool scout_vbg_ready(int64_t now) {
    return !scout_cold.video_bg_off && sv_picture && sv_v.rows * 20 >= (unsigned)SCOUT_VIDEO_H * 19 &&
           sv_v.last_row_us && now >= sv_v.last_row_us && now - sv_v.last_row_us < SCOUT_VBG_AGE_US;
}
/* Pages that draw their own full-screen graphics keep their plain look. */
static bool scout_vbg_page_ok(void) {
    return scout.page != SCOUT_SCAN_PAGE && scout.page != SCOUT_BENCH && scout.page != SCOUT_SPECTRUM &&
           scout.page != SCOUT_SIGNAL_CAL && !scout.tuner_open && !scout_full_view && !scout.video_full;
}
/* Recomputes the flag; true when it changed (the caller redraws the page). */
static bool scout_vbg_update(int64_t now) {
    const bool on = scout_vbg_ready(now) && scout_vbg_page_ok() && !scout_wallpaper_visible();
    if (on == scout_cold.video_bg_active) return false;
    scout_cold.video_bg_active = on;
    return true;
}
/* One screen row of the dimmed picture (nearest neighbour, stretched over the body area). A source row that was
 * never decoded keeps the flat colour. */
static void scout_vbg_row(uint16_t *row, int x0, int count, int y, uint16_t bg) {
    const int height = cyd_height(), top = scout_header_h(), span = height - top;
    const int vw = SCOUT_VIDEO_W, vh = SCOUT_VIDEO_H, width = cyd_width();
    int vy = span > 0 ? (int)((int32_t)(y - top) * vh / span) : 0;
    if (vy < 0) vy = 0;
    if (vy >= vh) vy = vh - 1;
    if (!(sv_v.row_seen[vy / 8] & (1u << (vy % 8)))) {
        for (int i = 0; i < count; i++) { row[i] = bg; }
        return;
    }
    const uint8_t *src = sv_picture + (size_t)vy * vw;
    for (int i = 0; i < count; i++) {
        const int x = x0 + i;
        row[i] = sv_grey565(src[(int)((int32_t)x * vw / width)] * SCOUT_VBG_DIM / 100);
    }
}
/* The one body-background fill. Without video it is cyd_fill; with video, rows below the header show the picture. */
static void scout_body_fill(int from, int to, uint16_t bg) {
    const int width = cyd_width();
    if (to > cyd_height()) to = cyd_height();
    if (!scout_cold.video_bg_active) { cyd_fill(0, from, width, to - from, bg); return; }
    scout_cold.body_colour = bg;
    const int top = scout_header_h();
    if (from < top) { const int end = to < top ? to : top; cyd_fill(0, from, width, end - from, bg); from = top; }
    uint16_t *band = cyd_band();
    for (int y = from; y < to; y += CYD_BAND_LINES) {
        const int rows = to - y < CYD_BAND_LINES ? to - y : CYD_BAND_LINES;
        for (int r = 0; r < rows; r++) scout_vbg_row(band + r * width, 0, width, y + r, bg);
        cyd_blit(0, y, width, rows, band);
    }
}

/* A rectangle of body background drawn on top of widgets (the Home notch is cut out of the Signals button this way):
 * it shows the same picture as the rest of the body. */
static void scout_body_rect(int x, int y, int w, int h, uint16_t bg) {
    const int width = cyd_width();
    if (!scout_cold.video_bg_active || y < scout_header_h()) { cyd_fill(x, y, w, h, bg); return; }
    if (x < 0) { w += x; x = 0; }
    if (x + w > width) w = width - x;
    if (w <= 0) return;
    uint16_t *band = cyd_band();
    for (int r = 0; r < h && y + r < cyd_height(); r++) {
        scout_vbg_row(band, x, w, y + r, bg);
        cyd_blit(x, y + r, w, 1, band);
    }
}

/* ------------------------------------------------------------ plaque */
/* The plaque around a label at (x, y): text size plus SCOUT_PLAQUE_PAD each side, clipped to the screen and kept out
 * of the header. False when nothing visible is left. */
static bool scout_plaque_rect(int x, int y, const char *text, cyd_font_t f, int *px, int *py, int *pw, int *ph) {
    if (!text || !text[0]) return false;
    int x0 = x - SCOUT_PLAQUE_PAD, y0 = y - SCOUT_PLAQUE_PAD;
    int x1 = x + cyd_label_width(text, f) + SCOUT_PLAQUE_PAD, y1 = y + scout_font_h(f) + SCOUT_PLAQUE_PAD;
    if (x0 < 0) x0 = 0;
    if (y0 < scout_header_h()) y0 = scout_header_h();
    if (x1 > cyd_width()) x1 = cyd_width();
    if (y1 > cyd_height()) y1 = cyd_height();
    if (x1 - x0 < 2 || y1 - y0 < 2) return false;
    *px = x0; *py = y0; *pw = x1 - x0; *ph = y1 - y0;
    return true;
}
/* Same plaque, one screen row of a streamed strip (labels in a background strip are blended into the row buffer). */
static void scout_plaque_row(uint16_t *row, int row_x, int y, int width, const char *text, int x, int ly, cyd_font_t f) {
    int px, py, pw, ph;
    if (!scout_cold.video_bg_active || !scout_plaque_rect(x, ly, text, f, &px, &py, &pw, &ph) || y < py || y >= py + ph) return;
    const int edge = y - py < py + ph - 1 - y ? y - py : py + ph - 1 - y;
    const int inset = edge == 0 ? 2 : edge == 1 ? 1 : 0;
    for (int i = px + inset; i < px + pw - inset; i++)
        if (i >= row_x && i < row_x + width) row[i - row_x] = SCOUT_PLAQUE_COLOUR;
}
/* The text-drawing path. Plain text (drawn on the page body colour) gets the plaque while the video background is on;
 * everything else, and everything with the video background off, is drawn exactly as cyd_label would. */
static void scout_label(int x, int y, const char *text, uint16_t fg, uint16_t bg, cyd_font_t f) {
    int px, py, pw, ph;
    if (scout_cold.video_bg_active && bg == scout_cold.body_colour && scout_plaque_rect(x, y, text, f, &px, &py, &pw, &ph)) {
        if (pw >= 8 && ph >= 8) scout_round(px, py, pw, ph, 3, SCOUT_PLAQUE_COLOUR);
        else cyd_fill(px, py, pw, ph, SCOUT_PLAQUE_COLOUR);
        bg = SCOUT_PLAQUE_COLOUR;
    }
    (cyd_label)(x, y, text, fg, bg, f);
}
#define cyd_label(x, y, text, fg, bg, f) scout_label((x), (y), (text), (fg), (bg), (f))
