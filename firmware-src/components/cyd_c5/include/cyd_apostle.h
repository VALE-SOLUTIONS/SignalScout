/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stddef.h>
#include <stdint.h>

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

/* The SVG coordinates are 172x320. The portrait panel omits one outer pixel per side. */
void cyd_apostle_draw(apostle_screen_t screen, unsigned focus, const apostle_label_t *labels, size_t count);
void cyd_apostle_home(const char *status, uint16_t status_ink, const char *action,
                      const char *const values[4], const char *const ages[4], unsigned pending);
