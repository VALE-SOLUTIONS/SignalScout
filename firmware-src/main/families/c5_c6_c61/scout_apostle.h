/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "cyd_apostle.h"

#define APOSTLE_AMBER CYD_RGB(255,184,46)
#define APOSTLE_GREEN CYD_RGB(116,222,145)
#define APOSTLE_CYAN CYD_RGB(111,204,196)
#define APOSTLE_DIM CYD_RGB(197,143,67)
#define APOSTLE_RED CYD_RGB(255,73,62)
#define APOSTLE_NOTICE_US 12000000LL

static const char *const apostle_categories[] = {"", "ANALOG VIDEO", "DIGITAL VIDEO", "CONTROL LINK", "REMOTE ID"};
static const char *const apostle_categories_short[] = {"", "ANALOG", "DIGITAL", "CONTROL", "RID"};
static const unsigned apostle_settings_pages[] = {SCOUT_DISPLAY, SCOUT_ALERTS, SCOUT_SIGNAL_SETTINGS, SCOUT_SIGNAL_CAL, SCOUT_CLOCK};
static unsigned apostle_rid_focus;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
static uint8_t scout_auto_detail;   /* Off unless explicitly enabled. */
#else
static unsigned apostle_settings_focus, apostle_notice_focus, apostle_selected;
static bool apostle_fault_ack, apostle_notice_open;
static SCOUT_ALERT_RAM int64_t apostle_ack[CYD_SIGNAL_REMOTE_ID + 1];
#endif
static scout_channel_t apostle_analog_sample;
static SCOUT_ALERT_RAM uint16_t apostle_notice_mhz[CYD_SIGNAL_REMOTE_ID + 1];

#if !CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
static unsigned apostle_notices(int64_t now, unsigned kinds[CYD_SIGNAL_REMOTE_ID]) {
    unsigned count = 0;
    for (unsigned kind = CYD_SIGNAL_ANALOG; kind <= CYD_SIGNAL_REMOTE_ID; ++kind) {
        const int64_t hit = scout_hits_at[kind];
        if (!hit || now - hit >= APOSTLE_NOTICE_US) continue;
        if (apostle_ack[kind] && hit - apostle_ack[kind] < APOSTLE_NOTICE_US) {
            apostle_ack[kind] = hit;
            continue;
        }
        unsigned pos = count++;
        while (pos && scout_hits_at[kinds[pos - 1]] < hit) {
            kinds[pos] = kinds[pos - 1];
            --pos;
        }
        kinds[pos] = kind;
    }
    return count;
}

#endif
static void apostle_notice_value(unsigned kind, char *value, size_t size) {
    const unsigned mhz = apostle_notice_mhz[kind];
    if (mhz) snprintf(value, size, "%u MHz", mhz);
    else snprintf(value, size, "%s", kind == CYD_SIGNAL_REMOTE_ID ? "ID RECEIVED" : "OBSERVED");
}

