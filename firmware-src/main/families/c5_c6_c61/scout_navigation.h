/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "scout_layout.h"
enum { SCOUT_MENU, SCOUT_SCAN_PAGE, SCOUT_SETTINGS, SCOUT_BENCH, SCOUT_SPECTRUM, SCOUT_CONTROL, SCOUT_REMOTE_ID, SCOUT_SIGNAL_LOG, SCOUT_SIGNAL_CAL, SCOUT_ALERTS,
       SCOUT_DISPLAY, SCOUT_SIGNAL_SETTINGS, SCOUT_BATTERY, SCOUT_CLOCK };
enum { SCOUT_NAV_NONE, SCOUT_NAV_MENU, SCOUT_NAV_SCAN, SCOUT_NAV_SETTINGS,
       SCOUT_NAV_CALIBRATE, SCOUT_NAV_LEFT, SCOUT_NAV_RIGHT, SCOUT_NAV_LED_TEST,
       SCOUT_NAV_BENCH, SCOUT_NAV_ORIENTATION, SCOUT_NAV_WALLPAPER, SCOUT_NAV_WALLPAPER_MODE,
       SCOUT_NAV_PREVIOUS, SCOUT_NAV_CHANNEL_CENTER, SCOUT_NAV_AUTO_RESCAN, SCOUT_NAV_SPECTRUM,
       SCOUT_NAV_SCAN_DISPLAY, SCOUT_NAV_CONTROL, SCOUT_NAV_REMOTE_ID, SCOUT_NAV_SIGNAL_LOG,
       SCOUT_NAV_HOME_ANALOG, SCOUT_NAV_START_PAGE, SCOUT_NAV_HOME_DIGITAL, SCOUT_NAV_SIGNAL_CAL, SCOUT_NAV_SIGNALS,
       SCOUT_NAV_LIVE_VIDEO, SCOUT_NAV_SIGNAL_DETAIL };
