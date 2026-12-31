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
static unsigned apostle_settings_focus, apostle_notice_focus, apostle_rid_focus, apostle_selected;
static bool apostle_fault_ack, apostle_notice_open;
static int64_t apostle_ack[CYD_SIGNAL_REMOTE_ID + 1];
static scout_channel_t apostle_analog_sample;
static uint16_t apostle_notice_mhz[CYD_SIGNAL_REMOTE_ID + 1];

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

static void apostle_notice_value(unsigned kind, char *value, size_t size) {
    const unsigned mhz = apostle_notice_mhz[kind];
    if (mhz) snprintf(value, size, "%u MHz", mhz);
    else snprintf(value, size, "%s", kind == CYD_SIGNAL_REMOTE_ID ? "ID RECEIVED" : "OBSERVED");
}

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

static void apostle_monitor(int64_t now) {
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
        const apostle_label_t label = {15,233,"STORAGE / UNCHECKED",APOSTLE_DIM,APOSTLE_9,APOSTLE_LEFT};
        cyd_apostle_draw(APOSTLE_FAULT, 0, &label, 1);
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
}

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
            cyd_vline(APOSTLE_X0 + 8 + x, first - APOSTLE_Y0, last - first + 1, APOSTLE_AMBER);
            previous = y;
        }
    }
    for (unsigned y = 0; scout.waterfall && y < 10 && y < scout.waterfall_count; ++y) {
        const unsigned slot = (scout.waterfall_head + SCOUT_WATERFALL_ROWS - 1 - y) % SCOUT_WATERFALL_ROWS;
        const uint8_t *row = scout.waterfall + slot * SCOUT_SPEC_W;
        for (unsigned x = 0; x < 30; ++x) {
            const unsigned v = row[x * SCOUT_SPEC_W / 30];
            cyd_fill(APOSTLE_X0 + 8 + x * 5, 185 + y * 4 - APOSTLE_Y0, 5, 4, cyd_rgb(16 + v / 4, 34 + v / 2, 25 + v / 4));
        }
    }
    if (frame) cyd_frame_end(0, 0);
}