#if !CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
static void apostle_event(unsigned kind) {
    char frequency[12] = "--", channel[24] = "", confidence[24] = "";
    const unsigned mhz = apostle_notice_mhz[kind];
    if (mhz) snprintf(frequency, sizeof(frequency), "%u", mhz);
    if (kind == CYD_SIGNAL_ANALOG && mhz) {
        snprintf(channel, sizeof(channel), "CHANNEL: %s", apostle_analog_sample.name);
        snprintf(confidence, sizeof(confidence), "CONFIDENCE: LIKELY");
    }
    const char *description = kind <= CYD_SIGNAL_DIGITAL ? "VIDEO TRANSMISSION" :
                              kind == CYD_SIGNAL_CONTROL ? "CONTROL TRANSMISSION" : "REMOTE ID RECEIVED";
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    {
        char banner[24];
        snprintf(banner, sizeof(banner), "EVENT / %s", apostle_categories_short[kind]);
        const int X = WATCH_CONTENT_X, W = WATCH_CONTENT_W, Y = WATCH_CONTENT_Y, B = WATCH_CONTENT_B;
        const int hero_h = 104;
        const bool frame = cyd_frame_begin();
        cyd_watch_chrome(banner, APOSTLE_AMBER, "HOLD: ACKNOWLEDGE");
        cyd_watch_box(X, Y, W, hero_h, WATCH_LANE_BG, WATCH_STROKE);
        cyd_label(X + (W - cyd_label_width(apostle_categories[kind], CYD_FONT_TITLE)) / 2, Y + 4,
                  apostle_categories[kind], APOSTLE_AMBER, WATCH_LANE_BG, CYD_FONT_TITLE);
        cyd_label(X + (W - cyd_label_width(description, CYD_FONT_SMALL)) / 2, Y + 29,
                  description, APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        cyd_label(X + (W - cyd_label_width(frequency, CYD_FONT_NUMBER)) / 2, Y + 50,
                  frequency, APOSTLE_AMBER, WATCH_LANE_BG, CYD_FONT_NUMBER);
        const int dy = Y + hero_h + WATCH_HOME_GAP;
        cyd_watch_box(X, dy, W, B - dy, WATCH_LANE_BG, WATCH_STROKE);
        cyd_label(X + 8, dy + 3, kind == CYD_SIGNAL_REMOTE_ID ? "FREQUENCY UNAVAILABLE" : "FREQUENCY / MHz",
                  APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        if (channel[0]) cyd_label(X + 8, dy + 18, channel, APOSTLE_AMBER, WATCH_LANE_BG, CYD_FONT_SMALL);
        if (confidence[0]) cyd_label(X + 8, dy + 32, confidence, APOSTLE_AMBER, WATCH_LANE_BG, CYD_FONT_SMALL);
        if (frame) cyd_frame_end(0, 0);
        return;
    }
#endif
    const apostle_label_t label[] = {
        {86,124,apostle_categories_short[kind],APOSTLE_AMBER,APOSTLE_27_BOLD,APOSTLE_CENTER},
        {86,141,description,APOSTLE_DIM,APOSTLE_10,APOSTLE_CENTER},
        {86,189,frequency,APOSTLE_AMBER,APOSTLE_34_BOLD,APOSTLE_CENTER},
        {86,201,kind == CYD_SIGNAL_REMOTE_ID ? "FREQUENCY UNAVAILABLE" : "FREQUENCY / MHz",
         APOSTLE_DIM,APOSTLE_9,APOSTLE_CENTER},
        {17,223,channel,APOSTLE_AMBER,APOSTLE_9,APOSTLE_LEFT},
        {17,235,confidence,APOSTLE_AMBER,APOSTLE_9,APOSTLE_LEFT},
    };
    cyd_apostle_draw(APOSTLE_EVENT, 0, label, sizeof(label) / sizeof(label[0]));
}

static void apostle_notice_list(const unsigned *kinds, unsigned count) {
    const unsigned first = (apostle_notice_focus / 2) * 2;
    char numeral[8], heading[24], value[2][24];
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    {
        snprintf(heading, sizeof(heading), "%02u EVENT NOTICES", count);
        const int X = WATCH_CONTENT_X, W = WATCH_CONTENT_W, Y = WATCH_CONTENT_Y, B = WATCH_CONTENT_B;
        const int box_h = (B - Y - WATCH_HOME_GAP) / 2;
        const bool frame = cyd_frame_begin();
        cyd_watch_chrome(heading, APOSTLE_AMBER, "TAP: NEXT    HOLD: OPEN");
        for (unsigned i = 0; i < 2 && first + i < count; ++i) {
            const unsigned kind = kinds[first + i];
            const bool focused = first + i == apostle_notice_focus;
            const uint16_t ink = focused ? APOSTLE_AMBER : APOSTLE_CYAN;
            const int y = Y + (int)i * (box_h + WATCH_HOME_GAP);
            apostle_notice_value(kind, value[i], sizeof(value[i]));
            cyd_watch_box(X, y, W, box_h, WATCH_LANE_BG, focused ? APOSTLE_GREEN : WATCH_STROKE);
            if (focused) cyd_fill(X + 3, y + 8, 3, box_h - 16, APOSTLE_GREEN);
            cyd_label(X + 12, y + 8, apostle_categories[kind], ink, WATCH_LANE_BG, CYD_FONT_UI);
            cyd_label(X + 12, y + 34, value[i], ink, WATCH_LANE_BG, CYD_FONT_TITLE);
        }
        if (count > 2) {
            snprintf(numeral, sizeof(numeral), "%u/%u", (first / 2 + 1) % 100u, ((count + 1) / 2) % 100u);
            cyd_label(X + W - 8 - cyd_label_width(numeral, CYD_FONT_SMALL), Y + 8, numeral,
                      APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        }
        if (frame) cyd_frame_end(0, 0);
        return;
    }
#endif
    snprintf(numeral, sizeof(numeral), "%02u", count);
    snprintf(heading, sizeof(heading), "%02u EVENT NOTICES", count);
    apostle_label_t labels[6] = {
        {86,43,heading,APOSTLE_AMBER,APOSTLE_9_BOLD,APOSTLE_CENTER},
        {15,83,numeral,APOSTLE_AMBER,APOSTLE_25_BOLD,APOSTLE_LEFT},
    };
    unsigned used = 2;
    for (unsigned i = 0; i < 2 && first + i < count; ++i) {
        const unsigned kind = kinds[first + i];
        const uint16_t ink = i ? APOSTLE_CYAN : APOSTLE_AMBER;
        const int line = 119 + 63 * i;
        apostle_notice_value(kind, value[i], sizeof(value[i]));
        labels[used++] = (apostle_label_t){17,line,apostle_categories[kind],ink,APOSTLE_11_BOLD,APOSTLE_LEFT};
        labels[used++] = (apostle_label_t){17,line+19,value[i],ink,APOSTLE_12,APOSTLE_LEFT};
    }
    const bool frame = cyd_frame_begin();
    cyd_apostle_draw(APOSTLE_NOTICES, 0, labels, used);
    cyd_fill(11, 106 + 63 * (apostle_notice_focus % 2), 2, 37, APOSTLE_GREEN);
    if (first + 1 == count) cyd_fill(6, 160, 160, 57, CYD_RGB(7,11,9));
    if (frame) cyd_frame_end(0, 0);
}

#endif
static void apostle_monitor(int64_t now) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    static const char *const phases[] = {"SCAN / VIDEO", "SCAN / VIDEO", "SCAN / CONTROL",
                                        "LISTEN / REMOTE ID", "RECEIVER RESTING"};
    static int64_t last_hit;
    static uint8_t last_kind;
    const unsigned live = scout_warning.kind;
    const bool warn = scout_warning.at && live >= CYD_SIGNAL_ANALOG && live <= CYD_SIGNAL_REMOTE_ID;
    const bool fresh = warn && (live != last_kind || scout_warning.at != last_hit);
    if (warn) { last_kind = (uint8_t)live; last_hit = scout_warning.at; }
    if (fresh && scout_auto_detail) {
        if (live <= CYD_SIGNAL_DIGITAL) scout_open_video_result(live == CYD_SIGNAL_DIGITAL);
        else scout_navigation_action(live == CYD_SIGNAL_CONTROL ? SCOUT_NAV_CONTROL : SCOUT_NAV_REMOTE_ID);
        return;
    }
    char values[WATCH_HOME_LANE_COUNT][32] = {{0}}, ages[WATCH_HOME_LANE_COUNT][12] = {{0}};
    const char *value[WATCH_HOME_LANE_COUNT] = {values[0], values[1], values[2]};
    const char *age[WATCH_HOME_LANE_COUNT] = {ages[0], ages[1], ages[2]};
    const unsigned video = scout_hits_at[CYD_SIGNAL_DIGITAL] > scout_hits_at[CYD_SIGNAL_ANALOG]
                           ? CYD_SIGNAL_DIGITAL : CYD_SIGNAL_ANALOG;
    const unsigned kinds[] = {video, CYD_SIGNAL_CONTROL, CYD_SIGNAL_REMOTE_ID};
    for (unsigned i = 0; i < WATCH_HOME_LANE_COUNT; ++i) {
        const unsigned kind = kinds[i];
        const int64_t at = scout_hits_at[kind];
        if (!at || now < at || now - at >= 120000000LL) continue;
        if (!i) snprintf(values[i], sizeof(values[i]), "%s / %u MHz", kind == CYD_SIGNAL_ANALOG ? "Analog" : "Digital", apostle_notice_mhz[kind]);
        else apostle_notice_value(kind, values[i], sizeof(values[i]));
        snprintf(ages[i], sizeof(ages[i]), "%us", (unsigned)((now - at) / 1000000));
    }
    const bool degraded = scout.errors >= 3;
    char warning[48];
    if (warn) snprintf(warning, sizeof(warning), "RF HIT / %s", apostle_categories[live]);
    cyd_apostle_home(warn ? warning : degraded ? "RECEIVER DEGRADED" : now < scout_zero.until ? "SIGNAL BASELINE" : phases[scout.all.phase],
                    warn ? APOSTLE_AMBER : degraded ? APOSTLE_RED : APOSTLE_GREEN,
                    "HOLD: SETTINGS", value, age, warn ? 1u << (live <= CYD_SIGNAL_DIGITAL ? 0 : live == CYD_SIGNAL_CONTROL ? 1 : 2) : 0);
#else
    static const char *const phases[] = {"SCAN / ANALOG", "SCAN / DIGITAL", "SCAN / CONTROL",
                                        "LISTEN / REMOTE ID", "RECEIVER RESTING"};
    unsigned kinds[CYD_SIGNAL_REMOTE_ID], pending = 0;
    const unsigned count = apostle_notices(now, kinds);
    if (apostle_notice_focus >= count) apostle_notice_focus = 0;
    if (!count) {
        apostle_selected = 0;
        apostle_notice_open = false;
    }
    const bool degraded = scout.errors >= 3;
    if (!degraded) apostle_fault_ack = false;
    if (degraded && !apostle_fault_ack) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        const int X = WATCH_CONTENT_X, W = WATCH_CONTENT_W, Y = WATCH_CONTENT_Y, B = WATCH_CONTENT_B;
        char errors[32];
        snprintf(errors, sizeof(errors), "CAPTURE ERRORS: %u", (unsigned)scout.errors);
        const bool frame = cyd_frame_begin();
        cyd_watch_chrome("RECEIVER DEGRADED", APOSTLE_RED, "HOLD: ACKNOWLEDGE");
        cyd_watch_box(X, Y, W, B - Y, WATCH_LANE_BG, APOSTLE_RED);
        cyd_label(X + (W - cyd_label_width("RECEIVER FAULT", CYD_FONT_TITLE)) / 2, Y + 8,
                  "RECEIVER FAULT", APOSTLE_RED, WATCH_LANE_BG, CYD_FONT_TITLE);
        int ty = cyd_watch_wrap(X + 10, Y + 42, W - 20,
                                "Capture errors detected. Detection may be incomplete until the receiver recovers.",
                                APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL, 16, 4) + 6;
        cyd_label(X + 10, ty, errors, APOSTLE_AMBER, WATCH_LANE_BG, CYD_FONT_SMALL);
        cyd_label(X + 10, ty + 18, "STORAGE / UNCHECKED", APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        if (frame) cyd_frame_end(0, 0);
#else
        const apostle_label_t label = {15,233,"STORAGE / UNCHECKED",APOSTLE_DIM,APOSTLE_9,APOSTLE_LEFT};
        cyd_apostle_draw(APOSTLE_FAULT, 0, &label, 1);
#endif
        return;
    }
    for (unsigned i = 0; i < count; ++i) pending |= 1u << (kinds[i] - 1);
    /* Rising-edge unacked hits open the notice overlay so hold can stay Settings. */
    {
        static unsigned apostle_prev_pending;
        if ((pending & ~apostle_prev_pending) && !apostle_selected) apostle_notice_open = true;
        apostle_prev_pending = pending;
    }
    if (count && apostle_notice_open) {
        if (apostle_selected) {
            bool present = false;
            for (unsigned i = 0; i < count; ++i) present |= kinds[i] == apostle_selected;
            if (!present) apostle_selected = 0;
        }
        if (apostle_selected) apostle_event(apostle_selected);
        else apostle_notice_list(kinds, count);
        return;
    }
    char values[4][24] = {{0}}, ages[4][12] = {{0}};
    const char *value[4], *age[4];
    for (unsigned i = 0; i < 4; ++i) {
        const int64_t hit = scout_hits_at[i + 1];
        if (hit && now >= hit && now - hit < 120000000LL) {
            if (i == 0 && apostle_notice_mhz[CYD_SIGNAL_ANALOG])
                snprintf(values[i], sizeof(values[i]), "%s / %u MHz", apostle_analog_sample.name,
                         apostle_notice_mhz[CYD_SIGNAL_ANALOG]);
            else apostle_notice_value(i + 1, values[i], sizeof(values[i]));
            snprintf(ages[i], sizeof(ages[i]), "%us", (unsigned)((now - hit) / 1000000));
        }
        value[i] = values[i];
        age[i] = ages[i];
    }
    const char *status = degraded ? "RECEIVER DEGRADED" :
                         now < scout_zero.until ? "SIGNAL BASELINE" : phases[scout.all.phase];
    cyd_apostle_home(status, degraded ? APOSTLE_RED : APOSTLE_GREEN,
                    "HOLD: SETTINGS",
                    value, age, pending);
#endif
}

#if !CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
static bool apostle_monitor_action(bool next, bool back) {
    unsigned kinds[CYD_SIGNAL_REMOTE_ID];
    const unsigned count = apostle_notices(esp_timer_get_time(), kinds);
    const unsigned focus = apostle_notice_focus < count ? apostle_notice_focus : 0;
    if (back) {
        if (apostle_selected) apostle_selected = 0;
        else apostle_notice_open = false;
    } else if (!next && scout.errors >= 3 && !apostle_fault_ack) {
        apostle_fault_ack = true;
    } else if (count && apostle_notice_open) {
        if (next && !apostle_selected) apostle_notice_focus = (focus + 1) % count;
        else if (next) return false;
        else if (!apostle_selected) apostle_selected = kinds[focus];
        else {
            apostle_ack[apostle_selected] = scout_hits_at[apostle_selected];
            apostle_selected = 0;
            scout_warning_ack();
        }
    } else if (next) return false;
    else {
        /* Hold from a quiet home opens Settings. Notice review is entered when a
         * new unacked hit auto-opens the overlay (see apostle_monitor). */
        apostle_settings_focus = 0;
        scout_open_page(SCOUT_SETTINGS);
    }
    scout.dirty = true;
    return true;
}

#endif
static unsigned apostle_rid_records(int64_t now, const scout_rid_entry_t *records[SCOUT_RID_CAPACITY]) {
    unsigned count = 0;
    for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; ++i) {
        const scout_rid_entry_t *entry = &scout_rid->aircraft[i];
        if (scout_rid_fresh(entry, now) && scout_rid_wanted(entry, now)) records[count++] = entry;
    }
    return count;
}

static void apostle_rid(int64_t now) {
    const scout_rid_entry_t *records[SCOUT_RID_CAPACITY];
    const unsigned count = apostle_rid_records(now, records);
    const scout_rid_report_t *record = count ? &records[apostle_rid_focus % count]->packet.report : NULL;
    const char *basic = record && record->id[0] ? record->id : "UNAVAILABLE";
    const char *operator_id = record && record->operator_id[0] ? record->operator_id : "UNAVAILABLE";
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    {
        const int X = WATCH_CONTENT_X, W = WATCH_CONTENT_W, Y = WATCH_CONTENT_Y, B = WATCH_CONTENT_B;
        const int hero_h = 46, pitch = (B - Y - hero_h) / 3, row_h = pitch - WATCH_HOME_GAP;
        char sub[40];
        if (count) snprintf(sub, sizeof(sub), "AIRCRAFT %u OF %u", apostle_rid_focus % count + 1, count);
        else snprintf(sub, sizeof(sub), "NO BROADCAST HEARD");
        const char *names[3] = {"BASIC ID", "LOCATION", "OPERATOR"};
        const char *vals[3] = {basic, record ? "DECODED" : "NOT RECEIVED", operator_id};
        const bool frame = cyd_frame_begin();
        cyd_watch_chrome("REMOTE ID", WATCH_AMBER, count ? "NEXT                   DETAILS" : "Waiting for broadcast");
        cyd_watch_back();
        cyd_watch_box(X, Y, W, hero_h - WATCH_HOME_GAP, WATCH_LANE_BG, WATCH_STROKE);
        {
            const char *state = record && record->id[0] ? "VALID" : "WAITING";
            cyd_label(X + 10, Y + (hero_h - WATCH_HOME_GAP - 23) / 2, state, APOSTLE_CYAN, WATCH_LANE_BG, CYD_FONT_TITLE);
            cyd_label(X + W - 10 - cyd_label_width(sub, CYD_FONT_SMALL), Y + (hero_h - WATCH_HOME_GAP - 15) / 2,
                      sub, APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        }
        for (int i = 0; i < 3; ++i) {
            const int y = Y + hero_h + i * pitch;
            cyd_watch_box(X, y, W, row_h, WATCH_LANE_BG, WATCH_STROKE);
            cyd_label(X + 8, y + 1, names[i], APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
            cyd_label(X + 8, y + 14, vals[i], APOSTLE_CYAN, WATCH_LANE_BG, CYD_FONT_UI);
        }
        if (frame) cyd_frame_end(0, 0);
        return;
    }
#endif
    const apostle_label_t labels[] = {
        {86,121,record && record->id[0] ? "VALID" : "WAITING",APOSTLE_CYAN,APOSTLE_25_BOLD,APOSTLE_CENTER},
        {159,179,basic,APOSTLE_CYAN,APOSTLE_10,APOSTLE_RIGHT},
        {159,207,record ? "DECODED" : "NOT RECEIVED",APOSTLE_CYAN,APOSTLE_10,APOSTLE_RIGHT},
        {159,235,operator_id,APOSTLE_CYAN,APOSTLE_10,APOSTLE_RIGHT},
    };
    cyd_apostle_draw(APOSTLE_RID, 0, labels, sizeof(labels) / sizeof(labels[0]));
}

static void apostle_spectrum(void) {
    const char *status = !scout.spectrum_valid ? "WAITING FOR SAMPLES" :
                         scout.spectrum_held ? "HELD / CAPTURE PAUSED" :
                         scout.spectrum_24 ? "LIVE / 2.4 GHz" : "LIVE / 5.8 GHz";
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    {
        const int X = WATCH_CONTENT_X, W = WATCH_CONTENT_W, Y = WATCH_CONTENT_Y, B = WATCH_CONTENT_B;
        const int plot_h = 98, wf_y = Y + plot_h + WATCH_HOME_GAP, wf_h = B - wf_y;
        const int px = X + 3, pw = W - 6, py = Y + 3, ph = plot_h - 6 - 15;   /* 15 px for the band scale */
        const bool frame = cyd_frame_begin();
        cyd_watch_chrome(status, APOSTLE_AMBER, "TAP: 2.4 / 5.8 GHZ");
        cyd_watch_box(X, Y, W, plot_h, WATCH_LANE_BG, WATCH_STROKE);
        for (int g = 1; g < 4; ++g) cyd_hline(px, py + ph * g / 4, pw, CYD_RGB(28,44,34));
        if (scout.spectrum_valid) {
            int previous = -1;
            for (int x = 0; x < pw; ++x) {
                const int bin = x * SCOUT_SPEC_W / pw, level = scout.spectrum_plot[bin];
                if (level == INT16_MIN) { previous = -1; continue; }
                int y = py + ph - 1 - (level - scout.floor_est) * ph / 5000;
                if (y < py) y = py;
                if (y > py + ph - 1) y = py + ph - 1;
                const int first = previous >= 0 && previous < y ? previous : y;
                const int last = previous > y ? previous : y;
                cyd_vline(px + x, first, last - first + 1, APOSTLE_AMBER);
                previous = y;
            }
        }
        {
            const char *lo = scout.spectrum_24 ? "2.40" : "5.36", *hi = scout.spectrum_24 ? "2.49" : "5.95";
            cyd_label(px + 2, py + ph + 1, lo, APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
            cyd_label(px + pw - 2 - cyd_label_width(hi, CYD_FONT_SMALL), py + ph + 1, hi, APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
            cyd_label(px + (pw - cyd_label_width("GHz", CYD_FONT_SMALL)) / 2, py + ph + 1, "GHz", APOSTLE_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        }
        cyd_watch_box(X, wf_y, W, wf_h, WATCH_LANE_BG, WATCH_STROKE);
        {
            const int cell = 4, cols = (W - 6) / cell, rows = (wf_h - 6) / cell;
            for (int y = 0; scout.waterfall && y < rows && (unsigned)y < scout.waterfall_count; ++y) {
                const unsigned slot = (scout.waterfall_head + SCOUT_WATERFALL_ROWS - 1 - (unsigned)y) % SCOUT_WATERFALL_ROWS;
                const uint8_t *row = scout.waterfall + slot * SCOUT_SPEC_W;
                for (int x = 0; x < cols; ++x) {
                    const unsigned v = row[x * SCOUT_SPEC_W / cols];
                    cyd_fill(X + 3 + x * cell, wf_y + 3 + y * cell, cell, cell, cyd_rgb(16 + v / 4, 34 + v / 2, 25 + v / 4));
                }
            }
        }
        if (frame) cyd_frame_end(0, 0);
        return;
    }
#endif
    const apostle_label_t labels[] = {{9,242,status,APOSTLE_DIM,APOSTLE_9,APOSTLE_LEFT}};
    const bool frame = cyd_frame_begin();
    cyd_apostle_draw(APOSTLE_SPECTRUM, 0, labels, sizeof(labels) / sizeof(labels[0]));
    if (scout.spectrum_valid) {
        int previous = -1;
        for (int x = 0; x < 154; ++x) {
            const int bin = x * SCOUT_SPEC_W / 154, level = scout.spectrum_plot[bin];
            if (level == INT16_MIN) { previous = -1; continue; }
            int y = 175 - (level - scout.floor_est) * 89 / 5000;
            if (y < 83) y = 83;
            if (y > 175) y = 175;
            const int first = previous >= 0 && previous < y ? previous : y;
            const int last = previous > y ? previous : y;
            cyd_vline(apostle_art_to_screen_x(8 + x), apostle_art_to_screen_y(first),
                      apostle_art_to_screen_y(last) - apostle_art_to_screen_y(first) + 1, APOSTLE_AMBER);
            previous = y;
        }
    }
    for (unsigned y = 0; scout.waterfall && y < 10 && y < scout.waterfall_count; ++y) {
        const unsigned slot = (scout.waterfall_head + SCOUT_WATERFALL_ROWS - 1 - y) % SCOUT_WATERFALL_ROWS;
        const uint8_t *row = scout.waterfall + slot * SCOUT_SPEC_W;
        for (unsigned x = 0; x < 30; ++x) {
            const unsigned v = row[x * SCOUT_SPEC_W / 30];
            cyd_fill(apostle_art_to_screen_x(8 + x * 5), apostle_art_to_screen_y(185 + y * 4),
                     apostle_art_to_screen_x(5) - apostle_art_to_screen_x(0),
                     apostle_art_to_screen_y(4) - apostle_art_to_screen_y(0),
                     cyd_rgb(16 + v / 4, 34 + v / 2, 25 + v / 4));
        }
    }
    if (frame) cyd_frame_end(0, 0);
}