#if 0 /* Navigation uses the shared responsive C layout; Rust DSP remains enabled. */
extern int rust_scout_navigation(unsigned,int,int,bool);
#define scout_navigation rust_scout_navigation
#else
static int scout_navigation(unsigned page,int x,int y,bool landscape) {
    const int w = landscape ? CYD_H : CYD_W, h = landscape ? CYD_W : CYD_H;
    if(x<0 || y<0 || x>=w || y>=h)return SCOUT_NAV_NONE;
    bool card = x>=16 && x<w-16;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    /* One main screen (Home and live video): Signals / Logs / Settings under the video window. */
    if(page==SCOUT_MENU || page==SCOUT_SCAN_PAGE) {
        if(y>=h-36) return x<w/3+2?SCOUT_NAV_SIGNALS:x<2*w/3-2?SCOUT_NAV_SIGNAL_LOG:SCOUT_NAV_SETTINGS;
        const int bars_y=page==SCOUT_MENU?SCOUT_WATCH_HOME_BARS_Y:SCOUT_WATCH_BARS_Y;
        if(x>=w/2-40 && x<w/2+40 && y>=bars_y-2 && y<bars_y+20)return SCOUT_NAV_SIGNAL_DETAIL;
        if(page==SCOUT_SCAN_PAGE && y>=SCOUT_SPEC_Y && y<SCOUT_SPEC_Y+SCOUT_WATCH_PLOT_H)return SCOUT_NAV_SCAN_DISPLAY;
        if(page==SCOUT_MENU) {
            if(y>=SCOUT_VIDEO_Y && y<SCOUT_VIDEO_Y+SCOUT_VIDEO_H)return SCOUT_NAV_LIVE_VIDEO;
            return y>=SCOUT_SPEC_Y && y<SCOUT_SPEC_Y+SCOUT_WATCH_PLOT_H?SCOUT_NAV_SPECTRUM:SCOUT_NAV_NONE;
        }
        if(y>=6 && y<34 && x>=66 && x<w-70)return SCOUT_NAV_CHANNEL_CENTER;   /* the frequency: tune by hand */
    }
#endif
    if(page==SCOUT_MENU) {
        if(x<8 || x>=w-8)return SCOUT_NAV_NONE;
        const int button_h=h<150?16:32, menu_y=h-button_h*2-12;
        if(y>=menu_y && y<menu_y+button_h)return SCOUT_NAV_SIGNALS;
        if(y>=menu_y+button_h+4 && y<menu_y+button_h*2+4)
            return x<w/2?SCOUT_NAV_SIGNAL_LOG:SCOUT_NAV_SETTINGS;
        /* The slot above the Signals button is reserved on every Home so Live Video appearing moves nothing; the
         * action handler sends a tap on the empty slot to the Spectrum like the rest of this area. */
        if(SCOUT_LIVE_ROOM(button_h,menu_y) && y>=menu_y-SCOUT_LIVE_SLOT_H+2 && y<menu_y-SCOUT_LIVE_SLOT_H+2+SCOUT_LIVE_BTN_H &&
           x>=(w-SCOUT_LIVE_W(w))/2 && x<(w+SCOUT_LIVE_W(w))/2)return SCOUT_NAV_LIVE_VIDEO;
        if(y>=44 && y<menu_y)return SCOUT_NAV_SPECTRUM;
    } else {
        if(x>=8 && x<66 && y>=6 && y<34)return SCOUT_NAV_MENU;
        if(page==SCOUT_SCAN_PAGE && x>=SCOUT_SPEC_X && x<w-SCOUT_SPEC_X &&
           y>=SCOUT_SPEC_Y && y<SCOUT_SPEC_Y+SCOUT_SPEC_H)return SCOUT_NAV_SCAN_DISPLAY;
        if(page==SCOUT_SETTINGS && card) {
            if(y>=SCOUT_START_PAGE_Y(landscape) && y<SCOUT_START_PAGE_Y(landscape)+SCOUT_SETTING_H &&
               (!landscape || x>=w/2+6)) return SCOUT_NAV_START_PAGE;
            if(y>=SCOUT_RESCAN_Y && y<SCOUT_RESCAN_Y+SCOUT_SETTING_H &&
               (!landscape || x<w/2-6)) return SCOUT_NAV_AUTO_RESCAN;
            if(y>=SCOUT_ORIENTATION_Y && y<SCOUT_ORIENTATION_Y+SCOUT_SETTING_H)return SCOUT_NAV_ORIENTATION;
            if(y>=SCOUT_SIGNAL_CAL_Y && y<SCOUT_SIGNAL_CAL_Y+SCOUT_SETTING_H)return SCOUT_NAV_SIGNAL_CAL;
            if(y>=SCOUT_WALLPAPER_Y && y<SCOUT_WALLPAPER_Y+SCOUT_SETTING_H) {
                if(x<w/2-6)return SCOUT_NAV_WALLPAPER_MODE;
                if(x>=w/2+6)return SCOUT_NAV_WALLPAPER;
            }
            if(y>=SCOUT_CALIBRATE_Y && y<SCOUT_CALIBRATE_Y+SCOUT_SETTING_H) {
                if(!landscape || x<w/2-6)return SCOUT_NAV_CALIBRATE;
                if(x>=w/2+6)return SCOUT_NAV_LED_TEST;
            }
            if(!landscape && y>=SCOUT_TEST_LED_PORTRAIT_Y &&
               y<SCOUT_TEST_LED_PORTRAIT_Y+SCOUT_SETTING_H)return SCOUT_NAV_LED_TEST;
        }
        if((page==SCOUT_SCAN_PAGE || page==SCOUT_BENCH || page==SCOUT_SPECTRUM || page==SCOUT_SIGNAL_LOG) && y>=h-36 && y<h-4) {
            if(x>=12 && x<w/2-6)return SCOUT_NAV_LEFT;
            if(x>=w/2+6 && x<w-12) {
                if (page == SCOUT_SCAN_PAGE) {
                    int arrow = SCOUT_ARROW_W(landscape);
                    if (x < w/2+6+arrow) return SCOUT_NAV_PREVIOUS;
                    if (x < w-12-arrow) return SCOUT_NAV_CHANNEL_CENTER;
                }
                return SCOUT_NAV_RIGHT;
            }
        }
    }
    return SCOUT_NAV_NONE;
}

#endif

/* Signal Log drag: the first entry shown after moving travel rows (up = later entries). At either end,
 * or with everything on one screen, it stays put and the caller turns the swipe into a page change, so
 * the page cycle never dead-ends here. */
static inline int scout_log_scroll(int first, int count, int rows, int travel, int up) {
    int next = first + (up ? travel : -travel);
    if (next > count - rows) next = count - rows;
    if (next < 0) next = 0;
    return next;
}

/* Signal Log list hit test under scroll: the entry whose 32-px card is under y when the first card shown is entry
 * `first`, `visible` cards fit, and the list holds `count` entries; -1 between cards, outside the list, or past the end. */
static inline int scout_log_row_at(int y, int list_top, int row_h, int visible, int first, int count) {
    if (y < list_top || row_h <= 0) return -1;
    const int row = (y - list_top) / row_h, index = first + row;
    return row < visible && index >= 0 && index < count && (y - list_top) % row_h < 32 ? index : -1;
}
