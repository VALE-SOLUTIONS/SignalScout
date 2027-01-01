/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "cyd_c5.h"
#define SCOUT_SPEC_X 12
#define SCOUT_SPEC_Y 38
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
#define SCOUT_SPEC_W 148   /* Keep the 1.47-inch board's sweep resolution for RF analysis. */
#else
#define SCOUT_SPEC_W (CYD_W - 24)
#endif
#define SCOUT_SPEC_H 27
/* 172-px panels: narrow in portrait (172 x 320), short in landscape (320 x 172). */
#define SCOUT_NARROW (CYD_W < 200 && !cyd_landscape())
#define SCOUT_SHORT (CYD_W < 200 && cyd_landscape())
/* 240 x 280 portrait (Waveshare 1.69): 40 px less height than the CYD. */
#define SCOUT_LOW (CYD_H < 320 && !cyd_landscape())
#define SCOUT_MAX_VIDEO_H 180
/* Video keeps analog's 4:3: 240 x 180 on the CYD, 172 x 129 narrow, 176 x 132 short
 * (centred under the 40-px top bar; the scan graph and buttons give way to it), and 186 x 140 low. */
#define SCOUT_VIDEO_W (SCOUT_SHORT ? 176 : SCOUT_LOW ? 186 : cyd_width())
#define SCOUT_VIDEO_H (SCOUT_SHORT ? 132 : SCOUT_LOW ? 140 : cyd_landscape() ? 118 : CYD_W < 200 ? CYD_W * 3 / 4 : SCOUT_MAX_VIDEO_H)
#define SCOUT_VIDEO_X (SCOUT_SHORT ? (cyd_width() - 176) / 2 : SCOUT_LOW ? (CYD_W - 186) / 2 : 0)
#define SCOUT_VIDEO_Y (SCOUT_SHORT ? 40 : cyd_landscape() ? 82 : 100)
#define SCOUT_BUTTON_Y (cyd_height() - 36)
#define SCOUT_BUTTON_H 32
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
#include "cyd_apostle.h"
#define SCOUT_SCAN_PLOT_Y(landscape) ((landscape) ? SCOUT_SPEC_Y : WATCH_CONTENT_Y)
#define SCOUT_SCAN_PLOT_H(landscape) ((landscape) ? SCOUT_SPEC_H : 23)
#define SCOUT_SCAN_BUTTON_Y(landscape) ((landscape) ? CYD_W - 36 : WATCH_HOME_FOOT_Y)
#define SCOUT_SCAN_BUTTON_H(landscape) ((landscape) ? SCOUT_BUTTON_H : WATCH_HOME_FOOT_H)
#undef SCOUT_VIDEO_W
#undef SCOUT_VIDEO_H
#undef SCOUT_VIDEO_X
#undef SCOUT_VIDEO_Y
#define SCOUT_VIDEO_W (cyd_landscape() ? cyd_width() : 144)
#define SCOUT_VIDEO_H (cyd_landscape() ? 118 : 108)
#define SCOUT_VIDEO_X ((cyd_width() - SCOUT_VIDEO_W) / 2)
#define SCOUT_VIDEO_Y (cyd_landscape() ? 82 : WATCH_CONTENT_Y + 45)
#else
#define SCOUT_SCAN_PLOT_Y(landscape) SCOUT_SPEC_Y
#define SCOUT_SCAN_PLOT_H(landscape) SCOUT_SPEC_H
#define SCOUT_SCAN_BUTTON_Y(landscape) (((landscape) ? CYD_W : CYD_H) - 36)
#define SCOUT_SCAN_BUTTON_H(landscape) SCOUT_BUTTON_H
#endif
#define SCOUT_ARROW_W(landscape) ((landscape) ? 32 : 24)
#define SCOUT_RESCAN_Y 44
#define SCOUT_SETTING_H 32
#define SCOUT_ORIENTATION_Y 82
#define SCOUT_SIGNAL_CAL_Y 118
#define SCOUT_WALLPAPER_Y 154
#define SCOUT_CALIBRATE_Y 190
/* Low portrait: the factory-calibrated touch needs no "Calibrate touch" row, so Start page takes it. */
#define SCOUT_TEST_LED_PORTRAIT_Y (CYD_H < 320 ? 226 : 232)
#define SCOUT_ALL_ROW_Y 55
#define SCOUT_ALL_ROW_H(landscape) ((landscape) ? 30 : CYD_H < 320 ? 40 : 46)
#define SCOUT_ALL_ROW_PITCH(landscape) (SCOUT_ALL_ROW_H(landscape) + ((landscape) || CYD_H < 320 ? 4 : 6))
#define SCOUT_MENU_TOOL_Y(landscape) ((landscape) ? 192 : CYD_H < 320 ? 232 : 264)
#define SCOUT_MENU_TOOL_H(landscape) ((landscape) ? 20 : CYD_H < 320 ? 22 : 24)
#define SCOUT_MENU_TOOL_PITCH(landscape) (SCOUT_MENU_TOOL_H(landscape) + ((landscape) || CYD_H >= 320 ? 4 : 2))
#define SCOUT_START_PAGE_Y(landscape) ((landscape) ? SCOUT_RESCAN_Y : CYD_H < 320 ? SCOUT_CALIBRATE_Y : 270)
#define SCOUT_CAL_ROW_Y 48
#define SCOUT_CAL_ROW_H 32
#define SCOUT_CAL_ROW_PITCH 37
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* 1.69 watch: rows sit between the shared chrome's status banner and footer
 * (WATCH_CONTENT_Y = 76, WATCH_HOME_FOOT_Y = 238 in cyd_apostle.h). */
#define SCOUT_SETUP_ROW_Y 76
#define SCOUT_SETUP_FOOT_Y 238
#define SCOUT_SETUP_ROW_PITCH_MAX 30
#define SCOUT_SETUP_CHAMFER 6
#elif CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
/* Apostle-style setup lists (Display/Alerts/Calibration/…) on T-Display. */
#define SCOUT_SETUP_ROW_Y 100
#define SCOUT_SETUP_FOOT_Y 258
#define SCOUT_SETUP_ROW_PITCH_MAX 38
#define SCOUT_SETUP_CHAMFER 6
#endif
#define SCOUT_LOG_ROW_Y 66
#define SCOUT_LOG_ROW_H 36
/* A short screen (172 px) drops the bottom buttons to fit two rows. */
#define SCOUT_LOG_ROWS(height) (((height) - SCOUT_LOG_ROW_Y - ((height) < 200 ? 4 : 52)) / SCOUT_LOG_ROW_H)
/* Home: the Live Video button's slot above the Signals button. Always reserved (so the icon never jumps when the
 * button appears); the button is the middle SCOUT_LIVE_BTN_H px of the slot. Screens under 150 px tall have no slot. */
#define SCOUT_LIVE_SLOT_H 24
#define SCOUT_LIVE_BTN_H 18
#define SCOUT_LIVE_W(w) ((w) < 140 ? (w) - 40 : 96)
/* The slot exists on tall enough layouts: 32 px buttons and at least 70 px between the Home header and the Signals row. */
#define SCOUT_LIVE_ROOM(button_h,menu_y) ((button_h) >= 32 && (menu_y) - 44 >= 70)
