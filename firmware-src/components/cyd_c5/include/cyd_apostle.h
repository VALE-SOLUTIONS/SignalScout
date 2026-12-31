/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "sdkconfig.h"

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

/* Art is authored 170x320 (172 SVG with 1 px crop per side). On 240x280 watch panels
 * the art is letterboxed horizontally and cropped 20 px top/bottom. */
#ifndef APOSTLE_ART_W
#define APOSTLE_ART_W 170
#endif
#ifndef APOSTLE_ART_H
#define APOSTLE_ART_H 320
#endif
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
#define APOSTLE_X0 ((CYD_W - APOSTLE_ART_W) / 2)
#define APOSTLE_Y0 ((APOSTLE_ART_H - CYD_H) / 2)
#else
#define APOSTLE_X0 0
#define APOSTLE_Y0 0
#endif

void cyd_apostle_draw(apostle_screen_t screen, unsigned focus, const apostle_label_t *labels, size_t count);
void cyd_apostle_home(const char *status, uint16_t status_ink, const char *action,
                      const char *const values[4], const char *const ages[4], unsigned pending);
