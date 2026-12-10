/* SPDX-License-Identifier: GPL-3.0-or-later
 * Sets, saves and shows the real time. Nothing here uses a network: the time comes from the clock chip
 * (1.69), the web page over USB, or the Clock page. */
#pragma once
#include "cyd_c5.h"
#include "nvs.h"
#include "scout_signal_log.h"

#define SCOUT_CLOCK_SAVE_US (10 * 60 * 1000000LL)
static uint32_t scout_clock_last;   /* the latest time known before this boot: where the Clock page starts */

static uint32_t scout_clock_now(int64_t now) { return clock_at(&scout_clock, scout_clock.run, (uint32_t)(now / 1000000)); }

static void scout_clock_save(uint32_t utc, bool table) {
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READWRITE, &nvs) != ESP_OK) return;
    esp_err_t err = nvs_set_u32(nvs, "clock_last", utc);
    if (err == ESP_OK && table) {
        err = nvs_set_blob(nvs, "clock_runs", scout_clock.runs, sizeof(scout_clock.runs));
        if (err == ESP_OK) err = nvs_set_i16(nvs, "clock_zone", (int16_t)scout_clock.zone_minutes);
    }
    if (err == ESP_OK) (void)nvs_commit(nvs);
    nvs_close(nvs);
}

static void scout_clock_apply(uint32_t utc, int64_t now) {
    clock_set(&scout_clock, utc, (uint32_t)(now / 1000000));
    scout_clock_save(utc, true);
}
static void scout_clock_adjust(uint32_t utc, int64_t now) {
    uint8_t rtc[7];
    scout_clock_apply(utc, now);
    clock_to_rtc(utc, rtc);
    (void)cyd_rtc_write(rtc);
}

/* After the log is loaded: it numbers the boots. */
static void scout_clock_load(int64_t now) {
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        size_t size = sizeof(scout_clock.runs);
        int16_t zone = 0;
        if (nvs_get_blob(nvs, "clock_runs", scout_clock.runs, &size) != ESP_OK || size != sizeof(scout_clock.runs))
            memset(scout_clock.runs, 0, sizeof(scout_clock.runs));
        if (nvs_get_i16(nvs, "clock_zone", &zone) == ESP_OK) scout_clock.zone_minutes = zone;
        (void)nvs_get_u32(nvs, "clock_last", &scout_clock_last);
        nvs_close(nvs);
    }
    clock_boot(&scout_clock, scout_log.run);
    uint8_t rtc[7];
    const uint32_t utc = cyd_rtc_read(rtc) ? clock_from_rtc(rtc) : 0;
    if (utc) scout_clock_apply(utc, now);
}

static void scout_clock_step(int64_t now) {
    static int64_t save_at;
    const uint32_t utc = scout_clock_now(now);
    if (!utc || now < save_at) return;
    if (save_at) scout_clock_save(utc, false);
    save_at = now + SCOUT_CLOCK_SAVE_US;
}

/* The Clock page: each tap adds one to a part of the local time, without carrying into the next. */
enum { SCOUT_CLOCK_TIME, SCOUT_CLOCK_HOUR, SCOUT_CLOCK_MINUTE, SCOUT_CLOCK_DAY, SCOUT_CLOCK_MONTH, SCOUT_CLOCK_YEAR, SCOUT_CLOCK_ROWS };
static clock_date_t scout_clock_shown(int64_t now) {
    uint32_t utc = scout_clock_now(now);
    if (!utc) utc = clock_plausible(scout_clock_last) ? scout_clock_last : CLOCK_EARLIEST + 86400;
    return clock_date(clock_local(&scout_clock, utc));
}
static void scout_clock_bump(unsigned part, int64_t now) {
    clock_date_t d = scout_clock_shown(now);
    switch (part) {
    case SCOUT_CLOCK_HOUR: d.hour = (d.hour + 1) % 24; break;
    case SCOUT_CLOCK_MINUTE: d.minute = (d.minute + 1) % 60; d.second = 0; break;
    case SCOUT_CLOCK_DAY: d.day++; break;
    case SCOUT_CLOCK_MONTH: d.month = d.month % 12 + 1; break;
    case SCOUT_CLOCK_YEAR: d.year = d.year >= 2060 ? 2026 : d.year + 1; break;
    default: return;
    }
    const int length = clock_days(d.month == 12 ? d.year + 1 : d.year, d.month % 12 + 1, 1) - clock_days(d.year, d.month, 1);
    if (d.day > length) d.day = part == SCOUT_CLOCK_DAY ? 1 : length;
    const uint32_t utc = clock_seconds(&d) - (uint32_t)(scout_clock.zone_minutes * 60);
    if (clock_plausible(utc)) scout_clock_adjust(utc, now);
}