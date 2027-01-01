/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sdkconfig.h"
#include "cyd_c5.h"

typedef enum {
    APOSTLE_MONITOR, APOSTLE_EVENT, APOSTLE_NOTICES, APOSTLE_FAULT,
    APOSTLE_RID, APOSTLE_SPECTRUM, APOSTLE_SETTINGS,
} apostle_screen_t;
typedef enum {
    APOSTLE_7, APOSTLE_8_BOLD, APOSTLE_9, APOSTLE_9_BOLD, APOSTLE_10,
    APOSTLE_11_BOLD, APOSTLE_12, APOSTLE_22_BOLD, APOSTLE_25_BOLD,
    APOSTLE_27_BOLD, APOSTLE_34_BOLD,
} apostle_font_id_t;
typedef enum { APOSTLE_LEFT, APOSTLE_CENTER, APOSTLE_RIGHT } apostle_align_t;

typedef struct {
    int x, baseline;
    const char *text;
    uint16_t ink;
    apostle_font_id_t font;
    apostle_align_t align;
} apostle_label_t;

/* Art is authored 170x320 for T-Display. Waveshare 1.69 is 240x280 — do not
 * stretch RLE into the panel. Home is drawn natively; other pages letterbox. */
#ifndef APOSTLE_ART_W
#define APOSTLE_ART_W 170
#endif
#ifndef APOSTLE_ART_H
#define APOSTLE_ART_H 320
#endif
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* Waveshare 1.69: AA corners 4-R5 mm ≈ 43 px. Even vertical rhythm for home. */
#define WATCH_PANEL_R 43
/* Distances from the nominal visible glass edge, not from its bounding-box
 * corners. Insetting a rounded rectangle also subtracts from its radius. */
#define WATCH_BEZEL_GAP 4
#define WATCH_SAFE 18 /* Content and touch layout are independent of the frame. */
#define WATCH_HEADER_BACK_W 62
#define WATCH_HOME_GAP 5
#define WATCH_HOME_HEAD_H 22
#define WATCH_HOME_STATUS_H 26
#define WATCH_HOME_FOOT_H 24
#define WATCH_HOME_HEAD_Y WATCH_SAFE
#define WATCH_HOME_STATUS_Y (WATCH_HOME_HEAD_Y + WATCH_HOME_HEAD_H + WATCH_HOME_GAP)
#define WATCH_HOME_LANE_Y (WATCH_HOME_STATUS_Y + WATCH_HOME_STATUS_H + WATCH_HOME_GAP)
#define WATCH_HOME_FOOT_Y (CYD_H - WATCH_SAFE - WATCH_HOME_FOOT_H)
#define WATCH_HOME_LANE_COUNT 3
#define WATCH_HOME_LANE_PITCH ((WATCH_HOME_FOOT_Y - WATCH_HOME_LANE_Y) / WATCH_HOME_LANE_COUNT)
#define WATCH_HOME_LANE_H (WATCH_HOME_LANE_PITCH - WATCH_HOME_GAP)
#define WATCH_HOME_LANE_X WATCH_SAFE
#define WATCH_HOME_LANE_W (CYD_W - 2 * WATCH_SAFE)
#define APOSTLE_X0 ((CYD_W - APOSTLE_ART_W) / 2)
#define APOSTLE_Y0 ((APOSTLE_ART_H - CYD_H) / 2)
/* Shared native chrome for every watch page (home, setup lists, Apostle detail pages). */
#define WATCH_CONTENT_X WATCH_SAFE
#define WATCH_CONTENT_W (CYD_W - 2 * WATCH_SAFE)
#define WATCH_CONTENT_Y WATCH_HOME_LANE_Y
#define WATCH_CONTENT_B (WATCH_HOME_FOOT_Y - WATCH_HOME_GAP)
#define WATCH_ROW_PITCH 30
#define WATCH_ROW_H 26
#define WATCH_BG CYD_RGB(7,11,9)
#define WATCH_LANE_BG CYD_RGB(17,32,25)
#define WATCH_STROKE CYD_RGB(119,85,42)
#define WATCH_SEL_BG CYD_RGB(183,125,48)
#define WATCH_INK_DARK CYD_RGB(8,11,9)
#define WATCH_AMBER CYD_RGB(255,184,46)
#define WATCH_DIM CYD_RGB(197,143,67)
#define WATCH_VALUE CYD_RGB(255,227,169)
void cyd_watch_box(int x, int y, int w, int h, uint16_t fill, uint16_t stroke);
void cyd_watch_chrome(const char *banner, uint16_t banner_ink, const char *foot);
void cyd_watch_back(void);
void cyd_watch_frame(uint16_t stroke);
int cyd_watch_wrap(int x, int y, int w, const char *text, uint16_t fg, uint16_t bg,
                   cyd_font_t font, int line_h, int max_lines);
static inline int apostle_screen_to_art_x(int x) { return x - APOSTLE_X0; }
static inline int apostle_screen_to_art_y(int y) { return y + APOSTLE_Y0; }
static inline int apostle_art_to_screen_x(int art_x) { return APOSTLE_X0 + art_x; }
static inline int apostle_art_to_screen_y(int art_y) { return art_y - APOSTLE_Y0; }
#else
#define APOSTLE_X0 0
#define APOSTLE_Y0 0
static inline int apostle_screen_to_art_x(int x) { return x; }
static inline int apostle_screen_to_art_y(int y) { return y; }
static inline int apostle_art_to_screen_x(int art_x) { return art_x; }
static inline int apostle_art_to_screen_y(int art_y) { return art_y; }
#endif

void cyd_apostle_draw(apostle_screen_t screen, unsigned focus, const apostle_label_t *labels, size_t count);
void cyd_apostle_home(const char *status, uint16_t status_ink, const char *action,
                      const char *const values[], const char *const ages[], unsigned pending);
