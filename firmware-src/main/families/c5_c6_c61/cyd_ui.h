/* SPDX-License-Identifier: GPL-3.0-or-later
 * SignalScout: standalone analog FPV scanner on the NM-CYD-C5.
 * Reuses ESPsoup's receive-only RF engine and RockBase display driver.
 */
#pragma once
#include <math.h>
#include "cyd_c5.h"
#include "nvs.h"
#include "cyd_wallpaper.h"
#include "scout_version.h"
#include "fpv_scan.h"
#include "scout_video.h"
#include "scout_spectrum.h"
#include "scout_sightings.h"
#include "scout_hunt.h"
#include "scout_digital.h"
#include "scout_link_timing.h"
#include "scout_drfsr.h"
#include "scout_navigation.h"
#define SCOUT_LOG_LIST_Y 76
#define SCOUT_LOG_LIST_ROWS(height) (((height) - SCOUT_LOG_LIST_Y - ((height) < 200 ? 4 : 52)) / SCOUT_LOG_ROW_H)
#include "scout_signal_log.h"
#include "scout_indicator.h"
#include "scout_remote_id.h"
#include "scout_rid_log.h"
#include "scout_rid_view.h"
#include "scout_log_storage.h"
#include "scout_signal_cal.h"
#include "scout_zero.h"
#include "scout_saver.h"
#include "soc/rtc.h"
#include "scout_battery.h"
#include "scout_clock.h"
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY || CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
#define SCOUT_APOSTLE_UI 1
#else
#define SCOUT_APOSTLE_UI 0
#endif
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
#include "cyd_apostle.h"   /* WATCH_* geometry for the native watch chrome */
#endif
#include "smartaudio.h"
#include "occupancy.h"
#include "composite/bench.h"

typedef struct { const char *name; unsigned mhz; } scout_channel_t;
static const scout_channel_t scout_channels[] = {
    {"R1",5658},{"R2",5695},{"R3",5732},{"R4",5769},{"R5",5806},{"R6",5843},{"R7",5880},{"R8",5917},
    {"A1",5865},{"A2",5845},{"A3",5825},{"A4",5805},{"A5",5785},{"A6",5765},{"A7",5745},{"A8",5725},
    {"B1",5733},{"B2",5752},{"B3",5771},{"B4",5790},{"B5",5809},{"B6",5828},{"B7",5847},{"B8",5866},
    {"E1",5705},{"E2",5685},{"E3",5665},{"E4",5645},{"E5",5885},{"E6",5905},{"E7",5925},{"E8",5945},
    {"F1",5740},{"F2",5760},{"F3",5780},{"F4",5800},{"F5",5820},{"F6",5840},{"F7",5860},{"F8",5880},
    {"L1",5362},{"L2",5399},{"L3",5436},{"L4",5473},{"L5",5510},{"L6",5547},{"L7",5584},{"L8",5621}
};
#define SCOUT_COUNT (sizeof(scout_channels) / sizeof(scout_channels[0]))
#define SCOUT_CHANNELS_PER_BAND 8
enum { SCOUT_CONTENDERS=3, SCOUT_COMPARE_ROUNDS=2, SCOUT_COMPARE_DWELL_US=45000 };
enum { SCOUT_COMPARE_VIDEO_US=12000, SCOUT_COMPARE_VIDEO_MIN=4, SCOUT_NEARBY_MHZ=6 };
enum { SCOUT_RECHECK_LQ=81, SCOUT_RECHECK_GAIN=12, SCOUT_RECHECK_MIN_CHECKS=6 };
#define SCOUT_RECHECK_BAD_US 600000LL
#define SCOUT_RECHECK_MAX_US 1200000LL
#define SCOUT_RECHECK_COOLDOWN_US 10000000LL
typedef struct {
    fpv_scan_t sync;
    int32_t strength, carrier_khz;   /* carrier_khz: measured offset from the channel, 0 until synced */
    unsigned channel, h_pairs, observations, valid_h, clean_lines, video_checks;
} scout_candidate_t;
#define SCOUT_SYNC_TIMEOUT_US 5000000LL
#define SCOUT_VIDEO_RECENT_US 250000LL
#define SCOUT_WATERFALL_ROWS 80
#define SCOUT_BAND_24_LOW 2400
#define SCOUT_BAND_24_HIGH 2490
typedef struct {
    int8_t dbfs;
    uint8_t quality, history;
    bool seen;
} scout_control_reading_t;

#define SCOUT_CONTROL_AGE_US 16000000LL
typedef struct {
    int64_t elrs_at, dji_at;
    uint16_t elrs_mhz, dji_mhz, dji_width_khz;
    uint8_t elrs_hops, elrs_sf, dji_matches, dji_timing, step, phase;
    unsigned passes, errors;
    scout_control_reading_t elrs, dji;
    scout_link_timing_t link;   /* A26: last named burst-timing link, valid while link_at != 0 */
    int64_t link_at;
    uint16_t link_mhz;
    uint8_t link_slice;
} scout_control_t;

enum { SCOUT_ALL_ANALOG, SCOUT_ALL_DIGITAL, SCOUT_ALL_CONTROL, SCOUT_ALL_RID, SCOUT_ALL_REST };
#define SCOUT_ALL_RID_US 4100000LL
#define SCOUT_ALL_ANALOG_AGE_US 16000000LL
typedef struct {
    unsigned phase, analog_channel;
    int analog_polarity;
    int64_t analog_at, rid_until;
    scout_rf_track_t digital;
} scout_all_t;

static const struct { unsigned page; uint8_t stored; const char *label; } scout_start_pages[] = {
    {SCOUT_MENU, 1, "Main Menu"}, {SCOUT_SCAN_PAGE, 0, "Video Scan"},
    {SCOUT_CONTROL, 3, "Control Links"}, {SCOUT_REMOTE_ID, 4, "Remote ID"},
    {SCOUT_SPECTRUM, 5, "Spectrum"}, {SCOUT_SIGNAL_LOG, 6, "Signal Log"}, {SCOUT_SETTINGS, 7, "Settings"},
};
#define SCOUT_START_PAGE_COUNT (sizeof(scout_start_pages) / sizeof(scout_start_pages[0]))

static struct {
    bool up, host, dirty, touching, boot_down, tuned, manual, auto_rescan;
    uint8_t lq_samples;
    uint16_t lq_history;
    unsigned page, log_page;
    uint8_t start_page;
    scout_all_t all;
    scout_signal_cal_t cal;
    bool spectrum_valid, video_live, video_pal, video_full;
    uint8_t video_full_state;
    int32_t floor_est;
    unsigned spectrum_step;
    bool spectrum_held, spectrum_24, scan_waterfall, scan_plot_dirty;
    uint8_t waterfall_head, waterfall_count;
    uint8_t *waterfall;
    scout_rf_track_t digital;
    scout_control_t control;
    int64_t spectrum_tick, spectrum_updated;
    int16_t spectrum_work[SCOUT_SPEC_W], spectrum_plot[SCOUT_SPEC_W];
    scout_peak_t spectrum_ever;   /* Spectrum page: the strongest bin since it opened */
    int16_t spectrum_pick;        /* Spectrum page: the peak picked with < >, -1 = the strongest now */
    unsigned channel, sweeps, skipped_mhz, errors, capture_errors, captures;
    uint16_t manual_mhz, tuner_mhz;
    uint8_t tuner_channel;
    bool tuner_open, tuner_direct;
    bool log_clear_confirm;
    int log_selection;
    int log_detail_scroll;   /* timeline scroll in signal details */
    scout_log_row_t log_rows[SCOUT_LOG_INTERVAL_CAP];
    unsigned log_row_count;
    char log_status[40];
    int64_t rid_log_seen[3];
    scout_candidate_t candidates[SCOUT_CONTENDERS + 1];
    unsigned candidate_count, compare_index, compare_round, last_compared;
    bool comparing, rechecking;
    unsigned recheck_channel;
    int64_t recheck_bad_at, recheck_after;
    int64_t compare_start, compare_until, compare_next_video, compare_us, lock_us;
    int64_t last_draw, sweep_start, sweep_us, sweep_label_at, next_check, hold_started;
    int16_t *bins;
    int32_t carrier_khz;   /* the last synced capture's carrier offset from the tuned frequency */
    fpv_scan_t scan;
} scout;
/* The menu was just opened: its first draw must clear the whole screen. Later sweep
 * updates rewrite each row once instead, so panels without a frame buffer don't flash. */
static bool scout_menu_stale = true;
static uint32_t scout_occupancy_digital_pass;
/* Indicator: Settings LED / Sound (NVS "cyd" led, sound), and the analog rate the scan page measures. */
#ifndef CONFIG_CYD_C5_SOUND_DEFAULT
#define CONFIG_CYD_C5_SOUND_DEFAULT 0   /* Kconfig leaves a disabled bool undefined */
#endif
static bool scout_led_on = true, scout_sound_on = CONFIG_CYD_C5_SOUND_DEFAULT;
/* Settings > Opacity: how solid buttons and cards are over the wallpaper (NVS "opacity"). */
static uint8_t scout_opacity;
static const uint8_t scout_opacity_percent[] = {100, 85, 70, 55, 40};
#define SCOUT_OPACITY_COUNT (sizeof(scout_opacity_percent) / sizeof(scout_opacity_percent[0]))
static unsigned scout_led_analog_hz;
static SCOUT_ALERT_RAM int64_t scout_digital_hit_at, scout_hits_at[CYD_SIGNAL_REMOTE_ID + 1];
static SCOUT_ALERT_RAM uint32_t scout_hit_count[CYD_SIGNAL_REMOTE_ID + 1];
static SCOUT_ALERT_RAM uint32_t scout_digital_probes, scout_digital_timing_hits, scout_digital_unstable;
static uint16_t scout_digital_hit_mhz;
static uint8_t scout_digital_hit_kind;
/* Warning memory is deliberately separate from the live receive indicators. RAM only. */
static SCOUT_ALERT_RAM struct { char label[44]; unsigned kind; int64_t at; } scout_warning;
static void scout_warning_ack(void);
static void scout_warning_text(char *out, size_t size, int64_t now) {
    if (!scout_warning.at) { out[0] = 0; return; }
    const unsigned age = now > scout_warning.at ? (unsigned)((now - scout_warning.at) / 1000000) : 0;
    const int available = cyd_width() - (scout.page == SCOUT_MENU ? 32 : CYD_PIN_TP_IRQ >= 0 ? 80 : 16);
    for (int length = 26; length >= 4; --length) {
        snprintf(out, size, "%.*s / last %u%s", length, scout_warning.label, age < 60 ? age : age / 60, age < 60 ? "s" : "m");
        if (cyd_label_width(out,CYD_FONT_SMALL) <= available) break;
    }
}

static scout_channel_t scout_current_channel(void) {
    if (scout.manual_mhz) return (scout_channel_t){"Custom", scout.manual_mhz};
    return scout_channels[scout.rechecking ? scout.recheck_channel : scout.channel];
}

static const char *const scout_wallpaper_modes[] = {"MAIN", "ALL", "OFF"};
static const char *const scout_cal_names[] = {
    "Signal Calibration", "Analog Video", "Digital Video", "Control Links", "Remote ID",
};

static unsigned scout_control_probability(const scout_control_reading_t *signal, unsigned passes) {
    unsigned count = passes < 8 ? passes : 8;
    uint8_t history = signal->history;
    if (signal->seen) {
        history = (history << 1) | 1;
        if (count < 8) count++;
    }
    unsigned matches = 0;
    for (; history; history &= history - 1) matches++;
    // Beta(1,1) prior keeps the first observation from displaying 100%.
    return (100 * (matches + 1) + (count + 2) / 2) / (count + 2);
}

static bool scout_wallpaper_visible(void) {
    const cyd_wallpaper_mode_t mode = cyd_wallpaper_mode();
    return (mode == CYD_WALLPAPER_ALL ||
           (mode == CYD_WALLPAPER_MAIN && scout.page == SCOUT_MENU && !scout.host)) &&
           cyd_wallpaper_active();
}

/* Peak near the tuned channel relative to the most recent band-sweep floor. */
static int32_t scout_level_at(unsigned mhz, int64_t now) {
    if (!scout.spectrum_valid || !scout.spectrum_updated ||
        now - scout.spectrum_updated > 5000000) return INT32_MIN;
    const int khz = (int)mhz * 1000;
    int16_t peak = INT16_MIN;
    for (int x = scout_frequency_x(khz - 3000); x <= scout_frequency_x(khz + 3000); x++)
        if (scout.spectrum_plot[x] > peak) peak = scout.spectrum_plot[x];
    return peak == INT16_MIN ? INT32_MIN : (int32_t)peak - scout.floor_est;
}
static int32_t scout_rssi(int64_t now) { return scout_level_at(scout_current_channel().mhz, now); }
/* SmartAudio: the measured analog frequency (channel + carrier offset) and its level in dB above the floor. */
static uint16_t scout_exact_mhz(unsigned channel_mhz, int32_t carrier_khz) {
    if (carrier_khz < -8000 || carrier_khz > 8000) carrier_khz = 0;   /* outside the 20 MHz capture: not a measurement */
    return (uint16_t)(((int32_t)channel_mhz * 1000 + carrier_khz + 500) / 1000);
}
static int scout_level_db(unsigned mhz, int64_t now) {
    const int32_t level = scout_level_at(mhz, now);
    return level == INT32_MIN ? 0 : level / 100;
}

static void scout_log_analog(int64_t now) {
    if (scout.page == SCOUT_SIGNAL_CAL) return;
    const int32_t strength = scout_rssi(now);
    scout_log_record(SCOUT_LOG_ANALOG, scout_current_channel().mhz,
                     strength == INT32_MIN ? SCOUT_LOG_NO_LEVEL : strength / 100, now);
}

static int scout_lq(void) {
    if (!scout.lq_samples) return -1;
    int good = 0;
    for (uint16_t bits = scout.lq_history; bits; bits &= bits - 1) good++;
    return (good * 100 + scout.lq_samples / 2) / scout.lq_samples;
}

static void scout_signal_labels(int64_t now, char rssi[12], char lq[8]) {
    const int32_t strength = scout_rssi(now);
    const int quality = scout_lq();
    if (strength == INT32_MIN) snprintf(rssi, 12, "--");
    else snprintf(rssi, 12, "%+ddB", (int)(strength / 100));
    if (quality < 0) snprintf(lq, 8, "--");
    else snprintf(lq, 8, "%d%%", quality);
}

static bool scout_single_scan_action(void) {
    return !scout.manual && scout.scan.mode != FPV_HIT && scout.scan.mode != FPV_LOCK;
}

static void scout_tune(void) {
    frequency_mhz = scout.manual_mhz ? scout.manual_mhz : scout_channels[scout.channel].mhz;
    c5_khz_offset = 0;
    rx_analog_filter = rx_bandwidth_dcap(20);
    rx_channel_mode = rx_bandwidth_phy_mode(20);
    rx_ready = false;
    prepare_rx();
    scout.tuned = true;
}

static int32_t scout_measure_signal(void) {
    /* Rank candidates using a consistent gain instead of comparing AGC output levels. */
    unsigned max_gain = gain_max();
    bool fixed_gain = gain_mode == GAIN_HARDWARE && max_gain != 0;
    if (fixed_gain) force_rx_gain(1, max_gain < 40 ? max_gain : 40, 0);
    uint32_t elapsed;
    const char *err = spec_compute(2, 256, 4, spec_bins, &elapsed);
    if (fixed_gain) gain_apply();
    return err ? INT32_MIN : scout_signal_score(spec_bins);
}

static void scout_clear_signal(void) {
    scout.carrier_khz = 0;
    scout_led_analog_hz = 0;
    scout_video_reset();
    scout.video_live = false;
    scout.next_check = 0;
    scout.tuned = false;
    scout.lq_history = scout.lq_samples = 0;
    scout.digital = (scout_rf_track_t){0};
    scout.comparing = false;
    scout.rechecking = false;
    scout.recheck_bad_at = scout.recheck_after = 0;
    scout.candidate_count = 0;
    scout.sweep_start = scout.sweep_label_at = 0;
    fpv_resume(&scout.scan);
    scout.dirty = true;
}

static void scout_start_auto(bool skip_current) {
    scout.skipped_mhz = skip_current ? scout_current_channel().mhz : 0;
    scout.manual = false;
    scout.manual_mhz = 0;
    scout.channel = 0;
    scout_clear_signal();
}

static void scout_start_recheck(int64_t now) {
    scout_led_analog_hz = 0;
    scout.rechecking = true;
    scout.recheck_channel = scout.channel;
    scout.channel = 0;
    scout.candidate_count = 0;
    scout.sweep_start = now;
    scout.recheck_bad_at = 0;
    scout.tuned = false;
    scout.dirty = true;
}

static bool scout_recheck_due(int64_t now) {
    if (scout.manual || !scout.auto_rescan || scout.scan.mode != FPV_LOCK ||
        scout.lq_samples < 16 || scout_lq() > SCOUT_RECHECK_LQ || !scout.scan.last_sync ||
        now - scout.scan.last_sync >= 1000000) {
        scout.recheck_bad_at = 0;
        return false;
    }
    if (!scout.recheck_bad_at) scout.recheck_bad_at = now;
    return now >= scout.recheck_after && now - scout.recheck_bad_at >= SCOUT_RECHECK_BAD_US;
}

static void scout_step_manual(bool previous) {
    if (scout.manual_mhz) {
        int nearest = SCOUT_BAND_HIGH - SCOUT_BAND_LOW + 1;
        for (unsigned i = 0; i < SCOUT_COUNT; i++) {
            int difference = (int)scout_channels[i].mhz - scout.manual_mhz;
            if (previous) difference = -difference;
            if (difference > 0 && difference < nearest) {
                nearest = difference;
                scout.channel = i;
            }
        }
        scout.manual_mhz = 0;
    } else {
        scout.channel = (scout.channel + (previous ? SCOUT_COUNT - 1 : 1)) % SCOUT_COUNT;
    }
    scout_clear_signal();
}

static bool scout_tuner_valid(void) {
    return !scout.tuner_direct ||
           (scout.tuner_mhz >= SCOUT_BAND_LOW && scout.tuner_mhz <= SCOUT_BAND_HIGH);
}

static void scout_tuner_apply(void) {
    if (!scout_tuner_valid()) return;
    if (scout.tuner_direct) {
        scout.manual_mhz = scout.tuner_mhz;
        // Keep the selected preset if two band/channel names share this frequency.
        if (scout_channels[scout.channel].mhz == scout.tuner_mhz) scout.manual_mhz = 0;
        for (unsigned i = 0; scout.manual_mhz && i < SCOUT_COUNT; i++) {
            if (scout_channels[i].mhz == scout.tuner_mhz) {
                scout.channel = i;
                scout.manual_mhz = 0;
            }
        }
    } else {
        scout.channel = scout.tuner_channel;
        scout.manual_mhz = 0;
    }
    scout.tuner_open = false;
    scout.dirty = true;
}

static void scout_confirmed(void) {
    scout.scan.mode = FPV_LOCK;
    scout.hold_started = esp_timer_get_time();
    scout_log_analog(scout.hold_started);
    scout_video_set_polarity(scout.scan.polarity);
    scout.dirty = true;
}

static void scout_button(int x) {
    bool held = scout.scan.mode == FPV_LOCK;
    if (x >= cyd_width() / 2) {
        if (held) scout_start_auto(true);
    } else if (scout.manual || held) {
        scout_start_auto(false);
    } else {
        scout.manual = true;
        scout.skipped_mhz = 0;
        scout_clear_signal();
    }
}

static void scout_cal_clear(void) {
    free(scout.cal.quiet_plot);
    scout.cal = (scout_signal_cal_t){0};
}

/* Scan page full-screen views. Tapping the live video gives full-screen video, always landscape (the
 * user's orientation returns afterwards and is never saved over). Double-tapping the sweep / waterfall
 * strip gives that plot full screen in the user's own orientation. A tap or a right-to-left swipe
 * returns to the overview. */
enum { SCOUT_FULL_NONE, SCOUT_FULL_VIDEO, SCOUT_FULL_WATERFALL, SCOUT_FULL_SWEEP };
static uint8_t scout_full_view;
static bool scout_full_landscape, scout_full_flipped;   /* the orientation to return to */
static void scout_full_set(unsigned view) {
    if (view == scout_full_view) return;
    if (scout_full_view == SCOUT_FULL_VIDEO) cyd_set_orientation_transient(scout_full_landscape, scout_full_flipped);
    if (view == SCOUT_FULL_VIDEO) {
        scout_full_landscape = cyd_landscape();
        scout_full_flipped = cyd_flipped();
        cyd_set_orientation_transient(true, scout_full_flipped);
    }
    scout_full_view = (uint8_t)view;
    scout.video_full = view == SCOUT_FULL_VIDEO;
    scout.video_full_state = 0;
    scout_video_invalidate();
    scout_menu_stale = true;
    scout.scan_plot_dirty = true;
    scout.dirty = true;
}

#define SCOUT_BACKGROUND_PAGE(p) ((p) == SCOUT_MENU || (p) == SCOUT_SETTINGS || (p) == SCOUT_ALERTS || \
                                  (p) == SCOUT_SIGNAL_LOG || (p) == SCOUT_DISPLAY || (p) == SCOUT_SIGNAL_SETTINGS || \
                                  (p) == SCOUT_BATTERY || (p) == SCOUT_CLOCK)
/* Battery saver: the processor slows only while nothing is captured or drawn, and bus clocks stay as they are. */
static void scout_cpu_slow(bool slow) {
    static bool is_slow;
    rtc_cpu_freq_config_t config;
    if (slow == is_slow || !rtc_clk_cpu_freq_mhz_to_config(slow ? 80 : CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ, &config)) return;
    rtc_clk_cpu_freq_set_config(&config);
    is_slow = slow;
}
static bool scout_radio_resting;
/* Full speed and radio on: before anything outside the background scan uses them. */
static void scout_rest_end(void) {
    scout_cpu_slow(false);
    if (scout_radio_resting) radio_start();
    scout_radio_resting = false;
}
static bool scout_page_restart;   /* scout_reopen_page: restart the scan even between background pages */
/* A touch starting this soon after a page opens is ignored: a resistive panel can bounce as the finger
 * lifts, and that bounce would tap whatever the new page has under the old button. */
#define SCOUT_PAGE_QUIET_US 100000   /* touch lift-off is debounced (TOUCH_LIFT_US), so this only covers the redraw */
static int64_t scout_touch_quiet_until;
/* Each signal page in its kind's colour: analog video yellow, digital orange, control links green, Remote ID blue. */
static uint16_t scout_page_accent(void);
/* The whole page leans to its colour: background, buttons and cards tinted toward the accent. */
#define SCOUT_THEME_BG(accent) scout_tint(CYD_RGB(10,14,20), (accent), 34)
#define SCOUT_THEME_BUTTON(accent) scout_tint(CYD_RGB(27,38,54), (accent), 80)
#define SCOUT_THEME_CARD(accent) scout_tint(CYD_RGB(17,24,35), (accent), 52)
static bool scout_alert_advanced;   /* Alerts page: the full list instead of the presets (scout_alerts.h) */
static bool scout_rid_detail_open, scout_rid_history_open, scout_rid_from_log;
static unsigned scout_rid_history_page, scout_rid_history_selected, scout_rid_detail_offset;
static void scout_draw_rid_history(int64_t now);
static void scout_rid_history_input(int x,int y,int64_t now);
static void scout_draw_rid_detail(int64_t now);
static void scout_open_page(unsigned page) {
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
    page = SCOUT_SPECTRUM;   /* 80x160 panel is spectrum-only. */
#endif
    if (scout.page == SCOUT_BENCH && !scout_bench_close()) {
        scout.dirty = true;
        return;
    }
    if (scout.page != page) { scout_rid_detail_open = false;scout_rid_history_open=false;scout_rid_from_log=false; }
    scout_touch_quiet_until = esp_timer_get_time() + SCOUT_PAGE_QUIET_US;
    scout_full_set(SCOUT_FULL_NONE);   /* leaving the scan page restores the user's orientation */
    if (scout.page != page) scout.dirty = true;
    /* The menu's all-signal scan keeps running under the menu, Settings, Alerts and the Signal Log:
     * moving between those leaves it alone. Opening a detail page (video, control, Remote ID, ...)
     * scans only that; coming back from one restarts the cycle. */
    const bool from_menu = SCOUT_BACKGROUND_PAGE(scout.page), to_background = SCOUT_BACKGROUND_PAGE(page);
    /* A video channel that is locked on the page being left (read before scout.page changes). */
    const bool was_locked = scout.page == SCOUT_SCAN_PAGE && scout.scan.mode == FPV_LOCK && scout.channel;
    const unsigned locked_channel = scout.channel;
    const int locked_polarity = scout.scan.polarity;
    const int64_t locked_sync = scout.scan.last_sync;
    if (from_menu && to_background && !scout_page_restart) {
        scout.page = page;
        scout.tuner_open = false;
        if (page == SCOUT_MENU) scout_menu_stale = true;
        if (page == SCOUT_SIGNAL_LOG) {
            scout.log_page = 0;
            scout.log_selection = -1;
            scout.log_detail_scroll = 0;
            scout.log_detail_scroll = 0;
            scout.log_clear_confirm = false;
            scout.log_status[0] = '\0';
            if (scout_log_dirty) scout_log_urgent = true;
        }
        return;
    }
    scout_rest_end();
    /* Back to the menu from Remote ID: stop listening but keep what was heard, so its warning stays up. */
    if (scout.page == SCOUT_REMOTE_ID && to_background) scout_rid_suspend();
    else if (scout.page == SCOUT_REMOTE_ID || scout.page == SCOUT_SIGNAL_CAL ||
        (from_menu && page != SCOUT_REMOTE_ID)) scout_rid_stop();
    if (scout.page == SCOUT_SIGNAL_CAL || page == SCOUT_SIGNAL_CAL) scout_cal_clear();
    if (scout.page == SCOUT_SPECTRUM || scout.page == SCOUT_SCAN_PAGE || scout.page == SCOUT_CONTROL) {
        free(scout.waterfall);
        scout.waterfall = NULL;
    }
    scout.page = page;
    scout.video_full = false;
    scout_alert_advanced = false;   /* Alerts opens on its presets */
    if (page == SCOUT_SIGNAL_LOG) {
        scout.log_page = 0;
        scout.log_selection = -1;
        scout.log_clear_confirm = false;
        scout.log_status[0] = '\0';
        if (scout_log_dirty) scout_log_urgent = true;
    }
    if ((page == SCOUT_CONTROL && !from_menu) || to_background)
        scout.control = (scout_control_t){0};
    scout.tuner_open = false;
    scout.spectrum_valid = false;
    scout.spectrum_held = false;
    scout.spectrum_ever = (scout_peak_t){0};
    scout.spectrum_pick = -1;
    scout_hunt_stop();
    scout.waterfall_head = scout.waterfall_count = 0;
    if (page == SCOUT_SPECTRUM || page == SCOUT_SCAN_PAGE || page == SCOUT_CONTROL)
        scout.waterfall = heap_caps_malloc(SCOUT_SPEC_W * SCOUT_WATERFALL_ROWS, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!scout.waterfall && page == SCOUT_SCAN_PAGE) scout.scan_waterfall = false;
    scout.spectrum_step = 0;
    scout.spectrum_tick = 0;
    scout.spectrum_updated = 0;
    scout.skipped_mhz = 0;
    if (page == SCOUT_SCAN_PAGE && !scout.manual) scout.channel = 0;
    if (!to_background) scout_clear_signal();
    if (page == SCOUT_BENCH) scout_bench_open();
    if (page == SCOUT_REMOTE_ID) {
        if (!from_menu) memset(scout.rid_log_seen,0,sizeof(scout.rid_log_seen));
        scout_rid_start();
    }
    if (to_background) {   /* back from a detail page: the all-signal cycle starts over */
        scout_menu_stale = true;
        /* The warnings stay up across the page change: carry the analog and digital detections over
         * (they age out on their own), and take a locked video channel along from the page just left. */
        const scout_all_t kept = scout.all;
        scout.all = (scout_all_t){0};
        scout.all.analog_channel = kept.analog_channel;
        scout.all.analog_polarity = kept.analog_polarity;
        scout.all.analog_at = kept.analog_at;
        scout.all.digital = kept.digital;
        if (was_locked) {
            scout.all.analog_channel = locked_channel;
            scout.all.analog_polarity = locked_polarity;
            scout.all.analog_at = locked_sync;
        }
        memset(scout.rid_log_seen,0,sizeof(scout.rid_log_seen));
        scout_start_auto(false);
    }
}
/* Opens page from scratch, scan included (start-up, after a host capture). */
static void scout_reopen_page(unsigned page) {
    scout_page_restart = true;
    scout_open_page(page);
    scout_page_restart = false;
}
static void scout_load_rescan(void) {
    nvs_handle_t nvs;
    uint8_t enabled = 1;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        if (nvs_get_u8(nvs, "auto_rescan", &enabled) != ESP_OK) enabled = 1;
        nvs_close(nvs);
    }
    scout.auto_rescan = enabled != 0;
}
static scout_manual_log_t scout_manual_log;   /* the Manual log in progress, below */
/* Settings > Analog / Digital > SmartAudio log: Manual (default) or Auto (NVS "cyd" sa_auto). */
static void scout_load_log_mode(void) {
    nvs_handle_t nvs;
    uint8_t on = 0;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        if (nvs_get_u8(nvs, "sa_auto", &on) != ESP_OK) on = 0;
        nvs_close(nvs);
    }
    scout_smartaudio_set_auto(on != 0);
}
static void scout_toggle_log_mode(void) {
    const bool on = !scout_smartaudio_auto();
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("cyd", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_u8(nvs, "sa_auto", on);
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err != ESP_OK) { printf("SCOUT log mode save failed: %d\n", (int)err); return; }
    scout_smartaudio_set_auto(on);
    if (scout_manual_log.mhz) scout_smartaudio_forget(scout_manual_log.mhz);
    scout_manual_log = (scout_manual_log_t){0};
    printf("SCOUT SALOG mode=%s\n", on ? "auto" : "manual");
    scout.dirty = true;
}
static void scout_toggle_rescan(void) {
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("cyd", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_u8(nvs, "auto_rescan", !scout.auto_rescan);
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err == ESP_OK) {
        scout.auto_rescan = !scout.auto_rescan;
        scout.dirty = true;
    } else {
        printf("SCOUT auto rescan save failed: %d\n", (int)err);
    }
}

static void scout_load_indicator(void) {
    nvs_handle_t nvs;
    /* A buzzer chosen in the Configurator clicks unless switched off (the 1.47 cannot open the Alerts page). */
    const uint8_t sound_default = CONFIG_CYD_C5_SOUND_DEFAULT || scout_options.buzzer == PART_FITTED;
    uint8_t led = 1, sound = sound_default;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        if (nvs_get_u8(nvs, "led", &led) != ESP_OK) led = 1;
        if (nvs_get_u8(nvs, "sound", &sound) != ESP_OK) sound = sound_default;
        nvs_close(nvs);
    }
    scout_led_on = led != 0;
    scout_sound_on = sound != 0;
    cyd_indicator_enable(scout_led_on, scout_sound_on);
}
/* Settings: flips the LED (sound: false) or Sound (sound: true) setting, saves it, and on
 * switching it on plays the colour test so the result is visible / audible at once. */
static void scout_apply_mute(void);   /* scout_alerts.h */
static void scout_toggle_indicator(bool sound) {
    bool *setting = sound ? &scout_sound_on : &scout_led_on;
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("cyd", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_u8(nvs, sound ? "sound" : "led", !*setting);
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err != ESP_OK) { printf("SCOUT %s save failed: %d\n", sound ? "sound" : "LED", (int)err); return; }
    *setting = !*setting;
    scout_apply_mute();   /* keeps Mute and Stealth in force */
    if (*setting) cyd_indicator_test();
    scout.dirty = true;
}
static void scout_load_start_page(void) {
    nvs_handle_t nvs;
    uint8_t choice = 1;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        if (nvs_get_u8(nvs, "start_page", &choice) != ESP_OK) choice = 1;
        nvs_close(nvs);
    }
    /* Scan All and Main Menu were separate choices in 1.18.0. */
    if (choice == 2) choice = 1;
    scout.start_page = 0;
    for (unsigned i = 0; i < SCOUT_START_PAGE_COUNT; ++i)
        if (scout_start_pages[i].stored == choice) scout.start_page = i;
}

static void scout_next_start_page(void) {
    const uint8_t next = (scout.start_page + 1) % SCOUT_START_PAGE_COUNT;
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READWRITE, &nvs) != ESP_OK) return;
    esp_err_t err = nvs_set_u8(nvs, "start_page", scout_start_pages[next].stored);
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err == ESP_OK) {
        scout.start_page = next;
        scout.dirty = true;
    }
}

static void scout_open_video_result(bool digital) {
    const int64_t now = esp_timer_get_time();
    const bool analog = !digital && scout.all.analog_at &&
                        now - scout.all.analog_at < SCOUT_ALL_ANALOG_AGE_US;
    const unsigned mhz = digital ? scout.all.digital.shown.mhz : 0;
    scout.manual = mhz != 0;
    scout.manual_mhz = mhz;
    scout_open_page(SCOUT_SCAN_PAGE);
    if (analog) {
        scout.channel = scout.all.analog_channel;
        scout.scan = (fpv_scan_t){.mode=FPV_VERIFY, .polarity=scout.all.analog_polarity,
                                   .deadline=esp_timer_get_time()+400000};
    }
    if (mhz) {
        scout.digital = scout.all.digital;
        scout.digital.best = (scout_rf_hit_t){0};
    }
}

#define SCOUT_FLIP_W 64   /* Settings: the Flip button beside Portrait / Landscape */
static void scout_apply_orientation(bool landscape, bool flipped) {
    cyd_set_orientation(landscape, flipped);
    cyd_touch_calibrate(false);   /* asks for touch calibration if this orientation has none */
    scout_menu_stale = true;
    scout_open_page(scout.page);  /* rebuild the page for the new size */
    scout.dirty = true;
}
/* BOOT cycles four rotations, then the same four mirrored on the LCD 1.47. */
static void scout_next_orientation(void) {
    const unsigned next = ((cyd_landscape() ? 1u : 0u) + (cyd_flipped() ? 2u : 0u) + 1) % 4;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_LCD147
    if (next == 0) cyd_set_mirrored(!cyd_mirrored());
#endif
    scout_apply_orientation(next & 1, next & 2);
}

static void scout_navigation_action(int action) {
    switch(action) {
    case SCOUT_NAV_MENU: scout_open_page(SCOUT_MENU); break;
    case SCOUT_NAV_SCAN: scout_open_page(SCOUT_SCAN_PAGE); break;
    case SCOUT_NAV_HOME_ANALOG: scout_open_video_result(false); break;
    case SCOUT_NAV_HOME_DIGITAL: scout_open_video_result(true); break;
    case SCOUT_NAV_CONTROL: scout_open_page(SCOUT_CONTROL); break;
    case SCOUT_NAV_REMOTE_ID: scout_open_page(SCOUT_REMOTE_ID); break;
    case SCOUT_NAV_SIGNAL_LOG: scout_open_page(SCOUT_SIGNAL_LOG); break;
    case SCOUT_NAV_SPECTRUM: scout_open_page(SCOUT_SPECTRUM); break;
    case SCOUT_NAV_SETTINGS: scout_open_page(SCOUT_SETTINGS); break;
    case SCOUT_NAV_SIGNAL_CAL: scout_open_page(SCOUT_SIGNAL_CAL); break;
    case SCOUT_NAV_BENCH: scout_open_page(SCOUT_BENCH); break;
    case SCOUT_NAV_SCAN_DISPLAY:
        if (scout.waterfall) {
            scout.scan_waterfall = !scout.scan_waterfall;
            scout.scan_plot_dirty = true;
        }
        break;
    case SCOUT_NAV_CALIBRATE: cyd_touch_calibrate(true); scout.dirty=true; break;
    case SCOUT_NAV_LED_TEST: cyd_indicator_test(); break;
    case SCOUT_NAV_AUTO_RESCAN: scout_toggle_rescan(); break;
    case SCOUT_NAV_START_PAGE: scout_next_start_page(); break;
    case SCOUT_NAV_WALLPAPER:
        cyd_wallpaper_next_file();
        scout_menu_stale = true;
        scout.dirty = true;
        break;
    case SCOUT_NAV_WALLPAPER_MODE:
        cyd_wallpaper_next_mode();
        scout_menu_stale = true;
        scout.dirty = true;
        break;
    case SCOUT_NAV_ORIENTATION: scout_next_orientation(); break;
    case SCOUT_NAV_LEFT:
        if (scout.page == SCOUT_BENCH) {
            if (!scout_bench.running) break;
            scout_bench_format(scout_bench.frame.mode == CVBS_NTSC ? CVBS_PAL : CVBS_NTSC);
            scout.dirty = true;
        } else if (scout.page == SCOUT_SPECTRUM) {
            scout.spectrum_held = !scout.spectrum_held;
            scout.dirty = true;
        } else scout_button(0);
        break;
    case SCOUT_NAV_RIGHT:
        if (scout.page == SCOUT_BENCH) {
            if (!scout_bench.running) break;
            scout_bench_next();
            scout.dirty = true;
        } else if (scout.page == SCOUT_SPECTRUM) {
            scout.spectrum_24 = !scout.spectrum_24;
            scout.spectrum_held = false;
            scout.spectrum_ever = (scout_peak_t){0};
            scout.spectrum_pick = -1;
            scout_hunt_stop();
            scout.spectrum_valid = false;
            scout.spectrum_step = 0;
            scout.waterfall_head = scout.waterfall_count = 0;
            scout.dirty = true;
        } else if (scout.manual) scout_step_manual(false);
        else scout_button(cyd_width());
        break;
    case SCOUT_NAV_PREVIOUS:
        if (scout.manual) scout_step_manual(true);
        else scout_button(cyd_width());
        break;
    case SCOUT_NAV_CHANNEL_CENTER:
        if (scout.manual) {
            scout.tuner_open = true;
            scout.tuner_direct = scout.manual_mhz != 0;
            scout.tuner_mhz = 0;
            scout.tuner_channel = scout.channel;
            scout_clear_signal();
        } else scout_button(cyd_width());
        break;
    default: break;
    }
}

#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
#define SCOUT_TUNER_TAB_Y (cyd_landscape() ? 44 : WATCH_CONTENT_Y)
#define SCOUT_TUNER_KEY_Y (cyd_landscape() ? 101 : 132)
#define SCOUT_TUNER_KEY_H 28
#else
#define SCOUT_TUNER_TAB_Y 44
#define SCOUT_TUNER_KEY_Y (cyd_landscape() ? 101 : 122)
#define SCOUT_TUNER_KEY_H (cyd_landscape() ? 28 : 42)
#endif
#define SCOUT_TUNER_PITCH (SCOUT_TUNER_KEY_H + 6)

static int scout_tuner_edge(int column, int columns) {
    return 12 + (cyd_width() - 18) * column / columns;
}

static int scout_tuner_column(int x, int columns) {
    for (int column = 0; column < columns; column++)
        if (x >= scout_tuner_edge(column, columns) && x < scout_tuner_edge(column + 1, columns) - 6)
            return column;
    return -1;
}

static void scout_tuner_input(int x, int y) {
    bool back = x >= 8 && x < 66 && y >= 6 && y < 34;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (!cyd_landscape()) back = x >= WATCH_SAFE && x < WATCH_SAFE + WATCH_HEADER_BACK_W && y >= WATCH_HOME_HEAD_Y && y < WATCH_HOME_HEAD_Y + WATCH_HOME_HEAD_H;
#endif
    if (back) {
        scout.tuner_open = false;
    } else if (y >= SCOUT_TUNER_TAB_Y && y < SCOUT_TUNER_TAB_Y + SCOUT_BUTTON_H) {
        int tab = scout_tuner_column(x, 2);
        if (tab < 0) return;
        scout.tuner_direct = tab == 1;
    } else if (x >= 12 && x < cyd_width() - 12 && y >= SCOUT_SCAN_BUTTON_Y(cyd_landscape()) &&
               y < SCOUT_SCAN_BUTTON_Y(cyd_landscape()) + SCOUT_SCAN_BUTTON_H(cyd_landscape())) {
        scout_tuner_apply();
        return;
    } else if (y >= SCOUT_TUNER_KEY_Y && y < SCOUT_TUNER_KEY_Y + 3 * SCOUT_TUNER_PITCH) {
        int dy = y - SCOUT_TUNER_KEY_Y, row = dy / SCOUT_TUNER_PITCH;
        const int bands = SCOUT_COUNT / SCOUT_CHANNELS_PER_BAND;
        int col = scout_tuner_column(x, !scout.tuner_direct && row == 0 ? bands : 4);
        if (col < 0 || dy % SCOUT_TUNER_PITCH >= SCOUT_TUNER_KEY_H) return;
        if (!scout.tuner_direct) {
            if (row == 0)
                scout.tuner_channel = col * SCOUT_CHANNELS_PER_BAND + scout.tuner_channel % SCOUT_CHANNELS_PER_BAND;
            else
                scout.tuner_channel = scout.tuner_channel / SCOUT_CHANNELS_PER_BAND * SCOUT_CHANNELS_PER_BAND +
                                      (row - 1) * 4 + col;
        } else if (row == 0 && col == 3) {
            scout.tuner_mhz = 0;
        } else if (row == 1 && col == 3) {
            scout.tuner_mhz /= 10;
        } else if (scout.tuner_mhz < 1000) {
            int digit = col == 3 ? 0 : row * 3 + col + 1;
            scout.tuner_mhz = scout.tuner_mhz * 10 + digit;
        }
    } else return;
    scout.dirty = true;
}

/* Signal Log bottom buttons: left = Save to SD / Cancel, right = Clear / Clear log (confirmed). */
static void scout_log_button(bool right) {
    if (!right) {
        if (scout.log_clear_confirm) scout.log_clear_confirm = false;
        else if (scout_log_list_count() || scout_rid_log_count) {
            scout_log_save_to_sd(scout.log_status,sizeof(scout.log_status));
            if (!scout_log_list_count()) scout.log_page = 0;
        }
    } else if (scout.log_clear_confirm) {
        scout.log_clear_confirm = false;
        bool cleared = scout_rid_log_clear() && scout_log_clear();
        if (cleared) scout.log_page = 0;
        snprintf(scout.log_status,sizeof(scout.log_status),"%s",cleared ? "Log cleared" : "Clear failed. Log kept.");
    } else if (scout_log_list_count() || scout_rid_log_count) scout.log_clear_confirm = true;
}

static void scout_log_refresh_rows(void);
static void scout_log_input(int x, int y) {
    scout_log_refresh_rows();
    const int height = cyd_height(), width = cyd_width();
    const int action = scout_navigation(SCOUT_SIGNAL_LOG,x,y,cyd_landscape());
    if (action == SCOUT_NAV_MENU) {
        if (scout.log_selection >= 0 || scout.log_clear_confirm) {
            scout.log_selection = -1;
            scout.log_detail_scroll = 0;
            scout.log_clear_confirm = false;
            scout.dirty = true;
        } else scout_open_page(SCOUT_MENU);
    } else if (scout.log_selection >= 0) {
        /* detail: vertical drag/swipe handled in swipe path; taps ignored except back */
        return;
    } else if (y >= 40 && y < 68) {
        const bool right = x >= width / 2;
        scout_log_set_mode(right ? SCOUT_LOG_MODE_SIGNAL : SCOUT_LOG_MODE_CHRONO);
        scout.log_page = 0;
        scout.dirty = true;
    } else if (action == SCOUT_NAV_LEFT || action == SCOUT_NAV_RIGHT) scout_log_button(action == SCOUT_NAV_RIGHT);
    else if (x >= width - 62 && x < width - 8 && y >= 6 && y < 34) {
        scout_rid_history_open = true; scout_rid_history_page = 0; scout.dirty = true;
    } else {
        const int list_top = 76;
        if (y >= list_top) {
            const unsigned row = (unsigned)((y - list_top) / SCOUT_LOG_ROW_H);
            const unsigned index = scout.log_page + row;
            if (row < SCOUT_LOG_LIST_ROWS(height) && index < scout.log_row_count &&
                (y - list_top) % SCOUT_LOG_ROW_H < 32) {
                scout.log_selection = (int)index;
                scout.log_detail_scroll = 0;
                scout.dirty = true;
            }
        }
    }
}

static void scout_toggle_fullscreen(void) {
    scout_full_set(scout.video_full ? SCOUT_FULL_NONE : SCOUT_FULL_VIDEO);
}

#if SCOUT_APOSTLE_UI
/* Highlighted row on Display/Alerts/Calibration setup pages. */
static unsigned scout_setup_focus;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* Watch setup lists scroll by swipe when longer than the glass (set by scout_draw_rows). */
static unsigned scout_setup_scroll, scout_setup_total, scout_setup_fit, scout_setup_page = ~0u;
#endif
static void scout_setup_cycle_focus(void);
static void scout_setup_activate_focus(void);
#endif

static const char *const scout_cal_keys[] = {
    "", "sigcal_ana_v1", "sigcal_dig_v1", "sigcal_ctl_v1", "sigcal_rid_v1",
};

static void scout_cal_select(unsigned tool) {
    scout_cal_clear();
    scout.cal.tool = tool;
#if SCOUT_APOSTLE_UI
    scout_setup_focus = 0;
#endif
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        size_t size = sizeof(scout.cal.saved);
        esp_err_t err = nvs_get_blob(nvs, scout_cal_keys[tool], &scout.cal.saved, &size);
        nvs_close(nvs);
        scout.cal.saved_valid = err == ESP_OK && size == sizeof(scout.cal.saved) &&
                                scout.cal.saved.signal > 0 && scout.cal.saved.signal <= 3 &&
                                scout.cal.saved.quality <= 100;
    }
    scout.dirty = true;
}

static void scout_cal_save(void) {
    scout_signal_cal_t *cal = &scout.cal;
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("cyd", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, scout_cal_keys[cal->tool], &cal->result, sizeof(cal->result));
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    cal->save_failed = err != ESP_OK;
    if (!cal->save_failed) {
        cal->saved = cal->result;
        cal->saved_valid = true;
        cal->stage = SCOUT_CAL_SAVED;
    }
    scout.dirty = true;
}

static void scout_cal_finish(bool passed) {
    if (scout.cal.tool == SCOUT_CAL_RID) scout_rid_stop();
    scout.cal.stage = passed ? SCOUT_CAL_REVIEW : SCOUT_CAL_FAILED;
    scout.dirty = true;
}

static void scout_cal_begin(void) {
    scout_signal_cal_t *cal = &scout.cal;
    scout.spectrum_step = 0;
    scout.spectrum_valid = false;
    cal->baseline_error = false;
    cal->save_failed = false;
    cal->next_sample = 0;
    cal->result = (scout_cal_reference_t){.floor=cal->baseline_ready ? cal->result.floor : 0};
    const int64_t now = esp_timer_get_time();
    if (cal->tool != SCOUT_CAL_RID && !cal->baseline_ready) {
        if (cal->tool == SCOUT_CAL_DIGITAL) {
            /* The LCD 1.47 has no PSRAM; this small baseline only needs byte-addressable RAM. */
            if (!cal->quiet_plot)
                cal->quiet_plot = heap_caps_malloc(sizeof(scout.spectrum_plot), MALLOC_CAP_8BIT);
            if (!cal->quiet_plot) {
                scout_cal_finish(false);
                return;
            }
            for (unsigned i = 0; i < SCOUT_SPEC_W; ++i) cal->quiet_plot[i] = INT16_MIN;
        }
        cal->baseline_passes = 0;
        cal->baseline_total = 0;
        cal->stage = SCOUT_CAL_BASELINE;
        cal->deadline = now + 3000000;
    } else {
        cal->stage = SCOUT_CAL_CHECK;
        cal->deadline = now + (cal->tool == SCOUT_CAL_RID ? 24000000 : 12000000);
        switch (cal->tool) {
        case SCOUT_CAL_ANALOG: scout_start_auto(false); break;
        case SCOUT_CAL_DIGITAL: scout.digital = (scout_rf_track_t){0}; break;
        case SCOUT_CAL_CONTROL: scout.control = (scout_control_t){0}; break;
        case SCOUT_CAL_RID:
            scout_rid_start();
            if (!scout_rid) scout_cal_finish(false);
            break;
        }
    }
    scout.dirty = true;
}

#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
static int scout_row_hit(int x, int y, unsigned count);   /* scout_alerts.h */
#endif
static void scout_cal_input(int x, int y) {
    scout_signal_cal_t *cal = &scout.cal;
    if (x >= 8 && x < 66 && y >= 6 && y < 34) {
        if (cal->tool == SCOUT_CAL_MENU) scout_open_page(SCOUT_SETTINGS);
        else {
            if (cal->tool == SCOUT_CAL_RID) scout_rid_stop();
            scout_cal_clear();
            scout.dirty = true;
        }
        return;
    }
#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (cal->tool == SCOUT_CAL_MENU) {
        const int row = scout_row_hit(x, y, 4);
        if (row >= 0) scout_cal_select(SCOUT_CAL_ANALOG + (unsigned)row);
        return;
    }
    if (x < WATCH_CONTENT_X || x >= WATCH_CONTENT_X + WATCH_CONTENT_W ||
        y < WATCH_CONTENT_B - 30 || y >= WATCH_CONTENT_B) return;
#else
    if (x < 16 || x >= cyd_width() - 16) return;
    if (cal->tool == SCOUT_CAL_MENU) {
        const int row = y - SCOUT_CAL_ROW_Y;
        if (row >= 0 && row < 4 * SCOUT_CAL_ROW_PITCH && row % SCOUT_CAL_ROW_PITCH < SCOUT_CAL_ROW_H)
            scout_cal_select(SCOUT_CAL_ANALOG + row / SCOUT_CAL_ROW_PITCH);
        return;
    }
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
    {
        const int btn_y = SCOUT_SETUP_FOOT_Y - 48, btn_h = 36;
        if (y < btn_y || y >= btn_y + btn_h) return;
    }
#else
    if (y < SCOUT_BUTTON_Y || y >= SCOUT_BUTTON_Y + SCOUT_BUTTON_H) return;
#endif
#endif
    switch (cal->stage) {
    case SCOUT_CAL_SETUP:
    case SCOUT_CAL_READY:
    case SCOUT_CAL_FAILED: scout_cal_begin(); break;
    case SCOUT_CAL_CHECK:
        if (cal->tool == SCOUT_CAL_RID && cal->result.signal) scout_cal_finish(true);
        break;
    case SCOUT_CAL_REVIEW: scout_cal_save(); break;
    case SCOUT_CAL_SAVED: scout_cal_select(cal->tool); break;
    }
}

/* The page cycle: BOOT on boards without touch, up / down swipes on touch boards. Settings,
 * calibration and the composite bench need many touch targets and stay out of it. */
static const struct { uint8_t page, action; } scout_boot_cycle[] = {
    {SCOUT_MENU, SCOUT_NAV_MENU}, {SCOUT_SCAN_PAGE, SCOUT_NAV_SCAN},
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
    {SCOUT_SPECTRUM, SCOUT_NAV_SPECTRUM}, {SCOUT_REMOTE_ID, SCOUT_NAV_REMOTE_ID},
#else
    {SCOUT_CONTROL, SCOUT_NAV_CONTROL}, {SCOUT_REMOTE_ID, SCOUT_NAV_REMOTE_ID}, {SCOUT_SPECTRUM, SCOUT_NAV_SPECTRUM},
#endif
    {SCOUT_SIGNAL_LOG, SCOUT_NAV_SIGNAL_LOG},
};
#define SCOUT_BOOT_CYCLE_COUNT (sizeof(scout_boot_cycle) / sizeof(scout_boot_cycle[0]))

/* forward: next page of the cycle, otherwise the previous one. */
static void scout_cycle_page(bool forward) {
    if (scout.video_full) { scout_toggle_fullscreen(); return; }
    unsigned next = 0;   /* a page outside the cycle returns to the menu */
    for (unsigned i = 0; i < SCOUT_BOOT_CYCLE_COUNT; ++i)
        if (scout_boot_cycle[i].page == scout.page)
            next = (i + (forward ? 1 : SCOUT_BOOT_CYCLE_COUNT - 1)) % SCOUT_BOOT_CYCLE_COUNT;
    scout_navigation_action(scout_boot_cycle[next].action);
    scout.dirty = true;
}

#if SCOUT_APOSTLE_UI
#include "scout_apostle.h"
#endif

static bool scout_wake(void);
#if CYD_PIN_TP_IRQ < 0 && !CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
#define SCOUT_BOOT_NAVIGATION 1
/* Boards without a touch panel: BOOT alone navigates. On LilyGO T-Display: short tap
 * walks the detail-page cycle; ~0.7 s hold opens Settings (or the in-overlay action);
 * 2 s hold goes back. Other button-only boards keep left/right hold mapping. */
#define SCOUT_BOOT_HOLD_US 700000LL
#define SCOUT_BOOT_LONG_US 2000000LL
#define SCOUT_BOOT_DEBOUNCE_US 30000LL
static void scout_boot_next(void) {
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
    /* Tap only steers an open home overlay; otherwise it always advances detail pages. */
    if (scout.page == SCOUT_MENU && (apostle_notice_open || apostle_selected ||
                                    (scout.errors >= 3 && !apostle_fault_ack)) &&
        apostle_monitor_action(true, false)) return;
    if (scout.page == SCOUT_SETTINGS) {
        apostle_settings_focus = (apostle_settings_focus + 1) % (sizeof(apostle_settings_pages) / sizeof(apostle_settings_pages[0]));
        scout.dirty = true;
        return;
    }
    if (scout.page == SCOUT_REMOTE_ID) {
        const scout_rid_entry_t *records[SCOUT_RID_CAPACITY];
        const unsigned rid_count = apostle_rid_records(esp_timer_get_time(), records);
        if (rid_count > 1) {
            ++apostle_rid_focus;
            if (apostle_rid_focus % rid_count != 0) {
                scout.dirty = true;
                return;
            }
        }
    }
    if (scout.page == SCOUT_DISPLAY || scout.page == SCOUT_ALERTS ||
        scout.page == SCOUT_SIGNAL_SETTINGS || scout.page == SCOUT_SIGNAL_CAL ||
        scout.page == SCOUT_CLOCK) {
        scout_open_page(SCOUT_SETTINGS);
        scout.dirty = true;
        return;
    }
#endif
    scout_cycle_page(true);
}

/* Hold (~0.7 s) vs long-hold (2 s). LilyGO T-Display: hold opens Settings from detail
 * pages; long-hold returns home / closes overlays. */
static void scout_boot_action(bool right) {
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
    if (scout.page == SCOUT_MENU) {
        if (!right && !(apostle_notice_open || apostle_selected ||
                        (scout.errors >= 3 && !apostle_fault_ack))) {
            apostle_settings_focus = 0;
            scout_open_page(SCOUT_SETTINGS);
            scout.dirty = true;
            return;
        }
        (void)apostle_monitor_action(false, right);
        return;
    }
    if (right) {
        const bool setup_page = scout.page == SCOUT_DISPLAY || scout.page == SCOUT_ALERTS ||
            scout.page == SCOUT_SIGNAL_SETTINGS || scout.page == SCOUT_SIGNAL_CAL || scout.page == SCOUT_CLOCK ||
            scout.page == SCOUT_SETTINGS;
        scout_open_page(setup_page && scout.page != SCOUT_SETTINGS ? SCOUT_SETTINGS : SCOUT_MENU);
        scout.dirty = true;
        return;
    }
    if (scout.page == SCOUT_SETTINGS) {
        scout_setup_focus = 0;
        scout_open_page(apostle_settings_pages[apostle_settings_focus]);
        scout.dirty = true;
        return;
    }
    if (scout.page == SCOUT_DISPLAY || scout.page == SCOUT_ALERTS ||
        scout.page == SCOUT_SIGNAL_SETTINGS || scout.page == SCOUT_SIGNAL_CAL ||
        scout.page == SCOUT_CLOCK) {
        scout_open_page(SCOUT_SETTINGS);
        scout.dirty = true;
        return;
    }
    apostle_settings_focus = 0;
    scout_open_page(SCOUT_SETTINGS);
    scout.dirty = true;
    return;
#endif
    switch (scout.page) {
    case SCOUT_MENU:
        if (right) scout_next_orientation();
        else scout_navigation_action(SCOUT_NAV_HOME_ANALOG);
        break;
    case SCOUT_SIGNAL_LOG:
        if (scout.log_selection < 0) { scout_log_button(right); scout.dirty = true; }
        break;
    case SCOUT_SCAN_PAGE:
    case SCOUT_SPECTRUM: scout_navigation_action(right ? SCOUT_NAV_RIGHT : SCOUT_NAV_LEFT); break;
    default: break;
    }
}

#if CONFIG_CYD_C5_ENCODER
/* Rotary wheel on the pulse counter: the hardware decodes the quadrature, so turns made
 * while a radio capture blocks this task are still counted. */
#include "driver/pulse_cnt.h"
#define SCOUT_WHEEL_LIMIT 1000
static pcnt_unit_handle_t scout_wheel;
static int scout_wheel_seen;   /* count already turned into steps */
static int64_t scout_wheel_sw_at;
static bool scout_wheel_sw_down;

static void scout_wheel_init(void) {
    const pcnt_unit_config_t unit = {.low_limit = -SCOUT_WHEEL_LIMIT, .high_limit = SCOUT_WHEEL_LIMIT,
                                     .flags.accum_count = 1};
    const pcnt_chan_config_t ca = {.edge_gpio_num = CONFIG_CYD_C5_ENCODER_A, .level_gpio_num = CONFIG_CYD_C5_ENCODER_B};
    const pcnt_chan_config_t cb = {.edge_gpio_num = CONFIG_CYD_C5_ENCODER_B, .level_gpio_num = CONFIG_CYD_C5_ENCODER_A};
    const pcnt_glitch_filter_config_t filter = {.max_glitch_ns = 1000};
    pcnt_channel_handle_t a, b;
    if (pcnt_new_unit(&unit, &scout_wheel) != ESP_OK) { scout_wheel = NULL; goto failed; }
    /* Full quadrature (4 edges per cycle); the limit watch points let the count accumulate past them. */
    if (pcnt_unit_set_glitch_filter(scout_wheel, &filter) ||
        pcnt_new_channel(scout_wheel, &ca, &a) || pcnt_new_channel(scout_wheel, &cb, &b) ||
        pcnt_channel_set_edge_action(a, PCNT_CHANNEL_EDGE_ACTION_DECREASE, PCNT_CHANNEL_EDGE_ACTION_INCREASE) ||
        pcnt_channel_set_level_action(a, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE) ||
        pcnt_channel_set_edge_action(b, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE) ||
        pcnt_channel_set_level_action(b, PCNT_CHANNEL_LEVEL_ACTION_KEEP, PCNT_CHANNEL_LEVEL_ACTION_INVERSE) ||
        pcnt_unit_add_watch_point(scout_wheel, -SCOUT_WHEEL_LIMIT) ||
        pcnt_unit_add_watch_point(scout_wheel, SCOUT_WHEEL_LIMIT) ||
        pcnt_unit_enable(scout_wheel) || pcnt_unit_clear_count(scout_wheel) || pcnt_unit_start(scout_wheel)) {
        scout_wheel = NULL;
        goto failed;
    }
    /* A bare EC11 switches to GND; KY-040 modules have their own pull-ups as well. */
    gpio_pullup_en(CONFIG_CYD_C5_ENCODER_A);
    gpio_pullup_en(CONFIG_CYD_C5_ENCODER_B);
    gpio_reset_pin(CONFIG_CYD_C5_ENCODER_SW);
    gpio_set_direction(CONFIG_CYD_C5_ENCODER_SW, GPIO_MODE_INPUT);
    gpio_set_pull_mode(CONFIG_CYD_C5_ENCODER_SW, GPIO_PULLUP_ONLY);
    return;
failed:
    printf("SCOUT wheel init failed\n");
}

/* Whole clicks turned since the last call; positive = clockwise (A leads B). */
static int scout_wheel_steps(void) {
    int count;
    if (!scout_wheel || pcnt_unit_get_count(scout_wheel, &count) != ESP_OK) return 0;
    const int steps = (count - scout_wheel_seen) / CONFIG_CYD_C5_ENCODER_COUNTS;
    scout_wheel_seen += steps * CONFIG_CYD_C5_ENCODER_COUNTS;   /* keep a partial click */
    return steps;
}

static void scout_wheel_turn(bool forward) {
    if (scout.page == SCOUT_SIGNAL_LOG && scout.log_selection < 0 && !scout.log_clear_confirm) {
        /* Scroll the entries a screenful at a time (log_page is the first entry shown). */
        scout_log_refresh_rows();
        const unsigned rows = SCOUT_LOG_LIST_ROWS(cyd_height());
        if (forward && scout.log_page + rows < scout.log_row_count) scout.log_page += rows;
        else if (!forward && scout.log_page) scout.log_page = scout.log_page > rows ? scout.log_page - rows : 0;
        else return;
        scout.dirty = true;
        return;
    }
    scout_cycle_page(forward);
}

static void scout_wheel_press(void) {
    if (scout.page != SCOUT_SIGNAL_LOG) { scout_boot_action(false); return; }
    /* Signal Log: back out of a detail or a clear prompt first, then to the menu (its Menu button). */
    if (scout.log_selection >= 0 || scout.log_clear_confirm) {
        scout.log_selection = -1;
        scout.log_detail_scroll = 0;
        scout.log_clear_confirm = false;
        scout.dirty = true;
    } else scout_open_page(SCOUT_MENU);
}

static void scout_wheel_input(int64_t now) {
    int steps = scout_wheel_steps();
    if (steps && scout_wake()) steps = 0;
    for (; steps; steps += steps > 0 ? -1 : 1) scout_wheel_turn(steps > 0);
    const bool down = gpio_get_level(CONFIG_CYD_C5_ENCODER_SW) == 0;
    if (down != scout_wheel_sw_down && now - scout_wheel_sw_at >= SCOUT_BOOT_DEBOUNCE_US) {
        scout_wheel_sw_at = now;
        scout_wheel_sw_down = down;
        if (down && !scout_wake()) scout_wheel_press();
    }
}
#endif
#endif

static void scout_alerts_input(int x, int y);   /* scout_alerts.h */
static bool scout_fleet_view;
static bool scout_remote_id_input(int x, int y, int64_t now);
static void scout_toast(const char *, uint16_t, int64_t);
static bool scout_dji_warning(void);
static void scout_cycle_opacity(void);
static void scout_settings_input(int x, int y);
static bool scout_touch_gate(bool down, int *x, int *y);
static void scout_main_button(bool down, int64_t now);
enum { SCOUT_SWIPE_NONE, SCOUT_SWIPE_LEFT, SCOUT_SWIPE_RIGHT, SCOUT_SWIPE_UP, SCOUT_SWIPE_DOWN };
static uint8_t scout_swipe;   /* set by scout_touch_gate when a touch moved instead of tapping */
static int scout_swipe_dy;    /* that swipe's vertical travel in px (negative = upward) */
static int64_t scout_tap_held_us;   /* how long the last tap was held */
#define SCOUT_FRIEND_HOLD_US 600000LL   /* a menu card held this long (under the 1.5 s slap): friend / unfriend */
static void scout_friend_card(unsigned kind, int64_t now);   /* scout_alerts.h */
#define SCOUT_DOUBLE_TAP_US 400000LL
static int64_t scout_plot_tap_at;   /* a sweep-strip tap waiting to see if it is a double tap */
/* The added Back button: press = previous page (known on release), hold 0.7 s = main menu. */
static void scout_haptic(void);   /* scout_alerts.h */
static void scout_back_button_input(int64_t now) {
    static bool previous, held;
    static int64_t down_at;
    const bool down = cyd_back_button();
    if (down && !previous) { down_at = now; held = scout_wake(); }
    if (down && !held && now - down_at >= 700000) {
        held = true;
        scout_haptic();
        if (scout.page != SCOUT_MENU) { scout_open_page(SCOUT_MENU); scout.dirty = true; }
    }
    if (!down && previous && !held && now - down_at >= 30000) { scout_haptic(); scout_cycle_page(false); }
    previous = down;
}
/* SmartAudio log, Manual mode: a LOG button beside Auto on a locked scanner page sends that frequency
 * on the occupancy pin until LOG is pressed again, another channel locks, or the lock is gone 3 s. */
static bool scout_manual_log_shown;   /* the LOG button is on screen */
static unsigned scout_log_lock_mhz(int64_t now) {
    if (scout_smartaudio_auto() || scout.page != SCOUT_SCAN_PAGE || scout.host || SCOUT_SHORT || scout_full_view) return 0;
    if (scout.scan.mode == FPV_LOCK && scout_analog_live(scout.scan.last_sync, now) && !scout.rechecking && !scout.comparing)
        return scout_exact_mhz(scout_current_channel().mhz, scout.carrier_khz);
    if (scout.manual && scout.digital.shown.kind && scout.digital.seen >= 2) return scout.digital.shown.mhz;   /* tuned digital */
    return 0;
}
/* Left bottom button split in two while LOG shows: Auto | LOG. */
static int scout_log_button_x(void) { return 12 + (cyd_width() / 2 - 18) / 2 + 3; }
static bool scout_log_button_hit(int x, int y) {
    return scout_manual_log_shown && x >= scout_log_button_x() && x < cyd_width() / 2 - 6 &&
           y >= SCOUT_SCAN_BUTTON_Y(cyd_landscape()) && y < SCOUT_SCAN_BUTTON_Y(cyd_landscape()) + SCOUT_SCAN_BUTTON_H(cyd_landscape());
}
static void scout_manual_log_tap(int64_t now) {
    char text[24];
    if (scout_manual_log_press(&scout_manual_log, scout_log_lock_mhz(now), now)) {
        snprintf(text, sizeof(text), "LOG %u MHz", scout_manual_log.mhz);
        scout_smartaudio_manual(scout_manual_log.mhz, now);
        printf("SCOUT SALOG start mhz=%u channel=%u carrier_khz=%ld\n", scout_manual_log.mhz,
               scout_current_channel().mhz, (long)scout.carrier_khz);
        scout_toast(text, CYD_RGB(64,218,190), now);
    } else if (scout_manual_log.forget) {
        printf("SCOUT SALOG stop mhz=%u\n", scout_manual_log.forget);
        scout_toast("Log stopped", CYD_RGB(255,192,96), now);
    }
    scout.dirty = true;
}
static void scout_manual_log_tick(int64_t now) {
    const unsigned lock = scout_log_lock_mhz(now);
    const unsigned send = scout_manual_log_step(&scout_manual_log, lock, now);
    if (scout_manual_log.forget) {
        if (!scout_manual_log.mhz) printf("SCOUT SALOG end mhz=%u\n", scout_manual_log.forget);
        scout_smartaudio_forget(scout_manual_log.forget);
        scout_manual_log.forget = 0;
        scout.dirty = true;
    }
    if (send) scout_smartaudio_manual((uint16_t)send, now);
    if ((lock != 0) != scout_manual_log_shown) { scout_manual_log_shown = lock != 0; scout.dirty = true; }
}

#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* Map 1.69 touch in screen space. Home lanes are native 240x280 geometry. */
static bool apostle_watch_touch(int x, int y, int64_t held_us) {
    const int64_t hold_us = 700000LL;
    if (scout.page == SCOUT_MENU) {
        if (held_us >= hold_us) {
            scout_open_page(SCOUT_SETTINGS);
            return true;
        }
        if (x >= WATCH_HOME_LANE_X && x < WATCH_HOME_LANE_X + WATCH_HOME_LANE_W &&
            y >= WATCH_HOME_LANE_Y &&
            y < WATCH_HOME_LANE_Y + WATCH_HOME_LANE_PITCH * WATCH_HOME_LANE_COUNT) {
            const unsigned lane = (unsigned)((y - WATCH_HOME_LANE_Y) / WATCH_HOME_LANE_PITCH);
            if (lane == 0) scout_navigation_action(SCOUT_NAV_HOME_ANALOG);
            else if (lane == 1) scout_navigation_action(SCOUT_NAV_CONTROL);
            else scout_navigation_action(SCOUT_NAV_REMOTE_ID);
            return true;
        }
        return false;
    }
    if (scout.page == SCOUT_SETTINGS) {
        /* Rows are native list rows (scout_settings_input); hold outside a row = Home. */
        (void)x; (void)y;
        if (held_us >= hold_us) {
            scout_open_page(SCOUT_MENU);
            scout.dirty = true;
            return true;
        }
        return false;
    }
    if (scout.page == SCOUT_SPECTRUM && held_us < hold_us) {
        scout.spectrum_24 = !scout.spectrum_24;
        scout.spectrum_valid = false;
        scout.dirty = true;
        return true;
    }
    return false;
}
#endif

static void scout_input(void) {

    int x, y;
    bool down = scout_touch_gate(cyd_touch(&x, &y), &x, &y);   /* taps on release; 1.5 s hold = mute; dark screen rules */
#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    {
        static int64_t apostle_touch_at;
        static int apostle_touch_x, apostle_touch_y;
        const int64_t now_touch = esp_timer_get_time();
        if (down && !scout.touching) {
            apostle_touch_at = now_touch;
            apostle_touch_x = x;
            apostle_touch_y = y;
        } else if (!down && scout.touching && apostle_touch_at) {
            const int64_t held = now_touch - apostle_touch_at;
            if (apostle_watch_touch(apostle_touch_x, apostle_touch_y, held)) {
                apostle_touch_at = 0;
                scout.touching = false;
                return;
            }
            apostle_touch_at = 0;
        }
    }
#endif
    if (down && !scout_swipe && scout_warning.at && !scout_full_view && !scout.video_full && !scout.tuner_open && scout.page != SCOUT_BENCH &&
        ((scout.page == SCOUT_MENU && y >= (SCOUT_SHORT ? 6 : 30) && y < (SCOUT_SHORT ? 32 : 53)) ||
         (scout.page != SCOUT_MENU && x >= (CYD_PIN_TP_IRQ >= 0 ? 72 : 8) && y >= 6 && y < 34))) {
        scout_warning_ack();
        return;
    }
    if (scout_plot_tap_at && esp_timer_get_time() - scout_plot_tap_at >= SCOUT_DOUBLE_TAP_US) {
        scout_plot_tap_at = 0;   /* no second tap: it was a single one */
        if (scout.page == SCOUT_SCAN_PAGE && !scout_full_view) scout_navigation_action(SCOUT_NAV_SCAN_DISPLAY);
    }
    if (scout_swipe) {
        const uint8_t swipe = scout_swipe;
        scout_swipe = SCOUT_SWIPE_NONE;
        static const char *const swipes[] = {"", "left", "right", "up", "down"};
        printf("SCOUT INPUT swipe=%s page=%u\n", swipes[swipe], scout.page);
        if ((swipe==SCOUT_SWIPE_UP || swipe==SCOUT_SWIPE_DOWN) && scout_rid_detail_open) {
            if(swipe==SCOUT_SWIPE_UP)scout_rid_detail_offset++;
            else if(scout_rid_detail_offset)scout_rid_detail_offset--;
            scout.dirty=true;
        } else if (swipe == SCOUT_SWIPE_LEFT && scout_full_view) scout_full_set(SCOUT_FULL_NONE);   /* back to the overview */
        else if (swipe == SCOUT_SWIPE_LEFT && scout.page == SCOUT_MENU) {
            /* Forward swipe on the menu: the page of what is detected (analog > digital > control > RID). */
            const int64_t now = esp_timer_get_time();
            const scout_control_t *c = &scout.control;
            if (scout.all.analog_at && now - scout.all.analog_at < SCOUT_ALL_ANALOG_AGE_US) scout_open_video_result(false);
            else if (scout.all.digital.shown.kind && scout.all.digital.shown.mhz) scout_open_video_result(true);
            else if ((c->elrs_hops >= 2 && now - c->elrs_at < SCOUT_CONTROL_AGE_US) || (c->dji_matches >= 2 && now - c->dji_at < SCOUT_CONTROL_AGE_US))
                scout_open_page(SCOUT_CONTROL);
            else if (scout_rid_recent(now) || scout_rid_names(now)) scout_open_page(SCOUT_REMOTE_ID);
            scout.dirty = true;
        } else if (swipe == SCOUT_SWIPE_LEFT && scout.page != SCOUT_MENU) {
            /* Back swipe = a tap on the Back button, so each page's own back handling applies. */
            x = 30;
            y = 20;
            down = true;
            scout.touching = false;
        } else if ((swipe == SCOUT_SWIPE_UP || swipe == SCOUT_SWIPE_DOWN) && scout.page == SCOUT_SIGNAL_LOG &&
                   scout.log_selection >= 0) {
            const int delta = abs(scout_swipe_dy) / 18 > 0 ? abs(scout_swipe_dy) / 18 : 1;
            if (swipe == SCOUT_SWIPE_UP) scout.log_detail_scroll += delta;
            else scout.log_detail_scroll = scout.log_detail_scroll > delta ? scout.log_detail_scroll - delta : 0;
            scout.dirty = true;
        } else if ((swipe == SCOUT_SWIPE_UP || swipe == SCOUT_SWIPE_DOWN) && scout.page == SCOUT_SIGNAL_LOG &&
                   scout.log_selection < 0 && !scout.log_clear_confirm &&
                   scout_log_scroll((int)scout.log_page, (int)scout.log_row_count, SCOUT_LOG_LIST_ROWS(cyd_height()),
                                    abs(scout_swipe_dy) / SCOUT_LOG_ROW_H > 0 ? abs(scout_swipe_dy) / SCOUT_LOG_ROW_H : 1,
                                    swipe == SCOUT_SWIPE_UP) != (int)scout.log_page) {
            /* Signal Log: a drag scrolls the entries with the finger (up = later entries); at an end it changes page. */
            scout.log_page = (unsigned)scout_log_scroll((int)scout.log_page, (int)scout.log_row_count, SCOUT_LOG_LIST_ROWS(cyd_height()),
                                    abs(scout_swipe_dy) / SCOUT_LOG_ROW_H > 0 ? abs(scout_swipe_dy) / SCOUT_LOG_ROW_H : 1,
                                    swipe == SCOUT_SWIPE_UP);
            scout.dirty = true;
#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        } else if ((swipe == SCOUT_SWIPE_UP || swipe == SCOUT_SWIPE_DOWN) && !scout.tuner_open &&
                   scout_setup_page == scout.page && scout_setup_total > scout_setup_fit &&
                   (scout.page == SCOUT_SETTINGS || scout.page == SCOUT_DISPLAY || scout.page == SCOUT_ALERTS ||
                    scout.page == SCOUT_SIGNAL_SETTINGS || scout.page == SCOUT_CLOCK || scout.page == SCOUT_BATTERY ||
                    scout.page == SCOUT_SIGNAL_CAL)) {
            /* Watch setup list longer than the glass: drag scrolls rows (finger up = later rows). */
            const unsigned step = abs(scout_swipe_dy) / WATCH_ROW_PITCH > 0 ? (unsigned)(abs(scout_swipe_dy) / WATCH_ROW_PITCH) : 1u;
            const unsigned max_scroll = scout_setup_total - scout_setup_fit;
            if (swipe == SCOUT_SWIPE_UP) scout_setup_scroll = scout_setup_scroll + step > max_scroll ? max_scroll : scout_setup_scroll + step;
            else scout_setup_scroll = scout_setup_scroll > step ? scout_setup_scroll - step : 0;
            scout.dirty = true;
#endif
        } else if ((swipe == SCOUT_SWIPE_UP || swipe == SCOUT_SWIPE_DOWN) && !scout.tuner_open) {
            scout_full_set(SCOUT_FULL_NONE);
            scout_cycle_page(swipe == SCOUT_SWIPE_UP);   /* up: next page, down: previous */
        }
    }
    if (down && !scout.touching && scout.tuner_open) {
        scout_tuner_input(x, y);
    } else if (down && !scout.touching && (scout.page == SCOUT_REMOTE_ID || (scout.page==SCOUT_SIGNAL_LOG && scout_rid_detail_open)) &&
               scout_remote_id_input(x,y,esp_timer_get_time())) {
        /* Remote ID list or detail action consumed the tap. */
    } else if (down && !scout.touching && scout.page == SCOUT_ALERTS) {
        scout_alerts_input(x,y);
    } else if (down && !scout.touching && (scout.page == SCOUT_SETTINGS || scout.page == SCOUT_DISPLAY ||
                                          scout.page == SCOUT_SIGNAL_SETTINGS || scout.page == SCOUT_BATTERY || scout.page == SCOUT_CLOCK)) {
        scout_settings_input(x,y);   /* scout_alerts.h: the Settings hub and its pages */
    } else if (down && !scout.touching && scout.page == SCOUT_MENU && scout_battery_present && y < 34 && x >= cyd_width() - 80) {
        scout_open_page(SCOUT_BATTERY);   /* the charge in the corner */
        scout.dirty = true;
    } else if (down && !scout.touching && scout.page == SCOUT_SPECTRUM && scout.spectrum_valid &&
               y >= SCOUT_SPEC_Y + (cyd_landscape() ? 42 : 60) + 16 && y < SCOUT_SPEC_Y + (cyd_landscape() ? 42 : 60) + 35) {
        /* A18 Track: a tap on the Peak readout row tracks that peak (the picked one, else the strongest); again stops. */
        if (scout_hunt_active()) scout_hunt_stop();
        else {
            int bin = scout.spectrum_pick;
            if (bin < 0) { bin = 0; for (int i = 1; i < SCOUT_SPEC_W; i++) if (scout.spectrum_plot[i] > scout.spectrum_plot[bin]) bin = i; }
            scout_hunt_start(0, scout.spectrum_plot[bin], esp_timer_get_time());
            scout_hunt.bin = (uint16_t)bin;
            scout.spectrum_pick = (int16_t)bin;   /* the Peak readout shows the tracked frequency */
            printf("SCOUT TRACK start bin=%d\n", bin);
        }
        scout.dirty = true;
    } else if (down && !scout.touching && scout.page == SCOUT_SPECTRUM && y >= SCOUT_BUTTON_Y && y < SCOUT_BUTTON_Y + SCOUT_BUTTON_H) {
        /* Hold | Next | band. Next steps up the band to the next peak, then back to following the strongest. */
        const int third = (cyd_width() - 24 - 12) / 3, b = (x - 12) / (third + 6);
        if (b <= 0) scout_navigation_action(SCOUT_NAV_LEFT);
        else if (b >= 2) scout_navigation_action(SCOUT_NAV_RIGHT);
        else if (scout.spectrum_valid) {
            int from = scout.spectrum_pick;
            if (from < 0) {
                from = 0;
                for (int i = 1; i < SCOUT_SPEC_W; i++) if (scout.spectrum_plot[i] > scout.spectrum_plot[from]) from = i;
            }
            const int next = scout_peak_next(scout.spectrum_plot, SCOUT_SPEC_W, from, 1);
            /* Past the top: the lowest peak, unless that is the strongest, which is where Next started. */
            const int wrap = next >= 0 ? next : scout_peak_next(scout.spectrum_plot, SCOUT_SPEC_W, -1, 1);
            scout.spectrum_pick = (int16_t)(scout.spectrum_pick >= 0 && next < 0 ? -1 : wrap);
            if (scout_hunt_active()) {   /* tracking: Next moves it; back at "strongest" it stops */
                if (scout.spectrum_pick < 0) scout_hunt_stop();
                else { scout_hunt_start(0, scout.spectrum_plot[scout.spectrum_pick], esp_timer_get_time()); scout_hunt.bin = (uint16_t)scout.spectrum_pick; }
            }
        }
        scout.dirty = true;
    } else if (down && !scout.touching && scout.page == SCOUT_SCAN_PAGE && scout_log_button_hit(x, y)) {
        scout_manual_log_tap(esp_timer_get_time());
    } else if (down && !scout.touching && scout.page == SCOUT_SIGNAL_LOG) {
        scout_log_input(x,y);
    } else if (down && !scout.touching && scout.page == SCOUT_SIGNAL_CAL) {
        scout_cal_input(x,y);
    } else if (down && !scout.touching && scout.page == SCOUT_SCAN_PAGE &&
        (scout_full_view || (scout.video_live && y >= SCOUT_VIDEO_Y && y < SCOUT_VIDEO_Y + SCOUT_VIDEO_H))) {
        scout_full_set(scout_full_view ? SCOUT_FULL_NONE : SCOUT_FULL_VIDEO);   /* video tap: full video; any full view: back */
    } else if (down && !scout.touching) {
        const bool single = scout.page == SCOUT_SCAN_PAGE && scout_single_scan_action();
        const int action = single && x >= 12 && x < cyd_width() - 12 &&
                           y >= SCOUT_SCAN_BUTTON_Y(cyd_landscape()) && y < SCOUT_SCAN_BUTTON_Y(cyd_landscape()) + SCOUT_SCAN_BUTTON_H(cyd_landscape())
            ? SCOUT_NAV_LEFT : scout_navigation(scout.page, x, y, cyd_landscape());
        const unsigned card = action == SCOUT_NAV_HOME_ANALOG ? CYD_SIGNAL_ANALOG : action == SCOUT_NAV_HOME_DIGITAL ? CYD_SIGNAL_DIGITAL :
                              action == SCOUT_NAV_CONTROL ? CYD_SIGNAL_CONTROL : action == SCOUT_NAV_REMOTE_ID ? CYD_SIGNAL_REMOTE_ID : 0;
        if (scout.page == SCOUT_MENU && card && scout_tap_held_us >= SCOUT_FRIEND_HOLD_US) {
            scout_friend_card(card, esp_timer_get_time());
        } else if (action == SCOUT_NAV_SCAN_DISPLAY && scout.page == SCOUT_SCAN_PAGE) {
            /* Sweep / waterfall strip: a double tap opens it full screen; a single tap (known once
             * no second one follows) switches sweep <-> waterfall, below. */
            const int64_t now = esp_timer_get_time();
            if (scout_plot_tap_at && now - scout_plot_tap_at < SCOUT_DOUBLE_TAP_US) {
                scout_plot_tap_at = 0;
                scout_full_set(scout.scan_waterfall ? SCOUT_FULL_WATERFALL : SCOUT_FULL_SWEEP);
            } else scout_plot_tap_at = now;
        } else if (action == SCOUT_NAV_BENCH && scout.page == SCOUT_MENU) {
            scout_open_page(SCOUT_ALERTS);   /* the menu's Composite tool slot is now Alerts */
            scout.dirty = true;
        } else if (action == SCOUT_NAV_LED_TEST) {   /* the former LED / Sound slot: Alerts | Opacity */
            const int left = cyd_landscape() ? cyd_width() / 2 + 6 : 16;
            const int span = cyd_landscape() ? (cyd_width() - 44) / 2 : cyd_width() - 32;
            if (x >= left + span / 2) scout_cycle_opacity();
            else {
                scout_open_page(SCOUT_ALERTS);
                scout.dirty = true;
            }
        } else
        if (action == SCOUT_NAV_LED_TEST) {
            /* The former Test LED button is split: LED on/off left, Sound on/off right. */
            const int left = cyd_landscape() ? cyd_width() / 2 + 6 : 16;
            const int span = cyd_landscape() ? (cyd_width() - 44) / 2 : cyd_width() - 32;
            scout_toggle_indicator(x >= left + span / 2);
        } else if (action == SCOUT_NAV_ORIENTATION) {
            /* The orientation row: Portrait / Landscape, or the Flip button at its right end. */
            if (x >= cyd_width() - 16 - SCOUT_FLIP_W) scout_apply_orientation(cyd_landscape(), !cyd_flipped());
            else scout_apply_orientation(!cyd_landscape(), cyd_flipped());
        } else scout_navigation_action(action);
    }
    scout.touching = down;
    bool boot = cyd_boot_pressed();
#if SCOUT_BOOT_NAVIGATION
    const int64_t now = esp_timer_get_time();
    {
        static int64_t boot_at;
        static bool boot_mid, boot_long;
        if (boot && !scout.boot_down) {
            boot_at = now;
            boot_mid = boot_long = scout_wake();
        }
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
        /* BOOT: short tap cycles; 0.7 s hold commits (open Settings, Enter a Settings
         * hub row, or activate the highlighted setup-page row). GPIO0 is Back
         * inside Settings, so 2 s BOOT Back is only used outside the setup tree. */
        {
            const bool in_setup = scout.page == SCOUT_SETTINGS || scout.page == SCOUT_DISPLAY ||
                scout.page == SCOUT_ALERTS || scout.page == SCOUT_SIGNAL_SETTINGS ||
                scout.page == SCOUT_SIGNAL_CAL || scout.page == SCOUT_CLOCK ||
                scout.page == SCOUT_BATTERY;
            const bool setup_list = scout.page == SCOUT_DISPLAY || scout.page == SCOUT_ALERTS ||
                scout.page == SCOUT_SIGNAL_SETTINGS || scout.page == SCOUT_CLOCK ||
                scout.page == SCOUT_BATTERY || scout.page == SCOUT_SIGNAL_CAL;
            if (boot && !boot_mid && now - boot_at >= SCOUT_BOOT_HOLD_US) {
                boot_mid = true;
                if (setup_list) scout_setup_activate_focus();
                else scout_boot_action(false);   /* hub Enter, or open Settings */
            }
            if (boot && !boot_long && now - boot_at >= SCOUT_BOOT_LONG_US) {
                boot_long = true;
                if (!boot_mid && !in_setup) scout_boot_action(true);
            }
            if (!boot && scout.boot_down && !boot_mid && !boot_long &&
                now - boot_at >= SCOUT_BOOT_DEBOUNCE_US) {
                if (setup_list) scout_setup_cycle_focus();
                else scout_boot_next();           /* pages / Settings hub rows */
            }
        }
#else
        /* Other button-only boards: long hold while pressed; short/medium on release. */
        if (boot && !boot_long && now - boot_at >= SCOUT_BOOT_LONG_US) {
            boot_long = true;
            scout_boot_action(true);
        }
        if (!boot && scout.boot_down && !boot_long) {
            const int64_t held = now - boot_at;
            if (held >= SCOUT_BOOT_HOLD_US) scout_boot_action(false);
            else if (held >= SCOUT_BOOT_DEBOUNCE_US) scout_boot_next();
        }
#endif
#if CONFIG_CYD_C5_ENCODER
        scout_wheel_input(now);
#endif
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
        /* GPIO0 screen button: Back only inside Settings (hub or sub-pages). */
        {
            static bool side_down;
            static int64_t side_at;
            const bool side = cyd_alert_button();
            const bool in_setup = scout.page == SCOUT_SETTINGS || scout.page == SCOUT_DISPLAY ||
                scout.page == SCOUT_ALERTS || scout.page == SCOUT_SIGNAL_SETTINGS ||
                scout.page == SCOUT_SIGNAL_CAL || scout.page == SCOUT_CLOCK ||
                scout.page == SCOUT_BATTERY;
            if (in_setup) {
                if (side && !side_down) {
                    side_at = now;
                    (void)scout_wake();
                } else if (!side && side_down && now - side_at >= SCOUT_BOOT_DEBOUNCE_US) {
                    scout_haptic();
                    if (scout.page == SCOUT_SIGNAL_CAL && scout.cal.tool != SCOUT_CAL_MENU) {
                        if (scout.cal.tool == SCOUT_CAL_RID) scout_rid_stop();
                        scout_cal_clear();
                        scout_setup_focus = 0;
                        scout.dirty = true;
                    } else {
                        scout_open_page(scout.page == SCOUT_SETTINGS ? SCOUT_MENU : SCOUT_SETTINGS);
                        scout.dirty = true;
                    }
                }
                side_down = side;
            } else {
                side_down = false;
                scout_main_button(side, now);
            }
        }
#else
        scout_main_button(cyd_alert_button(), now);
#endif
    }
#else
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
    /* Spectrum-only dongle: short BOOT = screen/mute/Zero; ~0.7 s hold = 2.4/5.8 band. */
    {
        static int64_t dongle_boot_at;
        static bool dongle_band_armed;
        const int64_t now_boot = esp_timer_get_time();
        if (boot && !scout.boot_down) {
            dongle_boot_at = now_boot;
            dongle_band_armed = false;
            (void)scout_wake();
        }
        if (boot && !dongle_band_armed && now_boot - dongle_boot_at >= 700000LL) {
            dongle_band_armed = true;
            scout.spectrum_24 = !scout.spectrum_24;
            scout.spectrum_valid = false;
            scout.spectrum_held = false;
            scout.spectrum_ever = (scout_peak_t){0};
            scout.spectrum_pick = -1;
            scout.waterfall_head = scout.waterfall_count = 0;
            scout.dirty = true;
        }
        if (!dongle_band_armed)
            scout_main_button(boot || cyd_alert_button(), now_boot);
        else
            scout_main_button(cyd_alert_button(), now_boot);
        if (!boot) dongle_band_armed = false;
    }
#else
    scout_main_button(boot || cyd_alert_button(), esp_timer_get_time());
#endif
#endif
    scout_back_button_input(esp_timer_get_time());
    scout.boot_down = boot;
}
static int scout_corner_inset(int radius, int row) {
    int inset = radius;
    while (inset > 0 && (radius - inset) * (radius - inset) +
           (radius - row - 1) * (radius - row - 1) <= radius * radius) inset--;
    return inset + 1;
}

static void scout_round(int x, int y, int w, int h, int radius, uint16_t colour) {
    cyd_fill(x, y + radius, w, h - 2 * radius, colour);
    for (int row = 0; row < radius; row++) {
        int inset = scout_corner_inset(radius, row);
        cyd_hline(x + inset, y + row, w - 2 * inset, colour);
        cyd_hline(x + inset, y + h - row - 1, w - 2 * inset, colour);
    }
}
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* Paint over pixels outside the panel's 4-R5 mm AA (~43 px). */
static void scout_watch_mask_corners(void) {
    const int R = WATCH_PANEL_R;
    const uint16_t ink = CYD_RGB(0, 0, 0);
    for (int row = 0; row < R; ++row) {
        const int inset = scout_corner_inset(R, row);
        if (inset <= 0) continue;
        cyd_hline(0, row, inset, ink);
        cyd_hline(CYD_W - inset, row, inset, ink);
        cyd_hline(0, CYD_H - 1 - row, inset, ink);
        cyd_hline(CYD_W - inset, CYD_H - 1 - row, inset, ink);
    }
}
#endif
static void scout_center(int x, int y, int width, const char *text, uint16_t fg, uint16_t bg) {
    cyd_label(x + (width - cyd_label_width(text, CYD_FONT_UI)) / 2, y, text, fg, bg, CYD_FONT_UI);
}

/* Boards without touch have no working Back button, and the title takes its place.
 * Narrow panels (172 px) stack text over more lines instead of sharing one. */
#define SCOUT_TOUCH (CYD_PIN_TP_IRQ >= 0)
#define SCOUT_TITLE_X (SCOUT_TOUCH ? 78 : 12)   /* SCOUT_NARROW / SCOUT_SHORT: scout_layout.h */
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
static void scout_watch_action(int x, int y, int w, int h, const char *label, uint16_t fill, uint16_t ink) {
    cyd_watch_box(x, y, w, h, fill, WATCH_STROKE);
    scout_center(x, y + (h - 15) / 2, w, label, ink, fill);
}
#endif
static void scout_back_button(uint16_t button, uint16_t fg) {
    if (!SCOUT_TOUCH) return;
    scout_round(8,6,58,28,7,button);
    scout_center(8,11,58,"Back",fg,button);
}
/* The UI font when the text fits in max_px, otherwise the small font. */
static cyd_font_t scout_fit_font(const char *text, int max_px) {
    return cyd_label_width(text, CYD_FONT_UI) <= max_px ? CYD_FONT_UI : CYD_FONT_SMALL;
}

typedef struct {
    int x, y;
    const char *text;
    uint16_t color;
    cyd_font_t font;
} scout_bg_label_t;

static void scout_labels_row(uint16_t *row, int x, int y, int width,
                             const scout_bg_label_t *labels, size_t count) {
    for (size_t i = 0; i < count; i++)
        cyd_label_overlay_row(row, x, y, width, labels[i].x, labels[i].y,
                              labels[i].text, labels[i].color, labels[i].font);
}

static bool scout_title_painted;   /* the title bar was painted over: the threat readout goes back on top */
static void scout_strip(int from, int to, uint16_t bg, bool wallpaper,
                        const scout_bg_label_t *labels, size_t count) {
    const int width = cyd_width(), height = cyd_height();
    if (from < 36 && to > 4) scout_title_painted = true;
    uint16_t *band = cyd_band();
    for (int y = from; y < to; y += CYD_BAND_LINES) {
        int rows = to - y < CYD_BAND_LINES ? to - y : CYD_BAND_LINES;
        for (int r = 0; r < rows; r++) {
            uint16_t *row = band + r * width;
            if (wallpaper) cyd_wallpaper_row(row, width, height, y + r);
            else for (int x = 0; x < width; x++) row[x] = bg;
            scout_labels_row(row, 0, y + r, width, labels, count);
        }
        cyd_blit(0, y, width, rows, band);
    }
}
static void scout_background(int from, int to, uint16_t bg,
                             const scout_bg_label_t *labels, size_t count) {
    scout_strip(from, to, bg, scout_wallpaper_visible(), labels, count);
}

static void scout_pill(int x, int y, int width, int height, uint16_t color,
                       const scout_bg_label_t *labels, size_t count) {
    uint16_t *row = cyd_band();
    for (int r = 0; r < height; r++) {
        int edge = r < height - 1 - r ? r : height - 1 - r;
        int inset = edge < 8 ? scout_corner_inset(8, edge) : 0;
        int span = width - 2 * inset;
        for (int i = 0; i < span; i++) row[i] = color;
        scout_labels_row(row, x + inset, y + r, span, labels, count);
        cyd_blit(x + inset, y + r, span, 1, row);
    }
}

static int scout_marker_x(int width) {
    int bin = scout_frequency_x((int)scout_current_channel().mhz * 1000);
    return (bin * (width - 1) + (SCOUT_SPEC_W - 1) / 2) / (SCOUT_SPEC_W - 1);
}
static void scout_plot_label(uint16_t *row, int y, int width, const char *view) {
    if (!view || y < 3 || y >= 21) return;
    const int box = cyd_label_width(view, CYD_FONT_SMALL) + 10;
    const int left = width - box - 3, line = y - 3;
    const int edge = line < 17 - line ? line : 17 - line;
    const int inset = edge < 4 ? scout_corner_inset(4, edge) : 0;
    for (int x = left + inset; x < left + box - inset; x++) row[x] = CYD_RGB(27,38,54);
    cyd_label_overlay_row(row, 0, y, width, left + 5, 5, view, CYD_WHITE, CYD_FONT_SMALL);
}
static void scout_spectrum_draw_at(int X, int Y, int W, int H, const char *view) {
    const uint16_t bg = CYD_RGB(10,14,20), grid = CYD_RGB(25,36,49);
    const uint16_t trace = scout_page_accent(), fill = scout_tint(CYD_RGB(10,14,20), trace, 70);   /* teal off the signal pages */
    uint16_t top[CYD_MAX_W];   /* 16 bit: a full-screen portrait sweep is 280 rows */
    const int marker = scout_marker_x(W);
    /* Spectrum page: a dashed orange line where the strongest signal so far was. */
    const int ever = scout.page == SCOUT_SPECTRUM && scout.spectrum_ever.valid ? scout.spectrum_ever.bin * W / SCOUT_SPEC_W : -1;
    const int pick = scout.page == SCOUT_SPECTRUM && scout.spectrum_pick >= 0 ? scout.spectrum_pick * W / SCOUT_SPEC_W : -1;
    for (int x = 0; x < W; x++) {
        int bin = x * SCOUT_SPEC_W / W;
        int32_t value = scout.spectrum_plot[bin];
        int row = H - 1 - (value - scout.floor_est + 500) * (H - 1) / 6000;
        top[x] = !scout.spectrum_valid || value == INT16_MIN ? UINT16_MAX :
                 row < 0 ? 0 : row >= H ? H - 1 : row;
    }
    uint16_t *pixels = cyd_band();
    for (int r0 = 0; r0 < H; r0 += CYD_BAND_LINES) {
        int rows = H - r0 < CYD_BAND_LINES ? H - r0 : CYD_BAND_LINES;
        for (int r = 0; r < rows; r++) {
            int y = r0 + r;
            uint16_t *row = pixels + r * W;
            for (int x = 0; x < W; x++) {
                uint16_t color = y % 12 == 0 || x == W/2 ? grid : bg;
                if (top[x] != UINT16_MAX) {
                    if (y > top[x]) color = fill;
                    if (y == top[x] || (x && top[x-1] != UINT16_MAX && ((y > top[x] && y <= top[x-1]) ||
                        (y < top[x] && y >= top[x-1])))) color = trace;
                }
                if (view && x == marker && y%4<2) color=CYD_RGB(255,192,96);
                if (x == ever && y%4>=2) color=CYD_RGB(255,120,0);
                if (x == pick && y%4<2) color=CYD_RGB(238,243,250);   /* the peak picked with < > */
                row[x] = color;
            }
            scout_plot_label(row, y, W, view);
        }
        cyd_blit(X, Y + r0, W, rows, pixels);
    }
}
static void scout_spectrum_draw(int H, const char *view) {
    scout_spectrum_draw_at(SCOUT_SPEC_X, SCOUT_SPEC_Y, cyd_width() - 2 * SCOUT_SPEC_X, H, view);
}
static void scout_waterfall_draw_at(int x0, int y, int width, int height, const char *view) {
    const int marker = scout_marker_x(width);
    const int history = height < SCOUT_WATERFALL_ROWS ? height : SCOUT_WATERFALL_ROWS;
    uint16_t *pixels = cyd_band();
    for (int top = 0; top < height; top += CYD_BAND_LINES) {
        const int rows = height - top < CYD_BAND_LINES ? height - top : CYD_BAND_LINES;
        for (int r = 0; r < rows; r++) {
            const unsigned age = (top + r) * history / height;
            const unsigned index = (scout.waterfall_head + SCOUT_WATERFALL_ROWS - 1 - age) % SCOUT_WATERFALL_ROWS;
            const uint8_t *values = scout.waterfall && age < scout.waterfall_count ?
                scout.waterfall + index * SCOUT_SPEC_W : NULL;
            for (int x = 0; x < width; x++) {
                const unsigned value = values ? values[x * SCOUT_SPEC_W / width] : 0;
                pixels[r * width + x] = view && x == marker && (top + r) % 4 < 2 ?
                    CYD_RGB(255,192,96) : CYD_RGB(6+value/2, 12+value*3/4, 22+value/2);
            }
            scout_plot_label(pixels + r * width, top + r, width, view);
        }
        cyd_blit(x0, y + top, width, rows, pixels);
    }
}
static void scout_waterfall_draw(int y, int height, const char *view) {
    scout_waterfall_draw_at(SCOUT_SPEC_X, y, cyd_width() - 2 * SCOUT_SPEC_X, height, view);
}
static void scout_draw_scan_plot(void) {
    if (scout_full_view >= SCOUT_FULL_WATERFALL) {   /* the whole screen: waterfall or band sweep */
        if (scout_full_view == SCOUT_FULL_WATERFALL) scout_waterfall_draw_at(0, 0, cyd_width(), cyd_height(), "Waterfall");
        else scout_spectrum_draw_at(0, 0, cyd_width(), cyd_height(), "Sweep");
        scout.scan_plot_dirty = false;
        return;
    }
    if (scout.video_full || SCOUT_SHORT) return;   /* short screens give its rows to the video */
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (!cyd_landscape()) {
        const int x = WATCH_CONTENT_X, y = SCOUT_SCAN_PLOT_Y(false);
        const int w = WATCH_CONTENT_W, h = SCOUT_SCAN_PLOT_H(false);
        cyd_watch_box(x, y, w, h, WATCH_LANE_BG, WATCH_STROKE);
        if (scout.scan_waterfall) scout_waterfall_draw_at(x + 2, y + 2, w - 4, h - 4, NULL);
        else scout_spectrum_draw_at(x + 2, y + 2, w - 4, h - 4, NULL);
        scout.scan_plot_dirty = false;
        return;
    }
#endif
    if (scout.scan_waterfall) scout_waterfall_draw(SCOUT_SPEC_Y, SCOUT_SPEC_H, "Waterfall");
    else scout_spectrum_draw(SCOUT_SPEC_H, "Sweep");
    scout.scan_plot_dirty = false;
}
#if defined(SCOUT_RUST_CORE)
static bool scout_cal_analog_sync(unsigned mhz) {
    const unsigned saved_freq = frequency_mhz, saved_mode = rx_channel_mode;
    const int saved_filter = rx_analog_filter;
    frequency_mhz = mhz;
    rx_channel_mode = rx_bandwidth_phy_mode(20);
    rx_analog_filter = rx_bandwidth_dcap(20);
    rx_ready = false;
    prepare_rx();
    bool analog = false;
    for (unsigned i = 0; i < 2 && !analog; ++i) {
        uint32_t elapsed;
        if (!fast_capture(FPV_SAMPLES,2,&elapsed)) {
            const fpv_evidence_t e = fpv_detect(DUMP_BUF,scout.bins);
            analog = e.h_pairs >= 4 || e.v_pairs >= 2;
        }
    }
    frequency_mhz = saved_freq;
    rx_channel_mode = saved_mode;
    rx_analog_filter = saved_filter;
    rx_ready = false;
    prepare_rx();
    return analog;
}

static void scout_rf_probe(unsigned centre) {
    const bool cal_digital = scout.page == SCOUT_SIGNAL_CAL && scout.cal.tool == SCOUT_CAL_DIGITAL &&
                             scout.cal.stage == SCOUT_CAL_CHECK;
    if (!cal_digital && scout.page != SCOUT_MENU && (scout.page != SCOUT_SCAN_PAGE || scout.comparing ||
        scout.scan.mode != FPV_SCAN || scout.candidate_count)) return;

    scout_rf_shape_t shape;
    scout_rf_shape(spec_bins, &shape);
    if (!shape.width_khz) return;
    const int estimate = (int)centre * 1000 + shape.offset_khz;
    const unsigned mhz = (estimate + 500) / 1000;
    if (cal_digital && !scout_cal_peak_rise(scout.cal.quiet_plot,scout.spectrum_work,
        scout_frequency_x((int)mhz*1000-3000),scout_frequency_x((int)mhz*1000+3000))) return;
    if (mhz < 5650 || mhz > 5925) return;
    if (scout.manual) {
        const unsigned tuned = scout_current_channel().mhz;
        const unsigned distance_khz = (tuned > mhz ? tuned - mhz : mhz - tuned) * 1000;
        if (distance_khz > shape.width_khz / 2 + 1500) return;
    }
    // Reject LO-centred noise for generic energy. A bursty/hopping waveform may
    // move or fall silent between these spectra; only a valid timing lock can rescue it.
    const unsigned shifted = (int)centre + (shape.offset_khz < 0 ? -8 : 8);
    frequency_mhz = shifted;
    rx_ready = false;
    prepare_rx();
    uint32_t elapsed;
    scout_rf_shape_t check = {0};
    for (unsigned attempt = 0; attempt < 2 && !check.width_khz; ++attempt) {
        if (spec_compute(1, 256, 16, spec_bins, &elapsed)) return;
        scout_rf_shape(spec_bins, &check);
    }
    const int confirmed = check.width_khz ? (int)shifted * 1000 + check.offset_khz : estimate;
    const bool stable_centre = check.width_khz && abs(estimate - confirmed) <= 3500;

    const unsigned refined_mhz = (unsigned)((confirmed + 500) / 1000);
    if (refined_mhz < 5650 || refined_mhz > 5925) return;
    const uint32_t width_khz = check.width_khz > shape.width_khz ? check.width_khz : shape.width_khz;
    const uint32_t contrast = check.contrast > shape.contrast ? check.contrast : shape.contrast;

    uint32_t profiles = 0;
    if (refined_mhz >= 5725 && refined_mhz <= 5850 && width_khz >= 5000) profiles |= SCOUT_TIMING_O4 | SCOUT_TIMING_DJI_15;
    if (refined_mhz >= 5650 && refined_mhz <= 5925 && width_khz >= 14000 && width_khz <= 24000)
        profiles |= SCOUT_TIMING_AVATAR;

    uint8_t kind = SCOUT_RF_UNKNOWN;
    if (profiles) {
        if (!cal_digital) scout_digital_probes++;
        /* Center the candidate at DC so 10 MHz DJI O2/O3 links sit cleanly inside the filter passband,
         * and try up to 4 short 409 us captures (~1.6 ms) to span TDD uplink/idle slots. */
        frequency_mhz = refined_mhz;
        rx_ready = false;
        prepare_rx();
        for (unsigned attempt = 0; attempt < 4 && kind == SCOUT_RF_UNKNOWN; ++attempt) {
            if (fast_capture(FPV_SAMPLES, 1, &elapsed)) break;
            const uint32_t match = scout_rf_timing(DUMP_BUF, FPV_SAMPLES, profiles, NULL);
            if (match == SCOUT_TIMING_O4) kind = SCOUT_RF_O4;
            if (match == SCOUT_TIMING_AVATAR) kind = SCOUT_RF_AVATAR;
            if (match == SCOUT_TIMING_DJI_15) kind = SCOUT_RF_DJI;
        }
    }
    if (!stable_centre && kind == SCOUT_RF_UNKNOWN) return;
    if (!cal_digital && kind > SCOUT_RF_UNKNOWN) {
        scout_digital_timing_hits++;
        if (!stable_centre) scout_digital_unstable++;
    }
    /* An analog FPV transmitter is wide enough to pass for a digital one: drop a hit on top of a known
     * analog channel, and an unconfirmed one (no known timing) that carries analog sync. */
    if (scout.all.analog_at && esp_timer_get_time() - scout.all.analog_at < SCOUT_ALL_ANALOG_AGE_US &&
        abs((int)scout_channels[scout.all.analog_channel].mhz - (int)refined_mhz) <= 25) return;
    if (kind == SCOUT_RF_UNKNOWN && scout_cal_analog_sync(refined_mhz)) return;
    if (!cal_digital)
        scout_smartaudio_digital(refined_mhz,contrast,scout_occupancy_digital_pass,esp_timer_get_time());
    const bool menu = scout.page == SCOUT_MENU;
    const scout_rf_hit_t hit = {refined_mhz, width_khz, contrast, kind};
    scout_rf_hit_t *best = menu ? &scout.all.digital.best : &scout.digital.best;
    /* Zeroed signals stay off the menu, and never hide another one on the scanner page. */
    const int64_t probed = esp_timer_get_time();
    const bool friendly = !cal_digital && (scout_friendly_analog_near(refined_mhz,probed) ||
                          scout_friendly(CYD_SIGNAL_DIGITAL,refined_mhz,scout_digital_level(&hit),probed));
    if (friendly && (menu || best->kind)) return;
    if (!cal_digital && !friendly) {
        scout_digital_hit_at = probed;
        scout_digital_hit_mhz = refined_mhz;
        scout_digital_hit_kind = kind;
    }
    const bool replace = best->kind && !friendly && !cal_digital &&
                         scout_friendly(CYD_SIGNAL_DIGITAL,best->mhz,scout_digital_level(best),probed);
    const bool named = kind > SCOUT_RF_UNKNOWN, best_named = best->kind > SCOUT_RF_UNKNOWN;
    if (replace || (named && !best_named) || (named == best_named && contrast > best->contrast)) *best = hit;
}
#endif
static void scout_jamming_step(const int16_t *plot, unsigned n, int64_t now);   /* scout_alerts.h */
static void scout_spectrum_step(int64_t now) {
    scout.spectrum_tick=now;
    if (!scout.spectrum_step) for(unsigned x=0;x<SCOUT_SPEC_W;x++) scout.spectrum_work[x]=INT16_MIN;
    unsigned saved_freq=frequency_mhz, saved_mode=rx_channel_mode;
    int saved_filter=rx_analog_filter;
    const bool band24 = scout.page == SCOUT_CONTROL || (scout.page == SCOUT_SPECTRUM && scout.spectrum_24) ||
                        (scout.page == SCOUT_SIGNAL_CAL && scout.cal.tool == SCOUT_CAL_CONTROL);
    const unsigned low = band24 ? SCOUT_BAND_24_LOW : SCOUT_BAND_LOW;
    const unsigned high = band24 ? SCOUT_BAND_24_HIGH : SCOUT_BAND_HIGH;
    const unsigned chunks = (high - low + SCOUT_SWEEP_KEEP - 1) / SCOUT_SWEEP_KEEP;
    unsigned centre=low+SCOUT_SWEEP_KEEP/2+scout.spectrum_step*SCOUT_SWEEP_KEEP;
    frequency_mhz=centre; rx_channel_mode=rx_bandwidth_phy_mode(40);
    rx_analog_filter=rx_bandwidth_dcap(40); rx_ready=false; prepare_rx();
    uint32_t elapsed;
    const char *err=spec_compute(1,256,8,spec_bins,&elapsed);
    if (err && scout.page == SCOUT_SIGNAL_CAL) scout.cal.baseline_error = true;
    if (!err && band24) {
        const int bandwidth = (SCOUT_BAND_24_HIGH - SCOUT_BAND_24_LOW) * 1000;
        for (int j = 32; j < 224; j++) {
            int khz = (int)centre * 1000 + (j - 128) * 40000 / 256 - SCOUT_BAND_24_LOW * 1000;
            if (khz < 0 || khz > bandwidth) continue;
            int x = (khz * (SCOUT_SPEC_W - 1) + bandwidth / 2) / bandwidth;
            if (spec_bins[j] > scout.spectrum_work[x]) scout.spectrum_work[x] = spec_bins[j];
        }
    } else if (!err) {
        scout_spectrum_add(scout.spectrum_work,centre,spec_bins);
#if defined(SCOUT_RUST_CORE)
        scout_rf_probe(centre);
#endif
    }
    frequency_mhz=saved_freq; rx_channel_mode=saved_mode;
    rx_analog_filter=saved_filter; rx_ready=false; prepare_rx();
    if (++scout.spectrum_step>=chunks) {
        if (!band24) scout_occupancy_digital_pass++;
        memcpy(scout.spectrum_plot,scout.spectrum_work,sizeof(scout.spectrum_plot));
        int32_t floor=INT32_MAX;
        for(unsigned x=0;x<SCOUT_SPEC_W;x++)
            if(scout.spectrum_plot[x]!=INT16_MIN && scout.spectrum_plot[x]<floor) floor=scout.spectrum_plot[x];
        scout.spectrum_valid=floor!=INT32_MAX;
        scout.spectrum_updated=now;
        if(scout.spectrum_valid) scout.floor_est=floor;
        if(scout.page==SCOUT_SPECTRUM) scout_peak_update(&scout.spectrum_ever,scout.spectrum_plot,SCOUT_SPEC_W);
        if(scout.page==SCOUT_SPECTRUM && scout_hunt_active() && scout.spectrum_plot[scout_hunt.bin]!=INT16_MIN)
            scout_hunt_update(scout.spectrum_plot[scout_hunt.bin],now);
        if(!band24 && scout.page!=SCOUT_SIGNAL_CAL) scout_jamming_step(scout.spectrum_plot,SCOUT_SPEC_W,now);
        scout.spectrum_step=0;
        if (scout.page == SCOUT_SIGNAL_CAL && scout.cal.tool == SCOUT_CAL_DIGITAL &&
            scout.cal.stage == SCOUT_CAL_CHECK) {
            scout_rf_finish_sweep(&scout.digital);
        } else if (scout.page == SCOUT_SCAN_PAGE || scout.page == SCOUT_MENU) {
            scout_rf_track_t *track = scout.page == SCOUT_MENU ? &scout.all.digital : &scout.digital;
            const scout_rf_hit_t observed = track->best;
            const scout_rf_hit_t before = track->shown;
            if (scout_rf_finish_sweep(track)) scout.dirty = true;
            const scout_rf_hit_t shown = track->shown;
            if (observed.kind && track->seen >= 2 && shown.kind)
                scout_log_record(scout_log_rf_kind(shown.kind), shown.mhz, observed.contrast / 100, now);
            if (!observed.kind && !shown.kind && before.kind)
                scout_log_lost(scout_log_rf_kind(before.kind), before.mhz, now);
        }
    }
}
static bool scout_update_spectrum(int64_t now) {
    const int64_t previous = scout.spectrum_updated;
    scout_spectrum_step(now);
    if (scout.spectrum_updated == previous) return false;
    if (scout.spectrum_valid && scout.waterfall) {
        uint8_t *row = scout.waterfall + scout.waterfall_head * SCOUT_SPEC_W;
        for (unsigned x = 0; x < SCOUT_SPEC_W; x++) {
            int32_t level = scout.spectrum_plot[x] == INT16_MIN ? 0 :
                (scout.spectrum_plot[x] - scout.floor_est) * 255 / 5000;
            row[x] = level < 0 ? 0 : level > 255 ? 255 : (uint8_t)level;
        }
        scout.waterfall_head = (scout.waterfall_head + 1) % SCOUT_WATERFALL_ROWS;
        if (scout.waterfall_count < SCOUT_WATERFALL_ROWS) scout.waterfall_count++;
    }
    return true;
}
static void scout_draw_scan_channel(bool sweeping) {
    if (scout_full_view) return;   /* no channel strip over a full-screen view */
    const int width = cyd_width();
    const uint16_t white = CYD_RGB(238,243,250), muted = CYD_RGB(145,161,182);
    const uint16_t backdrop = scout_tint(CYD_RGB(6,9,14), scout_page_accent(), 34);
    char frequency[24], progress[16];
    const scout_channel_t channel = scout_current_channel();
    const char *detail = scout.video_live ? (scout.video_pal ? "PAL" : "NTSC") : "Video";
    snprintf(frequency, sizeof(frequency), "%u MHz", channel.mhz);
    if (sweeping) {
        snprintf(progress, sizeof(progress), "%u/%u", scout.channel + 1, (unsigned)SCOUT_COUNT);
        detail = progress;
    }
    if (cyd_landscape()) {
        const int x = 72, pill_width = 118;
        char caption[32];
        snprintf(caption,sizeof(caption),"%s  /  %s",channel.name,detail);
        const scout_bg_label_t labels[] = {
            {x + (pill_width-cyd_label_width(frequency,CYD_FONT_UI))/2,5,frequency,white,CYD_FONT_UI},
            {x + (pill_width-cyd_label_width(caption,CYD_FONT_SMALL))/2,21,caption,muted,CYD_FONT_SMALL},
        };
        scout_pill(x,4,pill_width,32,backdrop,labels,sizeof(labels)/sizeof(labels[0]));
        return;
    }
    const int y = SCOUT_VIDEO_Y - 20;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    {
        char info[64];
        snprintf(info, sizeof(info), "%s / %s / %s", channel.name, frequency, detail);
        cyd_watch_box(WATCH_CONTENT_X, y, WATCH_CONTENT_W, 19, WATCH_LANE_BG, WATCH_STROKE);
        scout_center(WATCH_CONTENT_X, y + 2, WATCH_CONTENT_W, info, WATCH_DIM, WATCH_LANE_BG);
        return;
    }
#endif
    const scout_bg_label_t labels[] = {
        {12,y+1,channel.name,white,CYD_FONT_UI},
        {(width-cyd_label_width(frequency,CYD_FONT_UI))/2,y+1,frequency,white,CYD_FONT_UI},
        {width-12-cyd_label_width(detail,CYD_FONT_SMALL),y+3,detail,muted,CYD_FONT_SMALL},
    };
    scout_strip(y,SCOUT_VIDEO_Y,backdrop,false,labels,sizeof(labels)/sizeof(labels[0]));
}

/* Multi-card DRF-SR Bayesian fusion from currently active scanner observables (stack-only, zero static RAM). */
static bool scout_drfsr_classify_live(int64_t now, scout_drfsr_result_t *out) {
    scout_drfsr_scene_t scene;
    scout_drfsr_scene_init(&scene);
    if (scout.page == SCOUT_SCAN_PAGE && (scout.scan.mode == FPV_HIT || scout.scan.mode == FPV_LOCK)) {
        const unsigned mhz = scout_current_channel().mhz;
        if (!scout_friendly(CYD_SIGNAL_ANALOG, mhz, SCOUT_LEVEL_LIKELY, now)) {
            scene.analog_active = 1;
            scene.analog_mhz = (uint16_t)mhz;
        }
    } else if (scout.all.analog_at && now - scout.all.analog_at < SCOUT_ALL_ANALOG_AGE_US) {
        const unsigned mhz = scout_channels[scout.all.analog_channel].mhz;
        if (!scout_friendly(CYD_SIGNAL_ANALOG, mhz, SCOUT_LEVEL_LIKELY, now)) {
            scene.analog_active = 1;
            scene.analog_mhz = (uint16_t)mhz;
        }
    }
    const scout_rf_hit_t rf = scout.page == SCOUT_SCAN_PAGE ? scout.digital.shown : scout.all.digital.shown;
    if (rf.kind && rf.mhz && !scout_friendly(CYD_SIGNAL_DIGITAL, rf.mhz, scout_digital_level(&rf), now)) {
        scene.digital_active = 1;
        scene.digital_mhz = rf.mhz;
        scene.digital_width_khz = rf.width_khz;
        scene.digital_timing_flags = scout_drfsr_timing_for_kind(rf.kind);
    }
    const scout_control_t *c = &scout.control;
    if (c->elrs_hops >= 2 && now - c->elrs_at < SCOUT_CONTROL_AGE_US &&
        !scout_friendly(CYD_SIGNAL_CONTROL, 1, scout_control_level(c->elrs.dbfs), now)) {
        scene.control_active = 1;
        scene.control_elrs_sf = c->elrs_sf;
        scene.control_mhz = c->elrs_mhz ? c->elrs_mhz : 2440;
    }
    if (c->link_at && now - c->link_at < SCOUT_CONTROL_AGE_US && c->link.family >= 0) {
        scene.control_active = 1;
        scene.control_family = c->link.family;
        scene.control_period_us = c->link.period_us;
        scene.control_bw_khz = c->link.bw_khz;
        if (!scene.control_mhz) scene.control_mhz = c->link_mhz ? c->link_mhz : 2440;
    }
    if (c->dji_matches >= 2 && now - c->dji_at < SCOUT_CONTROL_AGE_US &&
        !scout_friendly(CYD_SIGNAL_CONTROL, 2, scout_control_level(c->dji.dbfs), now)) {
        scene.control_active = 1;
        scene.control_dji_2g4 = 1;
        if (!scene.control_mhz) scene.control_mhz = c->dji_mhz ? c->dji_mhz : 2440;
        if (!scene.control_bw_khz && c->dji_width_khz) scene.control_bw_khz = c->dji_width_khz;
        if (!scene.digital_active && c->dji_timing) scene.digital_timing_flags = c->dji_timing;
    }
    if (scout_rid) {
        const scout_rid_entry_t *best_rid = NULL;
        for (unsigned i = 0; i < SCOUT_RID_CAPACITY; ++i) {
            const scout_rid_entry_t *e = &scout_rid->aircraft[i];
            if (!scout_rid_fresh(e, now) || !scout_rid_wanted(e, now)) continue;
            if (!best_rid || e->seen > best_rid->seen) best_rid = e;
        }
        if (best_rid) {
            scene.rid_active = 1;
            scout_drfsr_set_mac(&scene, best_rid->packet.source);
            if (best_rid->packet.report.serial) scout_drfsr_set_cta2063(&scene, best_rid->packet.report.id);
        } else {
            const scout_rid_entry_t *best_name = NULL;
            for (unsigned i = 0; i < SCOUT_RID_CAPACITY; ++i) {
                const scout_rid_entry_t *e = &scout_rid->names[i];
                if (!scout_rid_fresh(e, now) || !scout_rid_wanted(e, now)) continue;
                if (!best_name || e->seen > best_name->seen) best_name = e;
            }
            if (best_name) {
                scene.rid_active = 1;
                scout_drfsr_set_mac(&scene, best_name->packet.source);
                scout_drfsr_set_ssid(&scene, best_name->packet.report.id);
            }
        }
    }
    return scout_drfsr_classify(&scene, out);
}

static void scout_draw(int64_t now) {
    if (scout_full_view >= SCOUT_FULL_WATERFALL) {   /* full waterfall / sweep: redrawn on each new sweep */
        static int64_t drawn, drawn_at;
        /* At most 4 whole-screen redraws a second, so the scan keeps its pace. */
        if (scout.dirty || (scout.spectrum_updated != drawn && now - drawn_at >= 250000)) {
            scout_draw_scan_plot();
            drawn = scout.spectrum_updated;
            drawn_at = now;
        }
        scout.last_draw = now;
        scout.dirty = false;
        return;
    }
    if (scout.video_full) {
        const uint8_t state = scout.video_live ? 2 : 1;
        if (state != scout.video_full_state) {
            cyd_fill(0,0,cyd_width(),cyd_height(),CYD_BLACK);
            if (state == 1) scout_center(0,cyd_height()/2,cyd_width(),"Waiting for video",CYD_WHITE,CYD_BLACK);
            scout_video_invalidate();
            scout.video_full_state = state;
        }
        scout.last_draw = now;
        scout.dirty = false;
        return;
    }
    const int width = cyd_width(), height = cyd_height();
    const int video_y = SCOUT_VIDEO_Y, video_h = SCOUT_VIDEO_H;
    const int button_w = width / 2 - 18, right_button = width / 2 + 6;
    const int button_y = SCOUT_BUTTON_Y;
    unsigned mode = scout.scan.mode;
    bool hit = mode == FPV_HIT, locked = mode == FPV_LOCK;
    bool sync = scout_analog_live(scout.scan.last_sync, now);
    const uint16_t teal = scout_page_accent(), amber = CYD_RGB(255,192,96);
    const uint16_t bg = SCOUT_THEME_BG(teal);
    const uint16_t muted = CYD_RGB(145,161,182), white = CYD_RGB(238,243,250);
    const uint16_t button = SCOUT_THEME_BUTTON(teal);
    bool recovering = locked && scout.scan.last_sync &&
        (sync ? sv_v.last_row_us && now - sv_v.last_row_us >= 1000000 :
                now - scout.scan.last_sync < sv_FRAME_HOLD_US);
    bool error = scout.errors >= 3, lost = locked && (!sync || recovering || scout.rechecking);
    uint16_t accent = error || lost ? amber : teal;
    uint16_t pill = accent;   /* solid, with dark text: readable in sunlight */
    const char *status = scout.rechecking ? "Rechecking" : error ? "Error" : scout.comparing ? "Comparing" : hit ? "Detected" : locked ? (recovering ? "Recovering" : sync ? "Locked" : scout.scan.last_sync ? "Sync lost" : "Checking") : mode == FPV_VERIFY ? "Checking" : scout.manual ? "Manual" : "Scanning";
    bool ready = scout_wallpaper_visible() && cyd_frame_ready();
    bool animated = ready && cyd_wallpaper_update(now);
    bool refresh = scout.dirty || !scout.last_draw || animated;
    bool buffered = refresh && cyd_frame_begin();
    bool wallpaper = scout_wallpaper_visible();
    const int scale_y = SCOUT_SPEC_Y + SCOUT_SPEC_H + 1;
    const char *middle = "5.8 GHz";
    const char *label = scout.comparing ? "Comparing video" : hit || locked ? "Waiting for sync" : scout.manual ? "Monitoring channel" : "Scanning";
    const char *hint = hit || locked ? "Analog video preview" : "No confirmed video";
    char rf_detail[48], drfsr_label[44];
    const char *hint2 = "";   /* narrow panels: the confidence gets its own line */
    if (scout.digital.shown.kind && mode == FPV_SCAN && !scout.comparing && !error) {
        const char *confidence = scout.digital.shown.kind == SCOUT_RF_UNKNOWN ? "Type unconfirmed" : "Medium confidence";
        label = scout_rf_name(scout.digital.shown.kind);
        scout_drfsr_result_t drfsr;
        if (scout_drfsr_classify_live(now, &drfsr) && drfsr.cards_fused >= 2) {
            scout_drfsr_format_label(&drfsr, drfsr_label, sizeof(drfsr_label));
            if (drfsr_label[0]) label = drfsr_label;
            confidence = "Multi-card fusion";
        }
        if (SCOUT_NARROW) {
            snprintf(rf_detail, sizeof(rf_detail), "~%u MHz", scout.digital.shown.mhz);
            hint2 = confidence;
        } else snprintf(rf_detail, sizeof(rf_detail), "~%u MHz  /  %s", scout.digital.shown.mhz, confidence);
        hint = rf_detail;
    }
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (!cyd_landscape()) {
        const int x = WATCH_CONTENT_X, w = WATCH_CONTENT_W, y = WATCH_HOME_FOOT_Y, h = WATCH_HOME_FOOT_H;
        const uint16_t ink = CYD_RGB(255,210,0);
        const uint16_t foot = CYD_RGB(38,31,16);
        if (refresh) {
            cyd_watch_chrome("VIDEO", WATCH_AMBER, NULL);
            cyd_watch_back();
            if (scout.video_live && !buffered) scout_video_invalidate();
            if (scout_single_scan_action()) scout_watch_action(x, y, w, h, "Manual", foot, WATCH_AMBER);
            else {
                const int left_w = width / 2 - 6 - x;
                if (scout_manual_log_shown) {
                    const int log_x = scout_log_button_x();
                    scout_watch_action(x, y, log_x - x - 2, h, "Auto", foot, WATCH_AMBER);
                    scout_watch_action(log_x, y, width / 2 - 6 - log_x, h, "LOG", foot,
                                       scout_manual_log.mhz ? WATCH_VALUE : WATCH_AMBER);
                } else scout_watch_action(x, y, left_w, h, "Auto scan", foot, WATCH_AMBER);
                scout_watch_action(right_button, y, width - WATCH_SAFE - right_button, h,
                                   scout.manual ? "< Channel >" : "Continue", foot, WATCH_AMBER);
            }
        }
        const int meta_y = video_y - 20;
        char readout[56];
        const scout_channel_t channel = scout_current_channel();
        if (locked && sync && !recovering && !error && !scout.rechecking) {
            char rssi[12], lq[8];
            scout_signal_labels(now, rssi, lq);
            snprintf(readout, sizeof(readout), "%u MHz / %s / LQ %s", channel.mhz, rssi, lq);
        } else snprintf(readout, sizeof(readout), "%u MHz / %s", channel.mhz, status);
        cyd_watch_box(x, meta_y, w, 19, WATCH_LANE_BG, WATCH_STROKE);
        scout_center(x, meta_y + 2, w, readout, WATCH_DIM, WATCH_LANE_BG);
        if (!scout.video_live && refresh) {
            cyd_watch_box(x, video_y, w, video_h, WATCH_LANE_BG, WATCH_STROKE);
            int ty = cyd_watch_wrap(x + 8, video_y + 23, w - 16, label, ink, WATCH_LANE_BG, CYD_FONT_UI, 19, 2);
            ty = cyd_watch_wrap(x + 8, ty + 3, w - 16, hint, WATCH_DIM, WATCH_LANE_BG, CYD_FONT_SMALL, 15, 2);
            if (*hint2) cyd_watch_wrap(x + 8, ty, w - 16, hint2, WATCH_DIM, WATCH_LANE_BG, CYD_FONT_SMALL, 15, 1);
        }
        scout_draw_scan_plot();
        if (buffered) cyd_frame_end(scout.video_live ? video_y : 0, scout.video_live ? video_y + video_h : 0);
        scout.last_draw = now;
        scout.dirty = false;
        return;
    }
#endif
    const uint16_t video_bg = CYD_RGB(13,19,28);
    if (refresh) {
        const bool compact_title = locked;
        const scout_bg_label_t top[] = {
            {SCOUT_TOUCH ? (compact_title ? 72 : 78) : SCOUT_TITLE_X,compact_title ? 11 : 8,
             cyd_landscape() ? "" : (hit || locked) && fpv_inverted(scout.scan.polarity) ? "Video INV" : "Video",teal,
             compact_title ? CYD_FONT_SMALL : CYD_FONT_TITLE},
            {12,scale_y,"5.362",muted,CYD_FONT_SMALL},
            {(width-cyd_label_width(middle,CYD_FONT_SMALL))/2,scale_y,middle,white,CYD_FONT_SMALL},
            {width-12-cyd_label_width("5.945",CYD_FONT_SMALL),scale_y,"5.945",muted,CYD_FONT_SMALL},
        };
        scout_background(0, video_y, bg, top, sizeof(top) / sizeof(top[0]));
        if (!scout.video_live) {
            const scout_bg_label_t idle[] = {
                {(width-cyd_label_width(label,CYD_FONT_UI))/2,video_y+video_h/2-13,label,white,CYD_FONT_UI},
                {(width-cyd_label_width(hint,CYD_FONT_SMALL))/2,video_y+video_h/2+13,hint,muted,CYD_FONT_SMALL},
                {(width-cyd_label_width(hint2,CYD_FONT_SMALL))/2,video_y+video_h/2+31,hint2,muted,CYD_FONT_SMALL},
            };
            scout_strip(video_y, video_y + video_h, video_bg, wallpaper, idle, sizeof(idle) / sizeof(idle[0]));
        }
        scout_background(video_y + video_h, height, bg, NULL, 0);
        scout_back_button(button,white);
    }
    const int pill_w = locked ? 110 : 78, pill_x = width - pill_w - 12;
    char rssi[12], lq[8], link[32], strength[20] = "";
    int status_y = 12;
    if (locked && sync && !recovering && !error && !scout.rechecking) {
        scout_signal_labels(now, rssi, lq);
        snprintf(link, sizeof(link), "%s LQ %s", status, lq);
        snprintf(strength, sizeof(strength), "RSSI %s", rssi);
        status = link;
        status_y = 6;
    }
    const scout_bg_label_t badge[] = {
        {pill_x + (pill_w - cyd_label_width(status, CYD_FONT_SMALL)) / 2,
         status_y, status, CYD_RGB(10,14,20), CYD_FONT_SMALL},
        {pill_x + (pill_w - cyd_label_width(strength, CYD_FONT_SMALL)) / 2,
         21, strength, CYD_RGB(10,14,20), CYD_FONT_SMALL},
    };
    scout_pill(pill_x, locked ? 4 : 8, pill_w, locked ? 32 : 24, pill, badge, status_y == 6 ? 2 : 1);
    scout_draw_scan_plot();
    scout_draw_scan_channel(!scout.manual && !scout.comparing && mode == FPV_SCAN);
    if (SCOUT_SHORT) {
        /* No room under the video: BOOT holds still press these buttons. */
    } else if (refresh && scout_single_scan_action()) {
        scout_round(12, button_y, width - 24, SCOUT_BUTTON_H, 8, button);
        scout_center(12, button_y+7, width - 24, "Manual", white, button);
    } else if (refresh) {
        scout_round(right_button, button_y, button_w, SCOUT_BUTTON_H, 8, button);
        if (scout_manual_log_shown) {
            const int log_x = scout_log_button_x(), log_w = width / 2 - 6 - log_x, auto_w = log_x - 6 - 12;
            const bool on = scout_manual_log.mhz != 0;
            const uint16_t log_bg = on ? teal : button;
            scout_round(12, button_y, auto_w, SCOUT_BUTTON_H, 8, button);
            scout_center(12, button_y+7, auto_w, "Auto", white, button);
            scout_round(log_x, button_y, log_w, SCOUT_BUTTON_H, 8, log_bg);
            scout_center(log_x, button_y+7, log_w, "LOG", on ? CYD_RGB(10,14,20) : white, log_bg);
        } else {
            scout_round(12, button_y, button_w, SCOUT_BUTTON_H, 8, button);
            scout_center(12, button_y+7, button_w, SCOUT_NARROW ? "Auto" : "Auto scan", white, button);
        }
        if (scout.manual) {
            const int arrow = SCOUT_ARROW_W(cyd_landscape());
            scout_center(right_button,button_y+7,button_w,"Channel",white,button);
            scout_center(right_button,button_y+7,arrow,"<",teal,button);
            scout_center(right_button+button_w-arrow,button_y+7,arrow,">",teal,button);
        } else {
            scout_center(right_button, button_y+7, button_w,"Continue",white,button);
        }
    }
    if (buffered) cyd_frame_end(scout.video_live ? video_y : 0, scout.video_live ? video_y + video_h : 0);
    scout.last_draw = now;
    scout.dirty = false;
}

static void scout_draw_tuner(void) {
    static const char *const digit_labels[3][4] = {
        {"1","2","3","Clear"}, {"4","5","6","Del"}, {"7","8","9","0"},
    };
    const int width = cyd_width(), height = cyd_height();
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    const bool watch = !cyd_landscape();
#endif
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    const uint16_t bg = watch ? WATCH_BG : CYD_RGB(10,14,20), button = watch ? WATCH_LANE_BG : CYD_RGB(27,38,54);
    const uint16_t selected = watch ? CYD_RGB(64,47,22) : CYD_RGB(17,58,53), muted = watch ? WATCH_DIM : CYD_RGB(145,161,182);
    const uint16_t white = watch ? WATCH_VALUE : CYD_RGB(238,243,250), teal = watch ? WATCH_AMBER : CYD_RGB(64,218,190);
#else
    const uint16_t bg = CYD_RGB(10,14,20), button = CYD_RGB(27,38,54);
    const uint16_t selected = CYD_RGB(17,58,53), muted = CYD_RGB(145,161,182);
    const uint16_t white = CYD_RGB(238,243,250), teal = CYD_RGB(64,218,190);
#endif
    const bool direct = scout.tuner_direct, valid = scout_tuner_valid();
    const int pitch = SCOUT_TUNER_PITCH, key_h = SCOUT_TUNER_KEY_H;
    const int key_y = SCOUT_TUNER_KEY_Y, bands = SCOUT_COUNT / SCOUT_CHANNELS_PER_BAND;
    char value[24];
    if (!direct) {
        const scout_channel_t channel = scout_channels[scout.tuner_channel];
        snprintf(value, sizeof(value), "%s  %u MHz", channel.name, channel.mhz);
    } else if (scout.tuner_mhz) {
        snprintf(value, sizeof(value), "%u MHz", (unsigned)scout.tuner_mhz);
    } else snprintf(value, sizeof(value), "%u-%u MHz", SCOUT_BAND_LOW, SCOUT_BAND_HIGH);
    const scout_bg_label_t labels[] = {
        {SCOUT_TITLE_X,8,"Tune channel",white,CYD_FONT_TITLE},
        {(width-cyd_label_width(value,CYD_FONT_UI))/2,cyd_landscape()?80:92,value,
         valid ? white : muted,CYD_FONT_UI},
    };
    const bool buffered = cyd_frame_begin();
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (watch) {
        cyd_watch_chrome("TUNE CHANNEL", WATCH_AMBER, NULL);
        cyd_watch_back();
        scout_center(WATCH_CONTENT_X, WATCH_CONTENT_Y + 35, WATCH_CONTENT_W, value, valid ? white : muted, bg);
    } else
#endif
    {
        scout_background(0,height,bg,labels,sizeof(labels)/sizeof(labels[0]));
        scout_back_button(button,white);
    }
    for (int tab = 0; tab < 2; tab++) {
        const int x = scout_tuner_edge(tab,2), w = scout_tuner_edge(tab+1,2) - x - 6;
        const bool active = tab == direct;
        const uint16_t color = active ? selected : button;

#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        if (watch) cyd_watch_box(x,SCOUT_TUNER_TAB_Y,w,SCOUT_BUTTON_H,color,WATCH_STROKE);
        else
#endif
        scout_round(x,SCOUT_TUNER_TAB_Y,w,SCOUT_BUTTON_H,8,color);
        scout_center(x,SCOUT_TUNER_TAB_Y+7,w,tab ? "Frequency" : "Band / Ch",active ? teal : white,color);
    }
    for (int row = 0; row < 3; row++) {
        const int columns = !direct && row == 0 ? bands : 4;
        for (int col = 0; col < columns; col++) {
            const int x = scout_tuner_edge(col,columns), w = scout_tuner_edge(col+1,columns) - x - 6;
            const int y = key_y + row*pitch;
            char key[2] = {'\0','\0'};
            bool active = false;
            if (!direct && row == 0) {
                key[0] = scout_channels[col * SCOUT_CHANNELS_PER_BAND].name[0];
                active = col == scout.tuner_channel / SCOUT_CHANNELS_PER_BAND;
            } else if (!direct) {
                const int number = (row - 1)*4 + col;
                key[0] = '1' + number;
                active = number == scout.tuner_channel % SCOUT_CHANNELS_PER_BAND;
            }
            const uint16_t color = active ? selected : button;

#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
            if (watch) cyd_watch_box(x,y,w,key_h,color,WATCH_STROKE);
            else
#endif
            scout_round(x,y,w,key_h,7,color);
            scout_center(x,y+(key_h-18)/2,w,direct ? digit_labels[row][col] : key,active ? teal : white,color);
        }
    }
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (watch) scout_watch_action(WATCH_CONTENT_X,WATCH_HOME_FOOT_Y,WATCH_CONTENT_W,WATCH_HOME_FOOT_H,"Tune",valid ? selected : button,valid ? teal : muted);
    else
#endif
    {
        scout_round(12,SCOUT_BUTTON_Y,width-24,SCOUT_BUTTON_H,8,valid ? selected : button);
        scout_center(12,SCOUT_BUTTON_Y+7,width-24,"Tune",valid ? teal : muted,valid ? selected : button);
    }
    if (buffered) cyd_frame_end(0,0);
    scout.dirty = false;
}

static void scout_log_time(char text[32], uint32_t boot, uint32_t seconds) {
    if (!boot) { strcpy(text,"Unknown"); return; }
    const uint32_t utc = clock_at(&scout_clock,boot,seconds);
    if (utc) { clock_text(&scout_clock,utc,text); return; }
    snprintf(text,32,"Boot %lu / %02lu:%02lu:%02lu",(unsigned long)boot,
             (unsigned long)(seconds / 3600),(unsigned long)(seconds / 60 % 60),
             (unsigned long)(seconds % 60));
}


static uint16_t scout_log_kind_accent(unsigned kind) {
    if (kind == SCOUT_LOG_ANALOG) return CYD_RGB(255,210,0);
    if (scout_log_video_digital(kind)) return CYD_RGB(255,120,0);
    if (kind == SCOUT_LOG_ELRS || kind == SCOUT_LOG_DJI_CONTROL) return CYD_RGB(0,230,90);
    if (scout_log_remote_id(kind)) return CYD_RGB(40,110,255);
    return CYD_RGB(64,218,190);
}

static void scout_log_title(char *out, size_t n, unsigned kind, unsigned mhz) {
    const char *band = scout_log_band(kind, mhz);
    const char *ch = NULL;
    for (unsigned i = 0; i < SCOUT_COUNT; i++)
        if (scout_channels[i].mhz == mhz) { ch = scout_channels[i].name; break; }
    if (ch && mhz) snprintf(out, n, "%s · %s", ch, band);
    else if (mhz) snprintf(out, n, "%u MHz · %s", mhz, band);
    else snprintf(out, n, "%s", band);
}

static void scout_log_datetime(char *out, size_t n, scout_log_stamp_t stamp) {
    out[0] = '\0';
    if (!scout_log_stamp_set(stamp)) { snprintf(out, n, "—"); return; }
    const uint32_t utc = clock_at(&scout_clock, stamp.run, stamp.seconds);
    if (utc) {
        const clock_date_t d = clock_date(clock_local(&scout_clock, utc));
        snprintf(out, n, "%04u-%02u-%02u %02u:%02u:%02u",
                 (unsigned)d.year % 10000, (unsigned)d.month % 100, (unsigned)d.day % 100,
                 (unsigned)d.hour % 100, (unsigned)d.minute % 100, (unsigned)d.second % 100);
        return;
    }
    snprintf(out, n, "Boot %lu / %02lu:%02lu:%02lu", (unsigned long)stamp.run,
             (unsigned long)(stamp.seconds / 3600), (unsigned long)(stamp.seconds / 60 % 60),
             (unsigned long)(stamp.seconds % 60));
}

static void scout_log_refresh_rows(void) {
    scout.log_row_count = scout_log_build_rows(scout.log_rows, SCOUT_LOG_INTERVAL_CAP);
    if (scout.log_page >= scout.log_row_count && scout.log_row_count)
        scout.log_page = scout.log_row_count - 1;
    if (!scout.log_row_count) scout.log_page = 0;
}

static void scout_draw_scrollbar(int x, int y, int h, unsigned first, unsigned visible, unsigned total) {
    if (total <= visible || h < 8) return;
    const uint16_t track = CYD_RGB(27,38,54), thumb = CYD_RGB(64,218,190);
    cyd_fill(x, y, 4, h, track);
    const unsigned travel = total - visible;
    const int thumb_h = (int)((uint32_t)h * visible / total);
    const int th = thumb_h < 8 ? 8 : thumb_h;
    const int thumb_y = y + (int)((uint32_t)(h - th) * first / (travel ? travel : 1));
    cyd_fill(x, thumb_y, 4, th, thumb);
}

static void scout_draw_signal_log(int64_t now) {
    if(scout_rid_detail_open){scout_draw_rid_detail(now);return;}
    if(scout_rid_history_open){scout_draw_rid_history(now);return;}
    scout_log_refresh_rows();
    const int width = cyd_width(), height = cyd_height();
    const unsigned rows = SCOUT_LOG_LIST_ROWS(height), start = scout.log_page;
    const uint16_t bg = CYD_RGB(10,14,20), card = CYD_RGB(17,24,35), button = CYD_RGB(27,38,54);
    const uint16_t white = CYD_RGB(238,243,250), muted = CYD_RGB(145,161,182), teal = CYD_RGB(64,218,190);
    const bool detail = scout.log_selection >= 0;
    const bool buffered = cyd_frame_begin();
    const scout_bg_label_t title = {SCOUT_TITLE_X,8,detail?"Signal Details":"Signal Log",white,CYD_FONT_TITLE};
    scout_background(0,height,bg,&title,1);
    scout_back_button(button,white);
    scout_round(width-62,6,54,28,6,button);
    cyd_label(width-53,14,"RID",white,button,CYD_FONT_SMALL);

    if (detail) {
        if ((unsigned)scout.log_selection >= scout.log_row_count) {
            scout.log_selection = -1;
            scout.log_detail_scroll = 0;
        } else {
            const scout_log_row_t *row = &scout.log_rows[scout.log_selection];
            const scout_log_profile_t *e = &scout_log.profiles[row->profile];
            char heading[40], strength[32], logged[36], seen[36], lost[36], type_line[40];
            scout_log_title(heading, sizeof(heading), e->kind, e->mhz);
            if (e->strength == SCOUT_LOG_NO_LEVEL) strcpy(strength, "Unavailable");
            else snprintf(strength, sizeof(strength), "%+ld %s", (long)e->strength, scout_log_strength_unit(e->kind));
            scout_log_datetime(logged, sizeof(logged), e->first);
            scout_log_datetime(seen, sizeof(seen), e->last_start);
            scout_log_datetime(lost, sizeof(lost), e->last_end);
            snprintf(type_line, sizeof(type_line), "%s", scout_log_names[e->kind]);
            const uint16_t accent = scout_log_kind_accent(e->kind);
            const char *const labels[] = {"Signal type", "Strength", "Logged", "Last Detect Start", "Last Detect End"};
            const char *const values[] = {type_line, strength, logged, seen, lost};
            cyd_label(16, SCOUT_SHORT ? 38 : 44, heading, white, bg, scout_fit_font(heading, width - 32));
            const int info_top = SCOUT_SHORT ? 58 : 70;
            const int info_pitch = SCOUT_NARROW ? 34 : SCOUT_SHORT ? 20 : 24;
            for (unsigned i = 0; i < 5; ++i) {
                const int y = info_top + (int)i * info_pitch;
                cyd_label(16, y, labels[i], muted, bg, CYD_FONT_SMALL);
                const uint16_t value_fg = i == 0 ? accent : white;
                if (SCOUT_NARROW) cyd_label(16, y + 14, values[i], value_fg, bg, CYD_FONT_SMALL);
                else cyd_label(SCOUT_SHORT ? 110 : 132, y - 1, values[i], value_fg, bg, CYD_FONT_SMALL);
            }
            const int sep_y = info_top + 5 * info_pitch + 4;
            cyd_fill(16, sep_y, width - 32, 2, button);
            cyd_label(16, sep_y + 8, "Timeline", teal, bg, CYD_FONT_UI);
            uint8_t ivs[SCOUT_LOG_INTERVAL_CAP];
            const unsigned iv_count = scout_log_profile_intervals(row->profile, ivs, SCOUT_LOG_INTERVAL_CAP);
            const int timeline_top = sep_y + 28;
            const int timeline_bottom = SCOUT_SHORT ? height - 8 : height - 44;
            const int line_h = 18;
            const int visible = timeline_bottom > timeline_top ? (timeline_bottom - timeline_top) / line_h : 0;
            const unsigned need = iv_count * 2; /* Start + End rows */
            if (scout.log_detail_scroll < 0) scout.log_detail_scroll = 0;
            if (visible && (unsigned)scout.log_detail_scroll + (unsigned)visible > need && need > (unsigned)visible)
                scout.log_detail_scroll = (int)(need - (unsigned)visible);
            if (need <= (unsigned)visible) scout.log_detail_scroll = 0;
            const bool scrollable = need > (unsigned)visible && visible > 0;
            const int content_w = scrollable ? width - 40 : width - 32;
            unsigned drawn = 0;
            for (unsigned i = 0; i < iv_count && drawn / 2 < 64; i++) {
                const scout_log_interval_t *iv = &scout_log.intervals[ivs[i]];
                char start_t[36], end_t[36];
                scout_log_datetime(start_t, sizeof(start_t), iv->start);
                scout_log_datetime(end_t, sizeof(end_t), iv->end);
                for (unsigned part = 0; part < 2; part++) {
                    const int idx = (int)drawn;
                    drawn++;
                    if (idx < scout.log_detail_scroll) continue;
                    if (idx >= scout.log_detail_scroll + visible) continue;
                    const int y = timeline_top + (idx - scout.log_detail_scroll) * line_h;
                    const char *lab = part ? "End" : "Start";
                    const char *val = part ? end_t : start_t;
                    cyd_label(16, y, lab, muted, bg, CYD_FONT_SMALL);
                    cyd_label(16 + content_w - cyd_label_width(val, CYD_FONT_SMALL), y, val, white, bg, CYD_FONT_SMALL);
                }
            }
            if (scrollable)
                scout_draw_scrollbar(width - 10, timeline_top, visible * line_h,
                                     (unsigned)scout.log_detail_scroll, (unsigned)visible, need);
        }
    } else {
        /* Chrono / Signal mode header */
        const int mode_y = 40, mode_h = 28, mode_w = (width - 36) / 2;
        const bool chrono = scout_log.mode == SCOUT_LOG_MODE_CHRONO;
        const uint16_t chrono_bg = chrono ? CYD_RGB(17,58,53) : button;
        const uint16_t signal_bg = !chrono ? CYD_RGB(17,58,53) : button;
        scout_round(12, mode_y, mode_w, mode_h, 8, chrono_bg);
        scout_round(width / 2 + 6, mode_y, mode_w, mode_h, 8, signal_bg);
        scout_center(12, mode_y + 7, mode_w, "Chrono", chrono ? teal : white, chrono_bg);
        scout_center(width / 2 + 6, mode_y + 7, mode_w, "Signal", !chrono ? teal : white, signal_bg);

        if (scout.log_clear_confirm) {
            cyd_label(16, 84, "Clear the active log?", white, bg, CYD_FONT_UI);
        } else if (!scout.log_row_count) {
            cyd_label(16, 84, "No signals recorded", white, bg, CYD_FONT_UI);
            cyd_label(16, 110, SCOUT_NARROW ? "Run a scanner first" : "Run a scanner to fill the log", muted, bg, CYD_FONT_SMALL);
        } else {
            const int list_top = 76;
            const bool scrollable = scout.log_row_count > rows;
            const int row_w = scrollable ? width - 34 : width - 24;
            if (scrollable) {
                char where[40];
                const unsigned last = start + rows < scout.log_row_count ? start + rows : scout.log_row_count;
                snprintf(where, sizeof(where), "%u-%u of %u", start + 1, last, scout.log_row_count);
                cyd_label(16, 70, where, muted, bg, CYD_FONT_SMALL);
            }
            for (unsigned i = 0; i < rows && start + i < scout.log_row_count; ++i) {
                const scout_log_row_t *e = &scout.log_rows[start + i];
                const int y = list_top + (int)i * SCOUT_LOG_ROW_H;
                const uint16_t accent = scout_log_kind_accent(e->kind);
                char heading[36], start_t[36], end_t[36];
                scout_log_title(heading, sizeof(heading), e->kind, e->mhz);
                scout_log_datetime(start_t, sizeof(start_t), e->start);
                scout_log_datetime(end_t, sizeof(end_t), e->end);
                scout_round(12, y, row_w, 32, 6, card);
                cyd_fill(12, y + 4, 5, 24, accent);
                cyd_label(24, y + 1, heading, white, card, scout_fit_font(heading, row_w / 2 - 20));
                char start_lbl[44];
                snprintf(start_lbl, sizeof(start_lbl), "Start: %s", start_t);
                cyd_label(row_w + 12 - 8 - cyd_label_width(start_lbl, CYD_FONT_SMALL), y + 1, start_lbl, muted, card, CYD_FONT_SMALL);
                cyd_label(24, y + 17, scout_log_names[e->kind], accent, card,
                          scout_fit_font(scout_log_names[e->kind], row_w / 2 - 20));
                char end_lbl[44];
                snprintf(end_lbl, sizeof(end_lbl), "End: %s", end_t);
                cyd_label(row_w + 12 - 8 - cyd_label_width(end_lbl, CYD_FONT_SMALL), y + 17, end_lbl, muted, card, CYD_FONT_SMALL);
            }
            if (scrollable)
                scout_draw_scrollbar(width - 10, list_top, (int)rows * SCOUT_LOG_ROW_H, start, rows, scout.log_row_count);
        }
        const char *status = scout.log_status[0] ? scout.log_status :
            scout_log_fault ? "Log storage unavailable" :
            scout_log_overflow ? "Oldest history dropped." :
            scout_log_list_count() >= SCOUT_LOG_CAPACITY ? "Log full. Save or clear." : "";
        if (!scout.log_clear_confirm && status[0] && !SCOUT_SHORT) cyd_label(16, height - 54, status, muted, bg, CYD_FONT_SMALL);
        const bool list_scroll = scout.log_row_count > rows;
        const int button_w = list_scroll ? width / 2 - 24 : width / 2 - 18;
        const int right = list_scroll ? width / 2 + 2 : width / 2 + 6;
        if (SCOUT_SHORT) goto buttons_done;
        scout_round(12, SCOUT_BUTTON_Y, button_w, SCOUT_BUTTON_H, 8, button);
        scout_round(right, SCOUT_BUTTON_Y, button_w, SCOUT_BUTTON_H, 8, button);
        const uint16_t button_fg = scout_log_list_count() ? white : muted;
        scout_center(12, SCOUT_BUTTON_Y + 7, button_w, scout.log_clear_confirm ? "Cancel" : SCOUT_NARROW ? "Save" : "Save to SD", button_fg, button);
        scout_center(right, SCOUT_BUTTON_Y + 7, button_w, scout.log_clear_confirm ? "Clear log" : "Clear", button_fg, button);
    }
buttons_done:
    if (buffered) cyd_frame_end(0,0);
    scout.last_draw = now;
    scout.dirty = false;
}

static void scout_draw_settings(void) {
    const bool landscape = cyd_landscape();
    const int width = cyd_width(), card_w = width - 32;
    const int half_w = (card_w - 12) / 2, right_x = width / 2 + 6;
    const int utility_w = landscape ? half_w : card_w;
    const int test_x = landscape ? right_x : 16;
    const int test_y = landscape ? SCOUT_CALIBRATE_Y : SCOUT_TEST_LED_PORTRAIT_Y;
    const uint16_t bg=CYD_RGB(10,14,20), button=CYD_RGB(27,38,54);
    const uint16_t white=CYD_RGB(238,243,250), muted=CYD_RGB(145,161,182);
    bool buffered = scout_wallpaper_visible() && cyd_frame_begin();
    const scout_bg_label_t labels[] = {
        {SCOUT_TITLE_X,8,"Settings",white,CYD_FONT_TITLE},
        {16,cyd_height()-13,cyd_wallpaper_status(),muted,CYD_FONT_SMALL},
    };
    scout_background(0,cyd_height(),bg,labels,sizeof(labels) / sizeof(labels[0]));
    scout_back_button(button,white);
    scout_round(16,SCOUT_RESCAN_Y,utility_w,SCOUT_SETTING_H,9,button);
    cyd_label(28,SCOUT_RESCAN_Y+9,"Auto rescan",muted,button,CYD_FONT_UI);
    const char *rescan = scout.auto_rescan ? "On" : "Off";
    cyd_label(16+utility_w-12-cyd_label_width(rescan,CYD_FONT_UI),SCOUT_RESCAN_Y+9,rescan,white,button,CYD_FONT_UI);
    const int start_x = landscape ? right_x : 16, start_y = SCOUT_START_PAGE_Y(landscape);
    const char *start = scout_start_pages[scout.start_page].label;
    scout_round(start_x,start_y,utility_w,SCOUT_SETTING_H,9,button);
    cyd_label(start_x+12,start_y+(landscape ? 3 : 9),"Start page",muted,button,
              landscape ? CYD_FONT_SMALL : CYD_FONT_UI);
    const int start_value_x = landscape ? start_x+12 : width-33-cyd_label_width(start,CYD_FONT_UI);
    cyd_label(start_value_x,start_y+(landscape ? 16 : 9),start,white,button,CYD_FONT_UI);
    /* Portrait / Landscape toggle, and Flip (180 degrees) beside it, lit while flipped. */
    const int orientation_w = card_w - SCOUT_FLIP_W - 6, flip_x = 16 + orientation_w + 6;
    const uint16_t flip_bg = cyd_flipped() ? CYD_RGB(17,58,53) : button;
    scout_round(16,SCOUT_ORIENTATION_Y,orientation_w,SCOUT_SETTING_H,9,button);
    scout_center(16,SCOUT_ORIENTATION_Y+7,orientation_w,landscape ? "Landscape" : "Portrait",white,button);
    scout_round(flip_x,SCOUT_ORIENTATION_Y,SCOUT_FLIP_W,SCOUT_SETTING_H,9,flip_bg);
    scout_center(flip_x,SCOUT_ORIENTATION_Y+7,SCOUT_FLIP_W,"Flip",cyd_flipped() ? CYD_RGB(64,218,190) : white,flip_bg);
    scout_round(16,SCOUT_SIGNAL_CAL_Y,card_w,SCOUT_SETTING_H,9,button);
    scout_center(16,SCOUT_SIGNAL_CAL_Y+7,card_w,"Signal Calibration",white,button);
    scout_round(16,SCOUT_WALLPAPER_Y,half_w,SCOUT_SETTING_H,9,button);
    scout_round(right_x,SCOUT_WALLPAPER_Y,half_w,SCOUT_SETTING_H,9,button);
    const char *const modes[] = {"Main", "All", "Off"};
    const char *mode = modes[cyd_wallpaper_mode()];
    cyd_label(16+(half_w-cyd_label_width("Wallpaper",CYD_FONT_SMALL))/2,SCOUT_WALLPAPER_Y+2,
              "Wallpaper",muted,button,CYD_FONT_SMALL);
    cyd_label(16+(half_w-cyd_label_width(mode,CYD_FONT_SMALL))/2,SCOUT_WALLPAPER_Y+16,
              mode,white,button,CYD_FONT_SMALL);
    scout_center(right_x,SCOUT_WALLPAPER_Y+7,half_w,"Next image",white,button);
    if (SCOUT_TOUCH && !CYD_TOUCH_I2C) {   /* capacitive panels are factory calibrated */
        scout_round(16,SCOUT_CALIBRATE_Y,utility_w,SCOUT_SETTING_H,9,button);
        scout_center(16,SCOUT_CALIBRATE_Y+9,utility_w,"Calibrate touch",white,button);
    }
    /* The former Test LED slot: Alerts (voice, clicks, flash, LED) and button Opacity side by side. */
    const int pair_w = (utility_w - 6) / 2;
    char opacity[16];
    snprintf(opacity, sizeof(opacity), "%s %u%%", pair_w < 80 ? "Op." : "Opacity", scout_opacity_percent[scout_opacity]);
    scout_round(test_x,test_y,pair_w,SCOUT_SETTING_H,9,button);
    scout_round(test_x+pair_w+6,test_y,pair_w,SCOUT_SETTING_H,9,button);
    const cyd_font_t pair_font = scout_fit_font(opacity, pair_w - 8);
    cyd_label(test_x+(pair_w-cyd_label_width("Alerts",pair_font))/2,test_y+9,"Alerts",white,button,pair_font);
    cyd_label(test_x+pair_w+6+(pair_w-cyd_label_width(opacity,pair_font))/2,test_y+9,opacity,white,button,pair_font);
    (void)muted;
    if (buffered) cyd_frame_end(0,0);
    scout.dirty=false;
}

static void scout_cal_result_lines(unsigned tool, const scout_cal_reference_t *r,
                                   char primary[48], char secondary[48]) {
    switch (tool) {
    case SCOUT_CAL_ANALOG:
        snprintf(primary,48,"%u MHz   %s",r->mhz,r->signal == 1 ? "PAL" : "NTSC");
        snprintf(secondary,48,"LQ %u%%   Picture %d%%",r->quality,r->level);
        break;
    case SCOUT_CAL_DIGITAL:
        snprintf(primary,48,"%s   %u MHz",r->signal > SCOUT_RF_UNKNOWN && r->signal <= SCOUT_RF_DJI ?
                 scout_rf_name(r->signal) : "Unclassified RF",r->mhz);
        snprintf(secondary,48,"Contrast %d dB",r->level / 100);
        break;
    case SCOUT_CAL_CONTROL:
        snprintf(primary,48,"%s",r->signal == 1 ? "Likely ELRS" : "DJI-like activity");
        snprintf(secondary,48,"RSSI %d dBFS   LQ %u%%",r->level,r->quality);
        break;
    case SCOUT_CAL_RID:
        if (r->signal & 1) snprintf(primary,48,"Wi-Fi received   %d dBm",r->level);
        else snprintf(primary,48,"Wi-Fi not seen");
        if (r->signal & 2) snprintf(secondary,48,"Bluetooth received   %d dBm",r->other_level);
        else snprintf(secondary,48,"Bluetooth not seen");
        break;
    }
}

#if SCOUT_APOSTLE_UI
#ifndef SCOUT_ROW_T_DEFINED
#define SCOUT_ROW_T_DEFINED
typedef struct { const char *name, *value; bool on; } scout_row_t;
#endif
static void scout_draw_rows(const char *title, const scout_row_t *rows, unsigned count);
static void scout_apostle_setup_chrome(const char *banner, const char *title);
static void scout_apostle_box(int x, int y, int w, int h, uint16_t colour);
#endif
static void scout_draw_calibration(int64_t now) {
    const scout_signal_cal_t *cal = &scout.cal;
    const unsigned tool = cal->tool, stage = cal->stage;
#if SCOUT_APOSTLE_UI
    const int width = cyd_width();
    const uint16_t bg = CYD_RGB(7,11,9), sel = CYD_RGB(183,125,48), idle = CYD_RGB(24,32,22);
    const uint16_t stroke = CYD_RGB(161,108,45), ink = CYD_RGB(8,11,9), dim = CYD_RGB(213,161,91), amber = CYD_RGB(255,184,46);
    if (tool == SCOUT_CAL_MENU) {
        scout_row_t rows[4];
        for (unsigned i = 0; i < 4; i++)
            rows[i] = (scout_row_t){scout_cal_names[SCOUT_CAL_ANALOG + i], NULL, false};
        scout_draw_rows("CALIBRATION", rows, 4);
        scout.last_draw = now;
        return;
    }
    scout_apostle_setup_chrome("CALIBRATION", scout_cal_names[tool]);
    {
        const char *heading = "", *first = "", *second = "", *action = NULL;
        char details[48] = "", measurement[48] = "", baseline[48] = "";
        if (cal->baseline_ready) snprintf(baseline,sizeof(baseline),"Quiet floor %+d dB rel.",cal->result.floor / 100);
        switch (stage) {
        case SCOUT_CAL_SETUP:
            if (tool == SCOUT_CAL_RID) {
                heading = "Reference broadcast";
                first = "Power on your Remote ID beacon.";
                second = "Listen for Wi-Fi and Bluetooth.";
                action = "Listen";
            } else {
                heading = "Quiet baseline";
                first = tool == SCOUT_CAL_CONTROL ? "Switch off your test controller." : "Switch off your video transmitter.";
                second = "Keep the receiver in place.";
                action = "Measure baseline";
            }
            break;
        case SCOUT_CAL_BASELINE:
            heading = "Measuring quiet band";
            snprintf(details,sizeof(details),"Sweep %u of 3",cal->baseline_passes+1);
            first = details;
            break;
        case SCOUT_CAL_READY:
            heading = "Reference signal";
            first = tool == SCOUT_CAL_CONTROL ? "Power on your test controller." : "Power on your test video link.";
            second = tool == SCOUT_CAL_DIGITAL ? "Wait for the link to connect." : "Keep the receiver in place.";
            action = "Check signal";
            break;
        case SCOUT_CAL_CHECK:
            heading = "Checking reference";
            if (tool == SCOUT_CAL_ANALOG && scout.scan.mode == FPV_LOCK) {
                const int lq = scout_lq();
                if (lq >= 0) snprintf(details,sizeof(details),"%u MHz   LQ %d%%",scout_current_channel().mhz,lq);
                else snprintf(details,sizeof(details),"%u MHz   Measuring sync",scout_current_channel().mhz);
                first = details;
            } else if (tool == SCOUT_CAL_RID) {
                scout_cal_result_lines(tool,&cal->result,details,measurement);
                first = details;
                second = measurement;
                if (cal->result.signal) action = "Use results";
            } else {
                first = "Listening for the reference signal.";
            }
            break;
        case SCOUT_CAL_REVIEW:
        case SCOUT_CAL_SAVED:
            heading = stage == SCOUT_CAL_SAVED ? "Reference saved" :
                      cal->save_failed ? "Save failed. Try again." : "Review reference";
            scout_cal_result_lines(tool,&cal->result,details,measurement);
            first = details;
            second = measurement;
            action = stage == SCOUT_CAL_SAVED ? "Run again" : "Save reference";
            break;
        case SCOUT_CAL_FAILED:
            heading = tool == SCOUT_CAL_RID || cal->baseline_ready ?
                      "Reference unconfirmed" : "Baseline unavailable";
            first = tool == SCOUT_CAL_RID ? "Check that your beacon is active." :
                    cal->baseline_ready ? "Check the link and try again." : "Try again with your source off.";
            action = "Try again";
            break;
        }
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        {
            int ty = WATCH_CONTENT_Y + 2;
            ty = cyd_watch_wrap(WATCH_CONTENT_X + 2, ty, WATCH_CONTENT_W - 4, heading, amber, bg, CYD_FONT_UI, 20, 2) + 4;
            ty = cyd_watch_wrap(WATCH_CONTENT_X + 2, ty, WATCH_CONTENT_W - 4, first, dim, bg, CYD_FONT_SMALL, 16, 2);
            ty = cyd_watch_wrap(WATCH_CONTENT_X + 2, ty, WATCH_CONTENT_W - 4, second, dim, bg, CYD_FONT_SMALL, 16, 2);
            (void)cyd_watch_wrap(WATCH_CONTENT_X + 2, ty, WATCH_CONTENT_W - 4, baseline, dim, bg, CYD_FONT_SMALL, 16, 1);
            if (action) {
                const int ay = WATCH_CONTENT_B - 30;
                cyd_watch_box(WATCH_CONTENT_X, ay, WATCH_CONTENT_W, 30, sel, stroke);
                cyd_label(WATCH_CONTENT_X + (WATCH_CONTENT_W - cyd_label_width(action, CYD_FONT_UI)) / 2,
                          ay + 6, action, ink, sel, CYD_FONT_UI);
            }
            (void)width; (void)idle;
        }
        if (0) {
#else
        cyd_label(14, 96, heading, amber, bg, CYD_FONT_TITLE);
        cyd_label(14, 124, first, dim, bg, CYD_FONT_UI);
        cyd_label(14, 146, second, dim, bg, CYD_FONT_UI);
        cyd_label(14, 168, baseline, dim, bg, CYD_FONT_UI);
        if (action) {
#endif
            const int y = SCOUT_SETUP_FOOT_Y - 48;
            scout_round(12, y, width - 24, 36, 4, sel);
            scout_apostle_box(12, y, width - 24, 36, stroke);
            {
                const int tw = cyd_label_width(action, CYD_FONT_TITLE);
                cyd_label(12 + (width - 24 - tw) / 2, y + 6, action, ink, sel, CYD_FONT_TITLE);
            }
        }
    }
    scout.last_draw = now;
    scout.dirty = false;
#else
    const int width = cyd_width(), height = cyd_height(), card_w = width - 32;
    const uint16_t bg=CYD_RGB(10,14,20), button=CYD_RGB(27,38,54);
    const uint16_t white=CYD_RGB(238,243,250), muted=CYD_RGB(145,161,182), teal=CYD_RGB(64,218,190);
    const bool buffered = cyd_frame_begin();
    const scout_bg_label_t title[] = {{SCOUT_TITLE_X,8,scout_cal_names[tool],white,CYD_FONT_TITLE}};
    scout_background(0,height,bg,title,1);
    scout_back_button(button,white);

    if (tool == SCOUT_CAL_MENU) {
        for (unsigned i = SCOUT_CAL_ANALOG; i <= SCOUT_CAL_RID; ++i) {
            const int y = SCOUT_CAL_ROW_Y + (int)(i - SCOUT_CAL_ANALOG) * SCOUT_CAL_ROW_PITCH;
            scout_round(16,y,card_w,SCOUT_CAL_ROW_H,8,button);
            scout_center(16,y+7,card_w,scout_cal_names[i],white,button);
        }
    } else {
        const char *heading = "", *first = "", *second = "", *action = NULL;
        char details[48] = "", measurement[48] = "", baseline[48] = "";
        if (cal->baseline_ready) snprintf(baseline,sizeof(baseline),"Quiet floor %+d dB rel.",cal->result.floor / 100);
        switch (stage) {
        case SCOUT_CAL_SETUP:
            if (tool == SCOUT_CAL_RID) {
                heading = "Reference broadcast";
                first = "Power on your Remote ID beacon.";
                second = "Listen for Wi-Fi and Bluetooth.";
                action = "Listen";
            } else {
                heading = "Quiet baseline";
                first = tool == SCOUT_CAL_CONTROL ? "Switch off your test controller." : "Switch off your video transmitter.";
                second = "Keep the receiver in place.";
                action = "Measure baseline";
            }
            break;
        case SCOUT_CAL_BASELINE:
            heading = "Measuring quiet band";
            snprintf(details,sizeof(details),"Sweep %u of 3",cal->baseline_passes+1);
            first = details;
            break;
        case SCOUT_CAL_READY:
            heading = "Reference signal";
            first = tool == SCOUT_CAL_CONTROL ? "Power on your test controller." : "Power on your test video link.";
            second = tool == SCOUT_CAL_DIGITAL ? "Wait for the link to connect." : "Keep the receiver in place.";
            action = "Check signal";
            break;
        case SCOUT_CAL_CHECK:
            heading = "Checking reference";
            if (tool == SCOUT_CAL_ANALOG && scout.scan.mode == FPV_LOCK) {
                const int lq = scout_lq();
                if (lq >= 0) snprintf(details,sizeof(details),"%u MHz   LQ %d%%",scout_current_channel().mhz,lq);
                else snprintf(details,sizeof(details),"%u MHz   Measuring sync",scout_current_channel().mhz);
                first = details;
            } else if (tool == SCOUT_CAL_RID) {
                scout_cal_result_lines(tool,&cal->result,details,measurement);
                first = details;
                second = measurement;
                if (cal->result.signal) action = "Use results";
            } else {
                first = "Listening for the reference signal.";
            }
            break;
        case SCOUT_CAL_REVIEW:
        case SCOUT_CAL_SAVED:
            heading = stage == SCOUT_CAL_SAVED ? "Reference saved" :
                      cal->save_failed ? "Save failed. Try again." : "Review reference";
            scout_cal_result_lines(tool,&cal->result,details,measurement);
            first = details;
            second = measurement;
            action = stage == SCOUT_CAL_SAVED ? "Run again" : "Save reference";
            break;
        case SCOUT_CAL_FAILED:
            heading = tool == SCOUT_CAL_RID || cal->baseline_ready ?
                      "Reference unconfirmed" : "Baseline unavailable";
            first = tool == SCOUT_CAL_RID ? "Check that your beacon is active." :
                    cal->baseline_ready ? "Check the link and try again." : "Try again with your source off.";
            action = "Try again";
            break;
        }
        char saved_primary[48] = "", saved_secondary[48] = "", saved_floor[42] = "";
        if (cal->saved_valid && stage != SCOUT_CAL_SAVED) {
            scout_cal_result_lines(tool,&cal->saved,saved_primary,saved_secondary);
            if (tool != SCOUT_CAL_RID) snprintf(saved_floor,sizeof(saved_floor),"Saved quiet floor %+d dB rel.",cal->saved.floor / 100);
        }
        const scout_bg_label_t labels[] = {
            {16,46,heading,teal,CYD_FONT_UI},
            {16,69,first,white,CYD_FONT_SMALL},
            {16,88,second,white,CYD_FONT_SMALL},
            {16,109,baseline,muted,CYD_FONT_SMALL},
            {16,134,saved_primary[0] ? "Saved reference" : "",teal,CYD_FONT_SMALL},
            {16,151,saved_primary,muted,CYD_FONT_SMALL},
            {16,168,saved_secondary,muted,CYD_FONT_SMALL},
            {16,185,saved_floor,muted,CYD_FONT_SMALL},
        };
        scout_background(41,SCOUT_BUTTON_Y,bg,labels,sizeof(labels)/sizeof(labels[0]));
        if (action) {
            scout_round(16,SCOUT_BUTTON_Y,card_w,SCOUT_BUTTON_H,8,button);
            scout_center(16,SCOUT_BUTTON_Y+7,card_w,action,white,button);
        }
    }
    if (buffered) cyd_frame_end(0,0);
    scout.last_draw = now;
    scout.dirty = false;
#endif
}

static void scout_rid_distance(char *out, size_t size, const scout_rid_report_t *r) {
    int64_t dlon = (int64_t)r->lon - r->pilot_lon;
    if (dlon > 1800000000) dlon -= 3600000000LL;
    if (dlon < -1800000000) dlon += 3600000000LL;
    /* 10^-7 degree of latitude is 0.01113 m. Flat-earth: fine at drone range. */
    const float y = ((int64_t)r->lat - r->pilot_lat) * 0.01113195f;
    const float x = dlon * 0.01113195f * cosf(r->lat * 1.7453293e-9f);
    const unsigned metres = (unsigned)sqrtf(x * x + y * y);
    if (metres < 10000) snprintf(out,size,"%u m",metres);
    else snprintf(out,size,"%u km",metres / 1000);
}

enum { SCOUT_RID_LINES = 8 };   /* menu preview only; details stream every field through bounded pages */
static int scout_rid_measure(const char *s) { return cyd_label_width(s,CYD_FONT_SMALL); }
static unsigned scout_rid_details(const scout_rid_entry_t *entry,int64_t now,char lines[SCOUT_RID_LINES][48]) {
    (void)now;
    scout_rid_page_t page={.capacity=SCOUT_RID_LINES,.pixels=cyd_width()-48,.measure=scout_rid_measure};
    if(entry->packet.title) scout_rid_page_field(&page,"Name match",entry->packet.report.id);
    else scout_rid_visit(&entry->packet,scout_rid_page_field,&page);
    const unsigned n=page.count<SCOUT_RID_LINES?page.count:SCOUT_RID_LINES;
    for(unsigned i=0;i<n;i++)strcpy(lines[i],page.lines[i]);
    return n;
}

static unsigned scout_fleet_page;
static unsigned scout_fleet_rows(void) { return (unsigned)((cyd_height()-102)/54); }
static void scout_fleet_input(int x, int y, int64_t now) {
    if (y < 64 && y >= 41 && x >= cyd_width()-72) {
        scout_fleet_view = !scout_fleet_view; scout.dirty = true;
    } else if (scout_fleet_view && y >= cyd_height()-34) {
        const unsigned rows = scout_fleet_rows();
        scout_fleet_page = (scout_fleet_page+1)*rows < scout_fleet.count ? scout_fleet_page+1 : 0;
        scout.dirty = true;
    } else if (scout_fleet_view && y >= 64) {
        const unsigned row = (unsigned)(y-64)/54;
        const unsigned i = scout_fleet_page*scout_fleet_rows()+row;
        if (row < scout_fleet_rows() && i < scout_fleet.count) {
            scout_fleet.entry[i].friendly ^= 1;
            scout_fleet_dirty = true;
            const bool saved = scout_fleet_save();
            scout_toast(saved ? (scout_fleet.entry[i].friendly ? "Operator saved as friend" : "Operator friend removed") :
                        "Save failed; change is temporary",CYD_RGB(64,218,190),now);
            scout.dirty = true;
        }
    }
}
/* Bind actions to the contact drawn under the tap, even if the receiver reuses its slot. */
typedef struct {
    uint8_t source[6], transport, index;
    uint32_t key;
    int top, bottom;
} scout_rid_hit_t;
static SCOUT_ALERT_RAM scout_rid_hit_t scout_rid_hits[2 * SCOUT_RID_CAPACITY];
static unsigned scout_rid_hit_count;
static SCOUT_ALERT_RAM scout_rid_entry_t scout_rid_selected;
static bool scout_rid_tracking;
static int scout_rid_peak;

static const scout_rid_entry_t *scout_rid_entry(unsigned index) {
    if (!scout_rid) return NULL;
    return index < SCOUT_RID_CAPACITY ? &scout_rid->aircraft[index] :
                                      &scout_rid->names[index-SCOUT_RID_CAPACITY];
}
static const scout_rid_entry_t *scout_rid_selected_live(int64_t now) {
    if(scout_rid_from_log)return NULL;
    const scout_rid_packet_t *selected = &scout_rid_selected.packet;
    for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; i++) {
        const scout_rid_entry_t *entry = selected->title ? &scout_rid->names[i] : &scout_rid->aircraft[i];
        const scout_rid_packet_t *p = &entry->packet;
        if (!scout_rid_fresh(entry,now)) continue;
        if (p->transport != selected->transport) continue;  /* RSSI scales differ between radios */
        if (scout_rid_identity_changed(&selected->report,&p->report)) continue;
        if (scout_rid_same_radio(p,selected) ||
            (!selected->title && selected->report.id[0] && !strcmp(selected->report.id,p->report.id)))
            return entry;
    }
    return NULL;
}

static bool scout_remote_id_input(int x, int y, int64_t now) {
    if (SCOUT_TOUCH && scout_rid_detail_open) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        const int left = WATCH_CONTENT_X, right = left + WATCH_CONTENT_W, bottom = WATCH_HOME_FOOT_Y;
        const bool back = x >= WATCH_SAFE && x < WATCH_SAFE + WATCH_HEADER_BACK_W && y >= WATCH_HOME_HEAD_Y && y < WATCH_HOME_HEAD_Y+WATCH_HOME_HEAD_H;
#else
        const int left = 12, right = cyd_width()-12, bottom = cyd_height()-36;
        const bool back = x >= 8 && x < 66 && y >= 6 && y < 34;
#endif
        if (back) {
            scout_rid_detail_open = false;
        } else if (x >= left && x < right && y >= bottom
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
                   && y < bottom + WATCH_HOME_FOOT_H
#endif
        ) {
            const unsigned button = (unsigned)(((x-left+1)*4-1)/(right-left));
            const scout_rid_entry_t *live = scout_rid_selected_live(now);
            const scout_rid_packet_t *p = live ? &live->packet : &scout_rid_selected.packet;
            if (button == 0) {
                if(scout_rid_from_log){scout_toast("Saved record has no live RSSI",CYD_RGB(255,192,96),now);return true;}
                scout_rid_tracking = !scout_rid_tracking;
                scout_rid_peak = live ? p->rssi : -128;
            } else if (button == 1) {
                if (p->title || !p->report.operator_id[0]) {
                    scout_toast("Needs operator ID",CYD_RGB(255,192,96),now);
                } else {
                    scout_fleet_dirty |= scout_fleet_observe(&scout_fleet,&p->report);
                    const int i = scout_fleet_find(&scout_fleet,&p->report);
                    if (i < 0) scout_toast("Fleet is full",CYD_RGB(255,192,96),now);
                    else {
                        scout_fleet.entry[i].friendly ^= 1;
                        scout_fleet_dirty = true;
                        const bool saved = scout_fleet_save();
                        scout_toast(saved ? (scout_fleet.entry[i].friendly ? "Added as fleet friend" : "Fleet friend removed") :
                                    "Fleet save pending",CYD_RGB(64,218,190),now);
                    }
                }
            } else if (button == 2) {
                const bool muted = live && scout_rid_stable(p) &&
                    scout_hush_add(&scout_zero,CYD_SIGNAL_REMOTE_ID,scout_rid_key(p),scout_rid_level(p->rssi),now);
                scout_toast(muted ? (p->report.operator_id[0] ? "Operator ignored for 10 min" : "Ignored for 10 min") :
                            "No new ignore added",CYD_RGB(255,192,96),now);
            } else scout_rid_detail_offset++;
        } else return true;
        scout.dirty = true;
        return true;
    }
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (scout.page == SCOUT_REMOTE_ID) {
        if (x < WATCH_CONTENT_X || x >= WATCH_CONTENT_X + WATCH_CONTENT_W ||
            y < WATCH_HOME_FOOT_Y || y >= WATCH_HOME_FOOT_Y + WATCH_HOME_FOOT_H) return false;
        const scout_rid_entry_t *records[SCOUT_RID_CAPACITY];
        const unsigned count = apostle_rid_records(now, records);
        if (count) {
            if (x < CYD_W / 2) apostle_rid_focus = (apostle_rid_focus + 1) % count;
            else {
                scout_rid_selected = *records[apostle_rid_focus % count];
                scout_rid_from_log = false;
                scout_rid_detail_open = true;
                scout_rid_tracking = false;
                scout_rid_detail_offset = 0;
            }
            scout.dirty = true;
        }
        return true;
    }
#endif
    if ((y >= 41 && y < 64 && x >= cyd_width()-72) || (scout_fleet_view && y >= 64)) {
        scout_fleet_input(x,y,now);
        return true;
    }
    if (!SCOUT_TOUCH || scout_fleet_view || x < 12 || x >= cyd_width()-12) return false;
    for (unsigned i = 0; i < scout_rid_hit_count; i++) {
        const scout_rid_hit_t *hit = &scout_rid_hits[i];
        if (y < hit->top || y >= hit->bottom) continue;
        const scout_rid_entry_t *entry = scout_rid_entry(hit->index);
        if (entry && scout_rid_fresh(entry,now) && entry->packet.transport == hit->transport &&
            !memcmp(entry->packet.source,hit->source,sizeof(hit->source)) && scout_rid_key(&entry->packet) == hit->key) {
            scout_rid_selected = *entry;
            scout_rid_from_log=false;
            scout_rid_detail_open = true;
            scout_rid_tracking = false;
            scout_rid_detail_offset = 0;
            scout.dirty = true;
        }
        return true;
    }
    return false;
}

static void scout_draw_rid_detail(int64_t now) {
    const int width = cyd_width(), height = cyd_height();
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    const int inset = WATCH_CONTENT_X, top = WATCH_CONTENT_Y, stop = WATCH_CONTENT_B, bottom = WATCH_HOME_FOOT_Y;
    const uint16_t accent = CYD_RGB(83,149,255), bg = WATCH_BG, button = WATCH_LANE_BG;
    const uint16_t white = WATCH_VALUE, muted = WATCH_DIM;
    (void)height;
#else
    const int inset = 16, top = 44, stop = height - 44, bottom = height - 34;
    const uint16_t accent = scout_page_accent(), bg = SCOUT_THEME_BG(accent), button = SCOUT_THEME_BUTTON(accent);
    const uint16_t white = CYD_RGB(238,243,250), muted = CYD_RGB(145,161,182);
#endif
    const scout_rid_entry_t *live = scout_rid_selected_live(now);
    if (live) scout_rid_selected = *live;
    const scout_rid_packet_t *p = &scout_rid_selected.packet;
    const char *id = p->title ? p->title : p->report.id[0] ? p->report.id : "Remote ID contact";
    const bool buffered = cyd_frame_begin();
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    cyd_watch_chrome("REMOTE ID DETAILS", WATCH_AMBER, NULL);
    cyd_watch_back();
#else
    const scout_bg_label_t heading[] = {{SCOUT_TITLE_X,8,"Remote ID details",accent,CYD_FONT_UI}};
    scout_background(0,height,bg,heading,1);
    scout_back_button(button,white);
#endif
    const int inner = width - 2 * inset;
    cyd_label(inset,top,id,white,bg,scout_fit_font(id,inner));
    char signal[48];
    if (live && now-live->seen < 6000000) {
        if (scout_rid_tracking && p->rssi > scout_rid_peak) scout_rid_peak = p->rssi;
        if (scout_rid_tracking) snprintf(signal,sizeof(signal),"%d dBm   Best %d dBm",p->rssi,scout_rid_peak);
        else snprintf(signal,sizeof(signal),"%d dBm   %s",p->rssi,p->transport == 3 ? "Bluetooth" : "Wi-Fi");
    } else strcpy(signal,scout_rid_from_log?"Saved RID record":"Waiting for signal");
    cyd_label(inset,top+20,signal,muted,bg,CYD_FONT_SMALL);
    const int bar_w = inner;
    if (scout_rid_tracking) {
        int fill = live && now-live->seen < 6000000 ? (p->rssi+100)*bar_w/65 : 0;
        if (fill < 0) fill = 0;
        if (fill > bar_w) fill = bar_w;
        cyd_fill(inset,top+38,bar_w-72,5,button);
        if(fill>bar_w-72)fill=bar_w-72;
        if (fill) cyd_fill(inset,top+38,fill,5,accent);
    }

    unsigned rows=(unsigned)((stop-top-57)/16);if(rows<1)rows=1;if(rows>20)rows=20;
    scout_rid_page_t page={.first=scout_rid_detail_offset*rows,.capacity=rows,.pixels=inner,.measure=scout_rid_measure};
    if(p->title)scout_rid_page_field(&page,"Name match (not RID)",p->report.id);
    else scout_rid_visit(p,scout_rid_page_field,&page);
    if(scout_rid_from_log){
        const scout_rid_log_entry_t *e=&scout_rid_log_entries[scout_rid_history_selected];
        scout_rid_log_metadata(e,scout_rid_page_field,&page);
    }else{
        scout_rid_field(scout_rid_page_field,&page,"Received packets","%lu",(unsigned long)scout_rid_selected.packets);
        if(scout_rid_selected.location_seen)scout_rid_field(scout_rid_page_field,&page,"Location last received","%lld s ago",(long long)((now-scout_rid_selected.location_seen)/1000000));
        if(scout_rid_selected.system_seen)scout_rid_field(scout_rid_page_field,&page,"System last received","%lld s ago",(long long)((now-scout_rid_selected.system_seen)/1000000));
    }
    if(!p->title && (p->report.fields & (SCOUT_RID_POSITION|SCOUT_RID_PILOT))==(SCOUT_RID_POSITION|SCOUT_RID_PILOT)){
        char distance[24];scout_rid_distance(distance,sizeof(distance),&p->report);
        scout_rid_page_field(&page,"Distance from reference",distance);
    }
    const unsigned pages=page.count && rows?(page.count+rows-1)/rows:1;
    if(scout_rid_detail_offset>=pages){scout_rid_detail_offset=0;if(buffered)cyd_frame_end(0,0);scout.dirty=true;return;}
    char paging[24];snprintf(paging,sizeof(paging),"%u / %u",scout_rid_detail_offset+1,pages);
    cyd_label(width-inset-cyd_label_width(paging,CYD_FONT_SMALL),top+38,paging,muted,bg,CYD_FONT_SMALL);
    for(unsigned row=0;row<rows && page.first+row<page.count;row++)
        cyd_label(inset,top+57+(int)row*16,page.lines[row],white,bg,CYD_FONT_SMALL);
    const char *const actions[] = {scout_rid_tracking ? "Stop RSSI" : "RSSI hunt",
                                   scout_fleet_friend(p) ? "Unfriend" : "Add fleet", "Ignore", "Next"};
    for (unsigned i = 0; i < 4; i++) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        const int x = inset+(int)i*inner/4, end = inset+(int)(i+1)*inner/4;
        const char *const compact[] = {scout_rid_tracking ? "Stop" : "RSSI", "Fleet", "Ignore", "Next"};
        scout_watch_action(x,bottom,end-x-3,WATCH_HOME_FOOT_H,compact[i],button,i == 3 && pages == 1 ? muted : white);
        (void)actions;
#else
        const int x = 12+(int)i*(width-24)/4, end = 12+(int)(i+1)*(width-24)/4;
        scout_round(x,bottom,end-x-3,29,6,button);
        cyd_label(x+(end-x-3-cyd_label_width(actions[i],CYD_FONT_SMALL))/2,height-26,actions[i],
                  i == 3 && pages == 1 ? muted : white,button,CYD_FONT_SMALL);
#endif
    }
    if (buffered) cyd_frame_end(0,0);
    scout.last_draw = now;
    scout.dirty = false;
}

static void scout_draw_rid_history(int64_t now) {
    (void)now;
    const int width=cyd_width(),height=cyd_height();const unsigned rows=(height-102)/45;
    const uint16_t bg=CYD_RGB(10,14,20),white=CYD_RGB(238,243,250),muted=CYD_RGB(145,161,182),button=CYD_RGB(27,38,54);
    const bool buffered=cyd_frame_begin();const scout_bg_label_t title={SCOUT_TITLE_X,8,"RID history",white,CYD_FONT_UI};
    scout_background(0,height,bg,&title,1);scout_back_button(button,white);
    for(unsigned row=0;row<rows;row++){
        unsigned i=scout_rid_history_page*rows+row;if(i>=scout_rid_log_count)break;
        const scout_rid_log_entry_t *e=&scout_rid_log_entries[i];const int y=48+(int)row*45;
        scout_round(12,y,width-24,40,6,button);
        const char *id=e->packet.report.id[0]?e->packet.report.id:"RID without identifier";
        cyd_label(20,y+4,id,white,button,scout_fit_font(id,width-40));
        char seen[40];snprintf(seen,sizeof(seen),"Boot %lu / %lus  %d dBm",(unsigned long)e->seen_boot,(unsigned long)e->seen_seconds,e->packet.rssi);
        cyd_label(20,y+24,seen,muted,button,CYD_FONT_SMALL);
    }
    if(!scout_rid_log_count)cyd_label(16,60,"No RID records saved",white,bg,CYD_FONT_SMALL);
    char state[48];snprintf(state,sizeof(state),scout_rid_log_fault?"RID save pending - check storage":scout_rid_log_full?"RID log full - Save to SD":"%u / %u RID records",scout_rid_log_count,SCOUT_RID_LOG_CAPACITY);
    cyd_label(12,height-54,state,muted,bg,CYD_FONT_SMALL);
    const char *actions[]={"Previous","Next"};for(unsigned i=0;i<2;i++){int x=i?width/2+6:12;scout_round(x,height-34,width/2-18,28,6,button);cyd_label(x+8,height-27,actions[i],white,button,CYD_FONT_SMALL);}
    if(buffered)cyd_frame_end(0,0);
    scout.dirty=false;scout.last_draw=now;
}
static void scout_rid_history_input(int x,int y,int64_t now) {
    const unsigned rows=(cyd_height()-102)/45;
    if(x>=8 && x<66 && y>=6 && y<34){scout_rid_history_open=false;scout.dirty=true;return;}
    if(y>=cyd_height()-36){if(x<cyd_width()/2){if(scout_rid_history_page)scout_rid_history_page--;}else if((scout_rid_history_page+1)*rows<scout_rid_log_count)scout_rid_history_page++;scout.dirty=true;return;}
    if(y>=48 && x>=12 && x<cyd_width()-12){unsigned i=scout_rid_history_page*rows+(unsigned)(y-48)/45;
        if(i<scout_rid_log_count){scout_rid_history_selected=i;memset(&scout_rid_selected,0,sizeof(scout_rid_selected));scout_rid_selected.packet=scout_rid_log_entries[i].packet;scout_rid_detail_open=true;scout_rid_from_log=true;scout_rid_detail_offset=0;scout_rid_tracking=false;scout.dirty=true;}}
    (void)now;
}

static void scout_draw_remote_id(int64_t now) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (scout_rid_detail_open) { scout_draw_rid_detail(now); return; }
#endif
#if SCOUT_APOSTLE_UI
    apostle_rid(now);
    scout.last_draw = now;
    scout.dirty = false;
    return;
#endif
    if (SCOUT_TOUCH && scout_rid_detail_open) { scout_draw_rid_detail(now); return; }
    scout_rid_hit_count = 0;
    const int width = cyd_width(), height = cyd_height();
    const int top = 64, pitch = SCOUT_NARROW ? 70 : cyd_landscape() ? 42 : 54;
    const unsigned max_shown = (unsigned)((height - top) / pitch);
    const uint16_t accent = scout_page_accent();
    const uint16_t bg = SCOUT_THEME_BG(accent), button = SCOUT_THEME_BUTTON(accent), card = SCOUT_THEME_CARD(accent);
    const uint16_t white = CYD_RGB(238,243,250), muted = CYD_RGB(145,161,182);
    const bool buffered = scout.dirty && cyd_frame_begin();
    if (scout.dirty) {
        const scout_bg_label_t title[] = {{SCOUT_TITLE_X,8,"RemoteID Check",scout_page_accent(),CYD_FONT_TITLE}};
        scout_background(0,41,bg,title,1);
        scout_back_button(button,white);
    }
    char status[40];
    if (scout_rid && scout_rid->ble_window)
        snprintf(status,sizeof(status),"Bluetooth scan");
    else if (scout_rid)
        snprintf(status,sizeof(status),scout_rid->ble_enabled ? "Scanning Wi-Fi ch %u" :
                 SCOUT_NARROW ? "Wi-Fi ch %u, no BLE" : "Wi-Fi ch %u / BLE unavailable", scout_rid->channel);
    else
        snprintf(status,sizeof(status),"Radio unavailable");
    const scout_bg_label_t sub[] = {{16,44,scout_fleet_view ? "Tap to friend" : status,muted,CYD_FONT_SMALL}};
    scout_background(41,top,bg,sub,1);
    const scout_bg_label_t toggle[] = {{width-66,44,scout_fleet_view ? "Live" : "Fleet",white,CYD_FONT_SMALL}};
    scout_pill(width-72,41,60,21,button,toggle,1);
    if (scout_fleet_view) {
        scout_background(top,height,bg,NULL,0);
        const unsigned rows = scout_fleet_rows();
        for (unsigned row = 0; row < rows; row++) {
            const unsigned i = scout_fleet_page*rows+row;
            if (i >= scout_fleet.count) break;
            const scout_fleet_entry_t *e = &scout_fleet.entry[i];
            char second[48];
            snprintf(second,sizeof(second),"%s / tap to %s",e->friendly ? "Friend" : "Observed",
                     e->friendly ? "unfriend" : "friend");
            const int y = top+(int)row*54;
            const scout_bg_label_t labels[] = {{20,y+6,e->operator_id,e->friendly ? accent : white,CYD_FONT_SMALL},
                                               {20,y+28,second,white,CYD_FONT_SMALL}};
            scout_pill(12,y,width-24,50,card,labels,2);
        }
        const scout_bg_label_t footer[] = {{16,height-26,"Next",white,CYD_FONT_SMALL}};
        scout_pill(12,height-34,width-24,30,button,footer,1);
        if (!scout_fleet.count) {
            const scout_bg_label_t empty[] = {{16,78,"No operator IDs saved yet",muted,CYD_FONT_SMALL}};
            scout_background(top,height-38,bg,empty,1);
        }
        if (buffered) cyd_frame_end(0,0);
        scout.last_draw = now; scout.dirty = false; return;
    }
    unsigned shown = 0, waiting = scout_rid_recent(now) + scout_rid_names(now), layout = 0;
    if (waiting > max_shown) waiting = max_shown;
    int y = top, next;
    /* Remote ID first, then name matches. */
    for (unsigned i = 0; scout_rid && i < 2 * SCOUT_RID_CAPACITY && waiting; ++i, y = next) {
        next = y;
        const scout_rid_entry_t *entry = i < SCOUT_RID_CAPACITY ? &scout_rid->aircraft[i] :
                                                                 &scout_rid->names[i - SCOUT_RID_CAPACITY];
        if (!scout_rid_fresh(entry,now)) continue;
        const scout_rid_packet_t *p = &entry->packet;
        shown++;
        waiting--;
        /* Flight details open under the card while every aircraft still fits on the page. */
        char extra[SCOUT_RID_LINES][48];
        const int base = SCOUT_NARROW ? 58 : 40, line_h = SCOUT_SHORT ? 15 : 16;
        unsigned lines_shown = scout_rid_details(entry,now,extra);
        const int room = height-y-base-8-(int)waiting*pitch;
        if ((int)lines_shown*line_h > room) lines_shown = room > 0 ? (unsigned)(room/line_h) : 0;
        const int card_h = lines_shown ? base + (int)lines_shown * line_h + 4 : pitch - 4;
        next = y + card_h + 4;
        layout = layout * 16 + lines_shown + 1;
        char details[48], signal[32];
        const char *transport = p->title ? (p->transport == 3 ? "Bluetooth match" : "Wi-Fi match") :
                                p->transport == 3 ? "Bluetooth" : p->transport == 2 ? "Wi-Fi NAN" : "Wi-Fi Beacon";
        const char *maker = SCOUT_NARROW ? rust_scout_rid_maker(&p->report) : NULL;
        const unsigned age = (unsigned)((now-entry->seen)/1000000);
        /* Narrow: ID, transport and signal / age on three lines; IDs too wide for the UI font use the small one. */
        const char *id = p->title ? p->title : p->report.id[0] ? p->report.id : SCOUT_NARROW ? "Waiting for ID" : "Waiting for aircraft ID";
        if (SCOUT_NARROW) {
            snprintf(details,sizeof(details),"%s%s%s",maker ? maker : "",maker ? "  /  " : "",transport);
            snprintf(signal,sizeof(signal),"%d dBm  /  %u s",p->rssi,age);
        } else {
            snprintf(details,sizeof(details),"%s  /  %d dBm  /  %u s",transport,p->rssi,age);
            signal[0] = '\0';
        }
        /* A21: a serial seen on earlier visits says how often. */
        const int sighting = p->title ? -1 : scout_sighting_find(p->report.id);
        if (sighting >= 0 && scout_sightings.entry[sighting].count > 1) {
            const size_t used = strlen(details);
            snprintf(details + used, sizeof(details) - used, "  /  %ux", scout_sightings.entry[sighting].count);
        }
        /* Red on the ID too: it stays visible when the details are closed. */
        const uint16_t alarm = !p->title && p->report.status == SCOUT_RID_EMERGENCY ? CYD_RGB(255,70,60) : white;
        const cyd_font_t id_font = SCOUT_NARROW ? scout_fit_font(id,width-40) : CYD_FONT_UI;
        const int id_x = cyd_label_width(id,id_font) > width-40 ? 14 : 20;   /* a full serial needs the margin */
        scout_bg_label_t lines[3+SCOUT_RID_LINES] = {
            {id_x,y+3,id,alarm,id_font},
            {20,y+22,details,muted,CYD_FONT_SMALL},
            {20,y+40,signal,muted,CYD_FONT_SMALL},
        };
        for (unsigned line = 0; line < lines_shown; ++line)
            lines[3+line] = (scout_bg_label_t){20,y+base+(int)line*line_h,extra[line],line ? white : alarm,CYD_FONT_SMALL};
        static uint32_t last_layout[2 * SCOUT_RID_CAPACITY];
        if (scout.dirty || last_layout[i] != layout) {   /* new page or moved cards: clear around them */
            last_layout[i] = layout;
            scout_background(y,height,bg,NULL,0);
        }
        if (SCOUT_TOUCH) {
            scout_rid_hit_t *hit = &scout_rid_hits[scout_rid_hit_count++];
            *hit = (scout_rid_hit_t){.transport=p->transport,.index=(uint8_t)i,.key=scout_rid_key(p),
                                     .top=y,.bottom=y+card_h};
            memcpy(hit->source,p->source,sizeof(hit->source));
        }
        scout_pill(12,y,width-24,card_h,card,lines,3+lines_shown);
        scout_background(next-4,next,bg,NULL,0);
    }
    const int clear_from = y;
    const scout_bg_label_t idle[] = {{16,top+11,SCOUT_NARROW ? "No drones yet" : "No Remote ID or drone names",muted,CYD_FONT_UI}};
    scout_background(clear_from,height,bg,idle,shown || !scout_rid ? 0 : 1);
    if (buffered) cyd_frame_end(0,0);
    scout.last_draw = now;
    scout.dirty = false;
}

/* Menu tool icons, 14 x 14 at (x, y), drawn with fills only. */
enum { SCOUT_ICON_SPECTRUM, SCOUT_ICON_SETTINGS, SCOUT_ICON_LOG, SCOUT_ICON_ALERTS, SCOUT_ICON_COMPOSITE };
static void scout_icon(unsigned icon, int x, int y, uint16_t c) {
    switch (icon) {
    case SCOUT_ICON_SPECTRUM: {   /* bars */
        static const uint8_t h[] = {6, 12, 8, 14, 5};
        for (int i = 0; i < 5; i++) cyd_fill(x + i * 3, y + 14 - h[i], 2, h[i], c);
        break;
    }
    case SCOUT_ICON_SETTINGS:     /* three sliders */
        for (int i = 0; i < 3; i++) {
            cyd_fill(x, y + 2 + i * 5, 14, 1, c);
            cyd_fill(x + (i == 1 ? 9 : i ? 5 : 2), y + i * 5, 3, 5, c);
        }
        break;
    case SCOUT_ICON_LOG:          /* list */
        for (int i = 0; i < 3; i++) { cyd_fill(x, y + 1 + i * 5, 2, 2, c); cyd_fill(x + 4, y + 1 + i * 5, 10, 2, c); }
        break;
    case SCOUT_ICON_ALERTS:       /* speaker with waves */
        cyd_fill(x, y + 5, 3, 4, c);
        for (int i = 0; i < 4; i++) cyd_fill(x + 3 + i, y + 5 - i, 1, 4 + 2 * i, c);
        cyd_fill(x + 9, y + 5, 1, 4, c);
        cyd_fill(x + 12, y + 3, 1, 8, c);
        break;
    case SCOUT_ICON_COMPOSITE:    /* a screen */
        cyd_fill(x, y + 2, 14, 9, c);
        cyd_fill(x + 2, y + 4, 10, 5, CYD_RGB(27,38,54));
        cyd_fill(x + 5, y + 12, 4, 2, c);
        break;
    }
}

static void scout_draw_all(int64_t now) {
#if SCOUT_APOSTLE_UI
    apostle_monitor(now);
    scout.last_draw = now;
    scout.dirty = false;
    return;
#endif
    const bool landscape = cyd_landscape();
    const int width = cyd_width(), height = cyd_height();
    const uint16_t bg = CYD_RGB(10,14,20), button = CYD_RGB(27,38,54), card = CYD_RGB(17,24,35);
    const uint16_t white = CYD_RGB(238,243,250), muted = CYD_RGB(145,161,182), teal = CYD_RGB(64,218,190);
    const char *const names[] = {"Analog Video", "Digital Video", "Control Links", "Remote ID"};
    const char *const phases[] = {"Sweeping analog video", "Checking digital activity",
                                  "Sweeping control links", "Listening for Remote ID", "Resting to save power"};
    /* Short screens put the phase on the title row instead of the version. */
    const char *phase = phases[scout.all.phase];
    char zeroed[40], drfsr_phase[44];
    if (now < scout_zero.until) phase = "Zeroing: learning signals";
    else if (scout_zero.count) {
        static const char *const short_phases[] = {"Analog", "Digital", "Control", "Remote ID", "Resting"};
        snprintf(zeroed,sizeof(zeroed),"%s  /  %u friendly",short_phases[scout.all.phase],scout_zero.count);
        phase = zeroed;
    }
    if (scout_dji_warning()) phase = "DJI link / no RID heard";
    else if (now >= scout_zero.until) {
        scout_drfsr_result_t drfsr;
        if (scout_drfsr_classify_live(now, &drfsr) &&
            (drfsr.cards_fused >= 2 || drfsr.top_prob_pct[0] >= 45 || drfsr.ambiguous_sibling)) {
            scout_drfsr_format_label(&drfsr, drfsr_phase, sizeof(drfsr_phase));
            if (drfsr_phase[0]) phase = drfsr_phase;
        }
    }
    /* LiPo boards: the charge replaces the version (portrait); short screens get the icon alone above the phase. */
    char warning[64];
    scout_warning_text(warning, sizeof(warning), now);
    if (warning[0]) phase = warning;
    int battery = 0;
    bool charging = false;
    const bool on_battery = scout_battery(&battery, &charging);
    char battery_text[8];
    snprintf(battery_text, sizeof(battery_text), "%d%%", battery);
    /* The time, once set: beside the phase, or in place of the version on a narrow panel. */
    char clock[24] = "";
    if (scout_clock_now(now)) { clock_short_text(&scout_clock,scout_clock_now(now),scout_clock_now(now),clock); clock[5] = '\0'; }
    const char *corner = on_battery ? battery_text : SCOUT_NARROW && *clock ? clock : SCOUT_VERSION_LABEL;
    const uint16_t battery_color = charging ? teal : battery > 50 ? CYD_RGB(0,230,90) :
                                   battery > 20 ? CYD_RGB(255,210,0) : CYD_RGB(255,70,60);
    const int corner_x = width-(SCOUT_NARROW ? 8 : 16)-cyd_label_width(corner,CYD_FONT_SMALL);
    const scout_bg_label_t heading[] = {
        {16,9,"SignalScout",white,CYD_FONT_TITLE},
        {24+cyd_label_width("SignalScout",CYD_FONT_TITLE),14,
         SCOUT_DEVICE == DEVICE_TOUCH169 && on_battery ? SCOUT_VERSION_LABEL : "",muted,CYD_FONT_SMALL},
        SCOUT_SHORT ? (scout_bg_label_t){width-16-cyd_label_width(phase,CYD_FONT_SMALL),14,phase,muted,CYD_FONT_SMALL} :
            /* Narrow (172 px): an 8 px margin keeps the version clear of the 106-px "SignalScout" title. */
            (scout_bg_label_t){corner_x,14,corner,on_battery ? battery_color : muted,CYD_FONT_SMALL},
        {16,35,SCOUT_SHORT ? "" : phase,warning[0] ? CYD_RGB(255,192,96) : muted,CYD_FONT_SMALL},
        SCOUT_SHORT ? (scout_bg_label_t){127,14,clock,white,CYD_FONT_SMALL} :
            (scout_bg_label_t){width-16-cyd_label_width(clock,CYD_FONT_SMALL),35,SCOUT_NARROW || warning[0] ? "" : clock,white,CYD_FONT_SMALL},
    };
    /* Narrow panels split each result over two lines instead of "label / MHz". */
    char analog[24] = "", digital[40] = "", digital_mhz[16] = "", remote[28] = "";
    const scout_rf_hit_t rf = scout.all.digital.shown;
    const scout_channel_t ch = scout_channels[scout.all.analog_channel];
    if (scout.all.analog_at && now - scout.all.analog_at < SCOUT_ALL_ANALOG_AGE_US &&
        !scout_friendly(CYD_SIGNAL_ANALOG,ch.mhz,SCOUT_LEVEL_LIKELY,now)) {
        if (fpv_inverted(scout.all.analog_polarity))   /* narrow panels drop "MHz" to make room */
            snprintf(analog,sizeof(analog),SCOUT_NARROW ? "%s / %u INV" : "%s / %u MHz INV",ch.name,ch.mhz);
        else snprintf(analog,sizeof(analog),"%s / %u MHz",ch.name,ch.mhz);
    }
    if (rf.kind && rf.mhz && !scout_friendly(CYD_SIGNAL_DIGITAL,rf.mhz,scout_digital_level(&rf),now)) {
        const char *label = scout_rf_name(rf.kind);
        if (SCOUT_NARROW) {
            snprintf(digital,sizeof(digital),"%s",label);
            snprintf(digital_mhz,sizeof(digital_mhz),"%u MHz",rf.mhz);
        } else snprintf(digital,sizeof(digital),"%s / %u MHz",label,rf.mhz);
    }
    const bool elrs = scout.control.elrs_hops >= 2 && now - scout.control.elrs_at < SCOUT_CONTROL_AGE_US &&
                      !scout_friendly(CYD_SIGNAL_CONTROL,1,scout_control_level(scout.control.elrs.dbfs),now);
    const bool dji = scout.control.dji_matches >= 2 && now - scout.control.dji_at < SCOUT_CONTROL_AGE_US &&
                     !scout_friendly(CYD_SIGNAL_CONTROL,2,scout_control_level(scout.control.dji.dbfs),now);
    const unsigned remote_count = scout_rid_wanted_count(scout_rid ? scout_rid->aircraft : NULL,now);
    const unsigned name_count = scout_rid_wanted_count(scout_rid ? scout_rid->names : NULL,now);
    if (remote_count) scout_rid_now_text(remote,sizeof(remote),remote_count,
                                         scout_rid ? scout_rid_newest_age(scout_rid->aircraft,now) : 0,SCOUT_NARROW ? "drone" : "Remote ID");
    else if (name_count) scout_rid_now_text(remote,sizeof(remote),name_count,
                                            scout_rid ? scout_rid_newest_age(scout_rid->names,now) : 0,"drone name");
    const char *const results[] = {analog, digital,
        elrs && dji ? (SCOUT_NARROW ? "Likely ELRS" : "ELRS and DJI-like activity") :
        elrs ? "Likely ELRS" : dji ? "DJI-like activity" : "",
        remote};
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
    char analog_short[16] = "--", digital_short[16] = "--", rid_short[20] = "--";
    if (analog[0]) snprintf(analog_short, sizeof(analog_short), "%u MHz", ch.mhz);
    if (digital[0]) snprintf(digital_short, sizeof(digital_short), "%u MHz", rf.mhz);
    if (remote_count) snprintf(rid_short, sizeof(rid_short), "%u seen", remote_count);
    else if (name_count) snprintf(rid_short, sizeof(rid_short), "%u names", name_count);
    const char *const short_names[] = {"Analog", "Digital", "Control", "Remote ID"};
    const char *const values[] = {analog_short, digital_short, elrs && dji ? "ELRS / DJI" :
                                  elrs ? "Likely ELRS" : dji ? "DJI-like" : "--", rid_short};
    const bool compact_frame = cyd_frame_begin();
    cyd_fill(0, 0, width, height, bg);
    cyd_text(4, 3, "SignalScout", white, bg, 1);
    static const char *const scan_phase[] = {"Analog", "Digital", "Control", "Remote ID", "Resting"};
    const char *status = now < scout_zero.until ? "Zeroing" : warning[0] ? "Signal" : scan_phase[scout.all.phase];
    cyd_text(width - 4 - cyd_text_width(status, 1), 3, status, muted, bg, 1);
    for (unsigned i = 0; i < 4; ++i) {
        const int y = 17 + 15 * i;
        cyd_fill(2, y - 2, width - 4, 13, card);
        cyd_text(6, y, short_names[i], white, card, 1);
        cyd_text(78, y, values[i], results[i][0] ? teal : muted, card, 1);
    }
    if (compact_frame) cyd_frame_end(0, 0);
    scout.last_draw = now;
    scout.dirty = false;
    return;
#endif
    const char *const second[] = {"", digital_mhz, SCOUT_NARROW && elrs && dji ? "DJI-like activity" : "", ""};
    const int row_h = SCOUT_NARROW ? 58 : SCOUT_SHORT ? 30 : SCOUT_ALL_ROW_H(landscape);
    const int row_pitch = SCOUT_NARROW ? 64 : SCOUT_SHORT ? 33 : SCOUT_ALL_ROW_PITCH(landscape);
    const int row_y = SCOUT_SHORT ? 38 : SCOUT_ALL_ROW_Y;
    const bool buffered = cyd_frame_begin();
    /* Without a frame buffer a full clear flashes on every phase change: after the first
     * draw only the heading is redrawn here, and each card below rewrites its own rows. */
    const bool full = buffered || scout_menu_stale;
    scout_background(0,full ? height : row_y,bg,heading,sizeof(heading)/sizeof(heading[0]));
    scout_menu_stale = false;
    if (on_battery) {   /* battery outline + nub, filled to the charge */
        const int bw = 18, bh = 9, bx = SCOUT_SHORT ? width-16-bw-2 : corner_x-bw-8, by = SCOUT_SHORT ? 2 : 15;
        cyd_fill(bx, by, bw, 1, muted); cyd_fill(bx, by+bh-1, bw, 1, muted);
        cyd_fill(bx, by, 1, bh, muted); cyd_fill(bx+bw-1, by, 1, bh, muted);
        cyd_fill(bx+bw, by+2, 2, bh-4, muted);
        const int fill = (bw-4) * (battery < 0 ? 0 : battery > 100 ? 100 : battery) / 100;
        cyd_fill(bx+2, by+2, fill < 1 ? 1 : fill, bh-4, battery_color);
    }
    for (unsigned i = 0; i < sizeof(names)/sizeof(names[0]); ++i) {
        const int y = row_y + (int)i * row_pitch;
        const bool detected = results[i][0] != '\0';
        const uint16_t result_color = detected ? teal : muted;
        const char *result = detected ? results[i] : "No recent detection";
        /* Short: one line per card, the result right-aligned beside the name. */
        const int result_x = SCOUT_SHORT ? width-28-cyd_label_width(result,CYD_FONT_SMALL) : 28;
        const scout_bg_label_t labels[] = {
            {28,y+(SCOUT_NARROW ? 3 : SCOUT_SHORT ? 6 : 2),names[i],white,CYD_FONT_UI},
            {result_x,y+(SCOUT_SHORT ? 8 : landscape ? 17 : 23),result,result_color,CYD_FONT_SMALL},
            {28,y+39,second[i],result_color,CYD_FONT_SMALL},
            {width-38,y+(landscape ? 7 : 13),SCOUT_TOUCH ? ">" : "",white,CYD_FONT_UI},   /* tap hint */
        };
        scout_pill(16,y,width-32,row_h,card,labels,sizeof(labels)/sizeof(labels[0]));
        /* Signal-colour bar at the card's left edge: lit when detected, dim when not. */
        static const uint16_t lit[] = {CYD_RGB(255,210,0), CYD_RGB(255,120,0), CYD_RGB(0,230,90), CYD_RGB(40,110,255)};
        static const uint16_t dim[] = {CYD_RGB(70,62,20), CYD_RGB(70,45,20), CYD_RGB(18,62,36), CYD_RGB(22,40,78)};
        cyd_fill(20, y + 7, 4, row_h - 14, detected ? lit[i] : dim[i]);
    }
    if (SCOUT_TOUCH) {   /* the tool buttons only answer to touch */
    const char *const tools[] = {"Spectrum", "Settings", "Signal Log", "Alerts"};   /* Alerts took Composite's slot */
    static const uint8_t icons[] = {SCOUT_ICON_SPECTRUM, SCOUT_ICON_SETTINGS, SCOUT_ICON_LOG, SCOUT_ICON_ALERTS};
    const int w = width / 2 - 22, h = SCOUT_MENU_TOOL_H(landscape);
    for (unsigned i = 0; i < sizeof(tools)/sizeof(tools[0]); ++i) {
        const int x = i % 2 ? width / 2 + 6 : 16;
        const int y = SCOUT_MENU_TOOL_Y(landscape) + (int)(i / 2) * SCOUT_MENU_TOOL_PITCH(landscape);
        scout_round(x,y,w,h,6,button);
        /* Icon and label centred together; the icon is left out where the button is too narrow. */
        const int label_w = cyd_label_width(tools[i],CYD_FONT_SMALL), with_icon = label_w + 20 <= w - 8;
        const int left = x + (w - label_w - (with_icon ? 20 : 0)) / 2;
        if (with_icon) scout_icon(icons[i], left, y + (h - 14) / 2, CYD_RGB(64,218,190));
        cyd_label(left + (with_icon ? 20 : 0),y+(h-12)/2,tools[i],white,button,CYD_FONT_SMALL);
    }
    }
    if (buffered) cyd_frame_end(0,0);
    scout.last_draw = now;
    scout.dirty = false;
}

static void scout_draw_control_card(int x, int y, int card_w, int height, const char *name, const char *status,
                                    bool active, bool identified, const scout_control_reading_t *signal) {
    const int left = x + 10, right = x + card_w - 10;   /* text inside the card */
    const uint16_t teal=scout_page_accent(), card=SCOUT_THEME_CARD(teal), white=CYD_RGB(238,243,250);
    const uint16_t muted=CYD_RGB(145,161,182);
    char prob[16]="Prob --", rssi[18]="RSSI --", lq[14]="LQ --";
    if (active) {
        snprintf(prob,sizeof(prob),"Prob %u%%",scout_control_probability(signal,scout.control.passes));
        snprintf(rssi,sizeof(rssi),"RSSI %ddB",signal->dbfs);
        snprintf(lq,sizeof(lq),"LQ %u%%",signal->quality);
    }
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (!cyd_landscape()) {
        cyd_watch_box(x, y, card_w, height, WATCH_LANE_BG, WATCH_STROKE);
        cyd_label(left, y + 2, name, WATCH_VALUE, WATCH_LANE_BG, CYD_FONT_SMALL);
        cyd_label(left, y + 16, status, identified ? teal : WATCH_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        cyd_label(left, y + 30, prob, WATCH_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        scout_center(x, y + 30, card_w, rssi, WATCH_DIM, WATCH_LANE_BG);
        cyd_label(right - cyd_label_width(lq,CYD_FONT_SMALL), y + 30, lq, WATCH_DIM, WATCH_LANE_BG, CYD_FONT_SMALL);
        return;
    }
#endif
    const int metric_y = y + height - 22;
    /* Narrow cards (172-px panels): name, status, Prob + LQ, then RSSI, one above the other. */
    const scout_bg_label_t narrow[] = {
        {left,y+6,name,white,CYD_FONT_UI},
        {left,y+25,status,identified?teal:muted,CYD_FONT_SMALL},
        {left,y+43,prob,muted,CYD_FONT_SMALL},
        {right-cyd_label_width(lq,CYD_FONT_SMALL),y+43,lq,muted,CYD_FONT_SMALL},
        {left,y+59,rssi,muted,CYD_FONT_SMALL},
    };
    const scout_bg_label_t wide[] = {
        {left,y+7,name,white,CYD_FONT_UI},
        {right-cyd_label_width(status,CYD_FONT_SMALL),y+9,status,identified?teal:muted,CYD_FONT_SMALL},
        {left,metric_y,prob,muted,CYD_FONT_SMALL},
        {x+(card_w-cyd_label_width(rssi,CYD_FONT_SMALL))/2,metric_y,rssi,muted,CYD_FONT_SMALL},
        {right-cyd_label_width(lq,CYD_FONT_SMALL),metric_y,lq,muted,CYD_FONT_SMALL},
    };
    const scout_bg_label_t *labels = card_w < 200 ? narrow : wide;
    scout_pill(x,y,card_w,height,card,labels,sizeof(wide)/sizeof(wide[0]));
}

static uint16_t scout_page_accent(void) {
    if (scout.page == SCOUT_SCAN_PAGE) return scout.manual ? CYD_RGB(255,120,0) : CYD_RGB(255,210,0);
    if (scout.page == SCOUT_CONTROL) return CYD_RGB(0,230,90);
    if (scout.page == SCOUT_REMOTE_ID) return CYD_RGB(40,110,255);
    return CYD_RGB(64,218,190);
}
static void scout_draw_control(bool waterfall_changed) {
    const int width = cyd_width(), height = cyd_height();
    const bool landscape = cyd_landscape();
    const uint16_t bg = SCOUT_THEME_BG(scout_page_accent()), button = SCOUT_THEME_BUTTON(scout_page_accent());
    const uint16_t white = CYD_RGB(238,243,250), muted = CYD_RGB(145,161,182);
    const scout_control_t *c = &scout.control;
    /* Short screens (320 x 172) put the two cards side by side above the waterfall. */
    const int top = landscape ? 40 : 46, card_h = SCOUT_NARROW || SCOUT_SHORT ? 78 : landscape ? 54 : 62;
    const int card_w = SCOUT_SHORT ? (width - 36) / 2 : width - 24;
    const int second_x = SCOUT_SHORT ? 24 + card_w : 12, second_y = SCOUT_SHORT ? top : height - card_h - 8;
    const int scale_y = top + card_h + 6, waterfall_y = scale_y + 17;
    const int waterfall_h = SCOUT_SHORT ? height - waterfall_y - 4 : second_y - waterfall_y - 8;
    const bool full = scout.dirty, buffered = full && cyd_frame_begin();
    char elrs_text[24]="Scanning", dji_text[24]="Scanning";
    if (c->elrs_hops == 1) snprintf(elrs_text,sizeof(elrs_text),"Checking SF%u",c->elrs_sf);
    if (c->elrs_hops >= 2) snprintf(elrs_text,sizeof(elrs_text),"Likely ELRS SF%u",c->elrs_sf);
    /* A26: with no ELRS lock the first card shows the link named from burst timing. */
    char link_text[24];
    link_text[0] = 0;
    if (c->link_at) scout_link_text(&c->link,link_text,sizeof(link_text));
    const bool link = !c->elrs_hops && link_text[0];
    if (link) snprintf(elrs_text,sizeof(elrs_text),"Likely %s",link_text);
    if (c->dji_matches == 1) snprintf(dji_text,sizeof(dji_text),"Checking");
    if (c->dji_matches >= 2) snprintf(dji_text,sizeof(dji_text),"Likely %u MHz",c->dji_mhz);
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (!landscape) {
        const int x = WATCH_CONTENT_X, w = WATCH_CONTENT_W, y = WATCH_CONTENT_Y;
        const int h = 46, second = WATCH_CONTENT_B - h;
        if (full) {
            cyd_watch_chrome("CONTROL LINKS", WATCH_AMBER, "2.4 GHz / 2400-2490 MHz");
            cyd_watch_back();
        }
        scout_draw_control_card(x,y,w,h,link ? "Control link" : "ELRS LoRa",elrs_text,
                                c->elrs_hops != 0 || link,c->elrs_hops >= 2 || link,&c->elrs);
        if (full || waterfall_changed) {
            const int wy = y + h + WATCH_HOME_GAP, wh = second - wy - WATCH_HOME_GAP;
            cyd_watch_box(x,wy,w,wh,WATCH_LANE_BG,WATCH_STROKE);
            scout_waterfall_draw_at(x+2,wy+2,w-4,wh-4,NULL);
        }
        scout_draw_control_card(x,second,w,h,"DJI OcuSync",dji_text,c->dji_matches != 0,c->dji_matches >= 2,&c->dji);
        if (buffered) cyd_frame_end(0,0);
        scout.dirty = false;
        return;
    }
#endif
    if (full) {
        const char *plot_title = CYD_W < 200 ? "2.4 GHz" : "2.4 GHz waterfall";   /* between 2400 and 2490 */
        const scout_bg_label_t labels[] = {
            {SCOUT_TITLE_X,8,"Control Links",scout_page_accent(),CYD_FONT_TITLE},
            {12,scale_y,"2400",muted,CYD_FONT_SMALL},
            {(width-cyd_label_width(plot_title,CYD_FONT_SMALL))/2,scale_y,plot_title,white,CYD_FONT_SMALL},
            {width-12-cyd_label_width("2490",CYD_FONT_SMALL),scale_y,"2490",muted,CYD_FONT_SMALL},
        };
        scout_background(0,height,bg,labels,sizeof(labels)/sizeof(labels[0]));
        scout_back_button(button,white);
    }
    scout_draw_control_card(12,top,card_w,card_h,link ? "Control link" : "ELRS LoRa",elrs_text,c->elrs_hops != 0 || link,c->elrs_hops >= 2 || link,&c->elrs);
    if (full || waterfall_changed) scout_waterfall_draw(waterfall_y,waterfall_h,NULL);
    scout_draw_control_card(second_x,second_y,card_w,card_h,"DJI OcuSync",dji_text,c->dji_matches != 0,c->dji_matches >= 2,&c->dji);
    if (buffered) cyd_frame_end(0,0);
    scout.dirty = false;
}

static void scout_draw_spectrum_page(int64_t now) {
#if SCOUT_APOSTLE_UI
    apostle_spectrum();
    scout.last_draw = now;
    scout.dirty = false;
    return;
#endif
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
    /* 160x80 landscape: waterfall spectrum; BOOT hold toggles 2.4/5.8 (5.8 default). */
    const bool band24 = scout.spectrum_24;
    const int width = cyd_width(), height = cyd_height();
    const int plot_x = 4, plot_y = 14, plot_w = width - 8, plot_h = height - plot_y - 16;
    const uint16_t bg = CYD_RGB(10,14,20), white = CYD_RGB(238,243,250);
    const uint16_t muted = CYD_RGB(145,161,182), teal = CYD_RGB(64,218,190);
    char title[28];
    snprintf(title, sizeof(title), "%s %s",
             scout.spectrum_held ? "HOLD" : "LIVE",
             band24 ? "2.4" : "5.8");
    const bool refresh = scout.dirty || !scout.last_draw;
    const bool buffered = refresh && cyd_frame_begin();
    if (refresh) {
        cyd_fill(0, 0, width, height, bg);
        cyd_label(4, 2, "Waterfall", white, bg, CYD_FONT_SMALL);
        cyd_label(width - 4 - cyd_label_width(title, CYD_FONT_SMALL), 2, title, teal, bg, CYD_FONT_SMALL);
        cyd_label(4, height - 12, band24 ? "2.40" : "5.36", muted, bg, CYD_FONT_SMALL);
        const char *hi = band24 ? "2.49" : "5.95";
        cyd_label(width - 4 - cyd_label_width(hi, CYD_FONT_SMALL), height - 12, hi, muted, bg, CYD_FONT_SMALL);
        const char *mid = band24 ? "2.4 GHz" : "5.8 GHz";
        cyd_label((width - cyd_label_width(mid, CYD_FONT_SMALL)) / 2, height - 12, mid, white, bg, CYD_FONT_SMALL);
    }
    if (scout.waterfall)
        scout_waterfall_draw_at(plot_x, plot_y, plot_w, plot_h, NULL);
    else {
        cyd_fill(plot_x, plot_y, plot_w, plot_h, CYD_RGB(8,12,16));
        cyd_label(plot_x + 4, plot_y + plot_h / 2 - 4, "No waterfall mem", muted, CYD_RGB(8,12,16), CYD_FONT_SMALL);
    }
    if (buffered) cyd_frame_end(0, 0);
    scout.last_draw = now;
    scout.dirty = false;
#else
    const bool landscape = cyd_landscape(), band24 = scout.spectrum_24;
    const int width = cyd_width(), height = cyd_height(), plot_h = landscape ? 42 : 60;
    const int axes = SCOUT_SPEC_Y + plot_h + 4, waterfall_y = axes + 31;
    const int waterfall_h = SCOUT_BUTTON_Y - waterfall_y - 8;
    const uint16_t bg = CYD_RGB(10,14,20), button = CYD_RGB(27,38,54);
    const uint16_t white = CYD_RGB(238,243,250), muted = CYD_RGB(145,161,182);
    const uint16_t teal = CYD_RGB(64,218,190), pill = CYD_RGB(17,48,44);
    const char *low = band24 ? "2.400" : "5.362";
    const char *middle = band24 ? "2.445 GHz" : "5.8 GHz";
    const char *high = band24 ? "2.490" : "5.945";
    char peak[24] = "", max_text[24] = "";
    const unsigned midpoint = SCOUT_SPEC_W / 2;
#define SCOUT_BIN_MHZ(bin) (band24 ? SCOUT_BAND_24_LOW + (bin) * (SCOUT_BAND_24_HIGH - SCOUT_BAND_24_LOW) / (SCOUT_SPEC_W - 1) : \
        (bin) <= midpoint ? SCOUT_BAND_LOW + (bin) * (SCOUT_BAND_MIDDLE - SCOUT_BAND_LOW) / midpoint : \
        SCOUT_BAND_MIDDLE + ((bin) - midpoint) * (SCOUT_BAND_HIGH - SCOUT_BAND_MIDDLE) / (SCOUT_SPEC_W - 1 - midpoint))
    if (scout.spectrum_valid) {
        unsigned bin = 0;
        for (unsigned i = 1; i < SCOUT_SPEC_W; i++)
            if (scout.spectrum_plot[i] > scout.spectrum_plot[bin]) bin = i;
        if (scout.spectrum_pick >= 0) bin = (unsigned)scout.spectrum_pick;
        /* Fixed places so nothing jumps: the peak in the middle between < >, the strongest so far at the right. */
        snprintf(peak, sizeof(peak), SCOUT_NARROW ? "%u" : "Peak %u", SCOUT_BIN_MHZ(bin));
        if (scout.spectrum_ever.valid)
            snprintf(max_text, sizeof(max_text), SCOUT_NARROW ? "Max%u" : "Max %u", SCOUT_BIN_MHZ(scout.spectrum_ever.bin));
    }
#undef SCOUT_BIN_MHZ
    /* A18 tracking: the level now at the left, the best this track at the right (whole dB). */
    char hunt_now[20] = "";
    const bool hunting = scout_hunt_active();
    if (hunting) {
        snprintf(hunt_now, sizeof(hunt_now), SCOUT_NARROW ? "%d" : "Now %d dB", scout_hunt.rssi / 100);
        snprintf(max_text, sizeof(max_text), SCOUT_NARROW ? "B%d" : "Best %d", scout_hunt.peak / 100);
    }

    const bool refresh = scout.dirty || !scout.last_draw;
    const bool buffered = refresh && cyd_frame_begin();
    if (refresh) {
        const scout_bg_label_t labels[] = {
            {SCOUT_TITLE_X,8,"Spectrum",white,CYD_FONT_TITLE},
            {SCOUT_SPEC_X,axes,low,muted,CYD_FONT_SMALL},
            {(width-cyd_label_width(middle,CYD_FONT_SMALL))/2,axes,middle,white,CYD_FONT_SMALL},
            {width-SCOUT_SPEC_X-cyd_label_width(high,CYD_FONT_SMALL),axes,high,muted,CYD_FONT_SMALL},
        };
        scout_background(0,height,bg,labels,sizeof(labels)/sizeof(labels[0]));
        scout_back_button(button,white);
        scout_round(width-72,8,60,24,8,pill);
        const char *state = hunting ? "Track" : scout.spectrum_held ? "Hold" : "Live";
        cyd_label(width-72+(60-cyd_label_width(state,CYD_FONT_SMALL))/2,12,state,teal,pill,CYD_FONT_SMALL);
        /* Three buttons: Hold | Next (peak) | band. */
        const int third = (width - 24 - 12) / 3;
        for (int b = 0; b < 3; b++) scout_round(12 + b * (third + 6),SCOUT_BUTTON_Y,third,SCOUT_BUTTON_H,8,button);
        scout_center(12,SCOUT_BUTTON_Y+7,third,scout.spectrum_held ? "Resume" : "Hold",white,button);
        scout_center(12 + third + 6,SCOUT_BUTTON_Y+7,third,"Next",white,button);
        scout_center(12 + 2 * (third + 6),SCOUT_BUTTON_Y+7,third,band24 ? "5.8 GHz" : "2.4 GHz",white,button);
    }
    const uint16_t picked = scout.spectrum_pick >= 0 ? white : teal;
    const scout_bg_label_t readings[] = {
        {SCOUT_SPEC_X,axes+15,hunting ? hunt_now : SCOUT_NARROW ? "" : "Waterfall",hunting ? white : muted,CYD_FONT_SMALL},
        {(width-cyd_label_width(peak,CYD_FONT_SMALL))/2,axes+15,peak,picked,CYD_FONT_SMALL},
        {width-SCOUT_SPEC_X-cyd_label_width(max_text,CYD_FONT_SMALL),axes+15,max_text,CYD_RGB(255,120,0),CYD_FONT_SMALL},
    };
    scout_spectrum_draw(plot_h, NULL);
    scout_background(axes+15,waterfall_y,bg,readings,sizeof(readings)/sizeof(readings[0]));
    scout_waterfall_draw(waterfall_y, waterfall_h, NULL);
    if (buffered) cyd_frame_end(0,0);
    scout.last_draw = now;
    scout.dirty = false;
#endif
}

static void scout_draw_bench(int64_t now) {
    const uint16_t bg=CYD_RGB(10,14,20), button=CYD_RGB(27,38,54);
    const uint16_t white=CYD_RGB(238,243,250), muted=CYD_RGB(145,161,182);
    const int width = cyd_width(), button_y = SCOUT_BUTTON_Y;
    const int button_w = width / 2 - 18, right_button = width / 2 + 6;
    const int view_y = 88, view_h = cyd_landscape() ? button_y - view_y - 4 : 180;
    bool buffered = scout.dirty && scout_wallpaper_visible() && cyd_frame_begin();
    if (scout.dirty) {
        const scout_bg_label_t title = {SCOUT_TITLE_X,8,"Composite",white,CYD_FONT_TITLE};
        scout_background(0,scout_bench.running ? view_y : cyd_height(),bg,&title,1);
        if (scout_bench.running) scout_background(view_y+view_h,cyd_height(),bg,NULL,0);
        scout_back_button(button,white);
        if (scout_bench.running) {
            char status[48];
            bool pal=scout_bench.frame.mode==CVBS_PAL;
            snprintf(status,sizeof(status),"%s / %s",pal?"PAL":"NTSC",pattern_names[scout_bench.pattern]);
            cyd_label(12,46,status,CYD_CYAN,bg,CYD_FONT_UI);
            cyd_label(12,68,"Wired output on P5",muted,bg,CYD_FONT_SMALL);
            scout_round(12,button_y,button_w,SCOUT_BUTTON_H,8,button);
            scout_round(right_button,button_y,button_w,SCOUT_BUTTON_H,8,button);
            scout_center(12,button_y+7,button_w,pal?"Use NTSC":"Use PAL",white,button);
            scout_center(right_button,button_y+7,button_w,"Next pattern",white,button);
        } else {
            cyd_label(12,52,"Output unavailable",CYD_YELLOW,bg,CYD_FONT_UI);
            cyd_label(12,80,"Go back and try again",muted,bg,CYD_FONT_SMALL);
        }
    }
    if (scout_bench.running) {
        uint16_t *pixels=cyd_band();
        for (int y=0;y<view_h;y+=CYD_BAND_LINES) {
            int rows=view_h-y<CYD_BAND_LINES?view_h-y:CYD_BAND_LINES;
            for (int r=0;r<rows;r++) for (int x=0;x<width;x++) {
                uint8_t g=cvbs_luma_at(&scout_bench.frame,x*CVBS_W/width,(y+r)*CVBS_H/view_h);
                pixels[r*width+x]=cyd_rgb(g,g,g);
            }
            cyd_blit(0,view_y+y,width,rows,pixels);
        }
    }
    if (buffered) cyd_frame_end(0,0);
    scout.last_draw=now;
    scout.dirty=false;
}
#include "scout_alerts.h"
static void scout_draw_splash(void) {
    const uint16_t background = CYD_RGB(10,14,20), white = CYD_RGB(238,243,250);
    const uint16_t accent = CYD_RGB(73,203,217), muted = CYD_RGB(145,161,182);
    const int width = cyd_width(), height = cyd_height(), center = width / 2, top = (height - 102) / 2;
    const bool buffered = cyd_frame_begin();
    cyd_fill(0,0,width,height,background);
    /* A spectrum trace in a shallow panel, centered above the product name. */
    scout_round(center-67,top,134,40,7,CYD_RGB(20,30,44));
    cyd_fill(center-54,top+30,108,1,muted);
    static const uint8_t bars[] = {4,6,4,9,17,25,13,6,10,19,12,7,4,6,4};
    for (unsigned i = 0; i < sizeof(bars); i++)
        cyd_fill(center-51+(int)i*7,top+30-bars[i],4,bars[i],accent);
    const char *title = "SignalScout", *subtitle = "RF receiver  /  " SCOUT_VERSION_LABEL;
    cyd_label(center-cyd_label_width(title,CYD_FONT_TITLE)/2,top+49,title,white,background,CYD_FONT_TITLE);
    cyd_label(center-cyd_label_width(subtitle,CYD_FONT_SMALL)/2,top+78,subtitle,muted,background,CYD_FONT_SMALL);
    if (buffered) cyd_frame_end(0,0);
}
static void cyd_ui_init(void) {
    scout_load_options();
    const esp_err_t screen = SCOUT_TOUCH ? cyd_init_dark_with_bus_hook(cyd_wallpaper_init) :
                                          cyd_init_with_bus_hook(cyd_wallpaper_init);
    if (screen != ESP_OK) return;
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
    /* The supplied reference screens describe the portrait glass. */
    cyd_set_orientation_transient(false, false);
#endif
    esp_err_t led_error=cyd_indicator_init();
    if(led_error!=ESP_OK)printf("SCOUT LED init failed: %d\n",(int)led_error);
    scout_load_indicator();
    scout_load_alerts();
    scout_battery_load();
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
    cyd_set_orientation_transient(true, false);
#endif
    if (SCOUT_TOUCH) {
        scout_draw_splash();
        cyd_backlight(true);
    } else {
        const char *title = "SignalScout", *subtitle = "RF receiver";
        const int top = cyd_height() < 100 ? 18 : cyd_height()/2-57;
        cyd_label((cyd_width()-cyd_label_width(title,CYD_FONT_TITLE))/2,top,
                  title,CYD_RGB(238,243,250),CYD_BLACK,CYD_FONT_TITLE);
        cyd_label((cyd_width()-cyd_label_width(subtitle,CYD_FONT_SMALL))/2,top+33,
                  subtitle,CYD_RGB(145,161,182),CYD_BLACK,CYD_FONT_SMALL);
    }
    scout_active_at = esp_timer_get_time();
    cyd_touch_calibrate(false);
    scout.bins = heap_caps_malloc(FPV_BINS * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!scout.bins) {
        cyd_fill(0, 0, cyd_width(), cyd_height(), CYD_BLACK);
        cyd_label(30, 90, "Not enough memory", CYD_RED, CYD_BLACK, CYD_FONT_TITLE);
        return;
    }
    scout_video_init();
#if CYD_PIN_TP_IRQ < 0 && CONFIG_CYD_C5_ENCODER
    scout_wheel_init();
#endif
    scout_log_load();
    scout_rid_log_load();
    scout_rid_observer=scout_rid_log_contact;
    scout_clock_load(esp_timer_get_time());
    scout_load_rescan();
    scout_load_log_mode();
    scout_load_start_page();
    scout_reopen_page(scout_start_pages[scout.start_page].page);
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
    scout.spectrum_24 = false;   /* 5.8 GHz default; ~0.7 s BOOT hold toggles 2.4 */
    scout.dirty = true;
#endif
    scout.up = true;
}
static void cyd_ui_host_command(const char *line) {
    (void)line;
    if (!scout.up || scout.host) return;
    scout_rest_end();
    scout_smartaudio_active(false);   /* wait for the current frame before diagnostics reuse a pad */
    if (scout.page == SCOUT_REMOTE_ID || scout.page == SCOUT_MENU || scout.page == SCOUT_SIGNAL_CAL) scout_rid_stop();
    if (scout.page == SCOUT_SIGNAL_CAL &&
        (scout.cal.stage == SCOUT_CAL_CHECK || scout.cal.stage == SCOUT_CAL_BASELINE))
        scout.cal.stage = scout.cal.baseline_ready ? SCOUT_CAL_READY : SCOUT_CAL_SETUP;
    cyd_indicator_signals(NULL);   /* the UI stops while the host owns the radio */
    scout.host = true;
    scout.video_full_state = 0;
    const scout_bg_label_t labels[] = {
        {30,80,"USB control",CYD_WHITE,CYD_FONT_TITLE},
        {30,120,"Scanning resumes when idle",CYD_GREY,CYD_FONT_UI},
    };
    scout_background(0,cyd_height(),CYD_BLACK,labels,sizeof(labels) / sizeof(labels[0]));
}
/* Read-only diagnostics do not interrupt scanning or take the host lease. */
static bool cyd_ui_command(const char *line) {
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY || CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
    if (!strcmp(line, "SCOUT BOARD?")) {
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
        const char *model = "lilygo-t-display-c5";
#else
        const char *model = "lilygo-t-dongle-c5";
#endif
        char status[96];
        snprintf(status, sizeof(status), "SCOUT BOARD %s ready=%u lcd=%dx%d touch=%u\n",
                 model, (unsigned)scout.up, cyd_width(), cyd_height(), (unsigned)SCOUT_TOUCH);
        reply(status);
        return true;
    }
#endif
    if (!strcmp(line,"SCOUT ACTIVITY?")) {
        const int64_t now = esp_timer_get_time();
        char status[512];
        const scout_rf_track_t *track = scout.page == SCOUT_SCAN_PAGE ? &scout.digital : &scout.all.digital;
        snprintf(status,sizeof(status),"SCOUT ACTIVITY analog=%lu digital=%lu control=%lu rid=%lu warning_kind=%u warning_age_ms=%lld dji_matches=%u dji_mhz=%u dji_timing=%u dji_age_ms=%lld digital_probes=%lu digital_timing=%lu digital_unstable=%lu digital_seen=%u digital_checks=%u digital_kind=%u digital_mhz=%u mute_lte=%u sensitivity=%u\n",
                 (unsigned long)scout_hit_count[1],(unsigned long)scout_hit_count[2],
                 (unsigned long)scout_hit_count[3],(unsigned long)scout_hit_count[4],scout_warning.kind,
                 (long long)(scout_warning.at ? (now-scout_warning.at)/1000 : -1),
                 scout.control.dji_matches,scout.control.dji_mhz,scout.control.dji_timing,
                 (long long)(scout.control.dji_at ? (now-scout.control.dji_at)/1000 : -1),
                 (unsigned long)scout_digital_probes,(unsigned long)scout_digital_timing_hits,(unsigned long)scout_digital_unstable,
                 track->seen,track->family_checks,track->shown.kind,track->shown.mhz,scout_mute_lte_on(),scout_sensitivity);
        reply(status);
        return true;
    }
    if (!strcmp(line,"SCOUT WARNING CLEAR")) {
        scout_warning_ack();
        reply("OK\n");
        return true;
    }
#ifdef SCOUT_VIDEO_PROBE
    if (!strcmp(line, "SCOUT ALL OPEN")) {
        scout_open_page(SCOUT_MENU);
        reply("OK\n");
        return true;
    }
    unsigned all_row;
    char trailing;
    if (!strcmp(line, "SCOUT CAL OPEN")) {
        scout_open_page(SCOUT_SETTINGS);
        scout_navigation_action(scout_navigation(SCOUT_SETTINGS,cyd_width()/2,SCOUT_SIGNAL_CAL_Y+8,cyd_landscape()));
        reply("OK\n");
        return true;
    }
    unsigned cal_tool;
    if (scout.page == SCOUT_SIGNAL_CAL && scout.cal.tool == SCOUT_CAL_MENU &&
        sscanf(line, "SCOUT CAL TOOL %u %c", &cal_tool, &trailing) == 1 &&
        cal_tool >= SCOUT_CAL_ANALOG && cal_tool <= SCOUT_CAL_RID) {
        scout_cal_input(cyd_width()/2,SCOUT_CAL_ROW_Y+(int)(cal_tool-SCOUT_CAL_ANALOG)*SCOUT_CAL_ROW_PITCH+8);
        reply("OK\n");
        return true;
    }
    if (scout.page == SCOUT_SIGNAL_CAL && (!strcmp(line, "SCOUT CAL ACTION") || !strcmp(line, "SCOUT CAL BACK"))) {
        if (!strcmp(line, "SCOUT CAL BACK")) scout_cal_input(30,20);
        else scout_cal_input(cyd_width()/2,SCOUT_BUTTON_Y+8);
        reply("OK\n");
        return true;
    }
    if (scout.page == SCOUT_MENU && sscanf(line, "SCOUT ALL ROW %u %c", &all_row, &trailing) == 1 &&
        all_row <= SCOUT_ALL_RID) {
        const bool landscape = cyd_landscape();
        const int y = SCOUT_ALL_ROW_Y + (int)all_row * SCOUT_ALL_ROW_PITCH(landscape) + 6;
        scout_navigation_action(scout_navigation(SCOUT_MENU,cyd_width()/2,y,landscape));
        reply("OK\n");
        return true;
    }
    if (!strcmp(line, "SCOUT VIDEO FULL") && scout.page == SCOUT_SCAN_PAGE && (scout.video_full || scout.video_live)) {
        scout_toggle_fullscreen();
        reply("OK\n");
        return true;
    }
    if (!strcmp(line, "SCOUT VIDEO FULL?")) {
        char status[60];
        snprintf(status,sizeof(status),"FULL active=%u state=%u rows=%u\n",scout.video_full,scout.video_full_state,sv_v.rows);
        reply(status);
        return true;
    }
    if (!strcmp(line, "SCOUT LOG OPEN")) {
        scout_open_page(SCOUT_SIGNAL_LOG);
        reply("OK\n");
        return true;
    }
    if (!strcmp(line, "SCOUT LOG SAVE") && scout.page == SCOUT_SIGNAL_LOG) {
        scout_log_input(43,SCOUT_BUTTON_Y+12);
        reply(scout.log_status);
        reply("\n");
        return true;
    }
    if (!strcmp(line, "SCOUT PERF RESET")) {
        memset(&sv_perf, 0, sizeof(sv_perf));
        sv_perf.started = esp_timer_get_time();
        reply("OK\n");
        return true;
    }
    if (!strcmp(line, "SCOUT PERF?")) {
        char report[256];
        snprintf(report, sizeof(report), "SVPERF us=%lld cap=%u cap_us=%lld decode_us=%lld lcd=%u lcd_us=%lld lcd_rows=%u gap_us=%lld phase_us=%lld rows_us=%lld decoded_rows=%u\n",
                 (long long)(esp_timer_get_time() - sv_perf.started), sv_perf.captures,
                 (long long)sv_perf.capture_us, (long long)sv_perf.decode_us, sv_perf.frames,
                 (long long)sv_perf.render_us, sv_perf.lcd_rows, (long long)sv_perf.longest_gap,
                 (long long)sv_perf.phase_us, (long long)sv_perf.rows_us, sv_perf.decoded_rows);
        reply(report);
        return true;
    }
    if (!strcmp(line, "SCOUT VIDEO AUTO")) {
        if (scout.page == SCOUT_SCAN_PAGE) {
            scout_start_auto(false);
            reply("OK\n");
        } else reply("ERR test_tune\n");
        return true;
    }
    if (!strcmp(line, "SCOUT VIDEO RECHECK") && scout.page == SCOUT_SCAN_PAGE &&
        scout.scan.mode == FPV_LOCK && !scout.manual && !scout.rechecking) {
        scout_start_recheck(esp_timer_get_time());
        reply("OK\n");
        return true;
    }
    unsigned test_mhz;
    char extra;
    if (sscanf(line, "SCOUT VIDEO TUNE %u %c", &test_mhz, &extra) == 1) {
        if (scout.page != SCOUT_SCAN_PAGE || test_mhz < SCOUT_BAND_LOW || test_mhz > SCOUT_BAND_HIGH) {
            reply("ERR test_tune\n");
        } else {
            scout.manual = true;
            scout.manual_mhz = (uint16_t)test_mhz;
            scout.skipped_mhz = 0;
            scout_clear_signal();
            reply("OK\n");
        }
        return true;
    }
    if (!strcmp(line, "SCOUT FRAME?")) {
        if (scout.page != SCOUT_SCAN_PAGE || !scout.video_live || !sv_picture) {
            reply("ERR no_video\n");
        } else {
            char header[96];
            snprintf(header,sizeof(header),"SVFRAME %d %d %u %lld %lld\n",
                     SCOUT_VIDEO_W,SCOUT_VIDEO_H,sv_v.rows,
                     (long long)sv_v.last_row_us,(long long)sv_v.tv);
            reply(header);
            sv_render_viewport(true,NULL,false);
        }
        return true;
    }
#endif
    if (!strcmp(line, "WALLPAPER OFF")) {
        while (cyd_wallpaper_mode() != CYD_WALLPAPER_OFF) cyd_wallpaper_next_mode();
        scout_menu_stale = true;
        scout.dirty = true;
        reply("OK wallpaper=OFF\n");
        return true;
    }
    bool reload = !strcmp(line, "WALLPAPER RELOAD");
    if (reload || !strcmp(line, "WALLPAPER?")) {
        if (reload) {
            if (!scout.up || scout.host || (scout.page != SCOUT_MENU && scout.page != SCOUT_SETTINGS)) {
                reply("ERR open_menu_or_settings\n");
                return true;
            }
            cyd_wallpaper_reload();
            scout_menu_stale = true;
            scout.dirty = true;
        }
        char message[96];
        snprintf(message, sizeof(message), "WALLPAPER %s mode=%s\n", cyd_wallpaper_status(),
                 scout_wallpaper_modes[cyd_wallpaper_mode()]);
        reply(message);
        return true;
    }
    uint32_t utc;
    int32_t zone;
    if (clock_command(line, &utc, &zone)) {
        scout_clock.zone_minutes = zone;
        scout_clock_adjust(utc, esp_timer_get_time());
        scout_redraw_page();
    }
    if (!strncmp(line, "SAVER", 5)) {   /* also the only way to change it on a board without touch */
        unsigned mode;
        char message[64], extra;
        if (sscanf(line, "SAVER %u %c", &mode, &extra) == 1 && mode < SAVER_COUNT) scout_set_saver(mode);
        snprintf(message, sizeof(message), "SCOUT SAVER %u dark=%u resting=%u\n", scout_saver, scout_dark, scout_radio_resting);
        reply(message);
        return true;
    }
    if (!strcmp(line, "WAKEALERT") || !strcmp(line, "WAKEALERT 0") || !strcmp(line, "WAKEALERT 1")) {
        if (line[9] == ' ') scout_set_wake_on_alert(line[10] == '1');
        reply(scout_wake_on_alert ? "SCOUT WAKEALERT 1\n" : "SCOUT WAKEALERT 0\n");
        return true;
    }
    if (!strncmp(line, "TIME", 4)) {
        char text[32] = "not set", message[56];
        utc = scout_clock_now(esp_timer_get_time());
        if (utc) clock_iso(&scout_clock, utc, text);
        snprintf(message, sizeof(message), "SCOUT TIME %s\n", text);
        reply(message);
        return true;
    }
    if (scout.page == SCOUT_BENCH && strcmp(line, "SCOUT?")) {
        if (strncmp(line, "BENCH ", 6)) {reply("ERR wired_bench_active\n");return true;}
        const char *command=line+6;
        bool found=false;
        for (unsigned i=0;i<PAT_COUNT;i++) if (!strcmp(command,pattern_names[i])) {
            scout_bench_select((pattern_t)i);
            found=true;
            break;
        }
        unsigned black,white;
        char extra;
        if (!found && !strcmp(command,"pal")) {scout_bench_format(CVBS_PAL);found=true;}
        if (!found && !strcmp(command,"ntsc")) {scout_bench_format(CVBS_NTSC);found=true;}
        if (!found && sscanf(command,"lvl %3u %3u %c",&black,&white,&extra)==2)
            found=scout_bench_levels(black,white);
        if (!found && !strcmp(command,"status")) found=true;
        if (found) {
            scout.dirty=true;
            char status[96];
            snprintf(status,sizeof(status),"BENCH %s %s running=%u error=%d\n",
                scout_bench.frame.mode==CVBS_PAL?"PAL":"NTSC",pattern_names[scout_bench.pattern],
                (unsigned)scout_bench.running,(int)scout_bench.error);
            reply(status);
        } else reply("ERR bench_command\n");
        return true;
    }
    if (!strncmp(line,"BENCH",5) && (line[5]==' ' || line[5]=='\0')) {
        reply("ERR open_composite_bench_on_device\n");
        return true;
    }
    if (strcmp(line, "SCOUT?")) return false;
    if (scout.page == SCOUT_SIGNAL_CAL) {
        const scout_signal_cal_t *cal = &scout.cal;
        char status[192];
        snprintf(status,sizeof(status),"FPV_SCOUT " SCOUT_BUILD_VERSION " ready=%u mode=CAL tool=%u stage=%u baseline=%u signal=%u mhz=%u quality=%u saved=%u rx_errors=%u\n",
                 scout.up,cal->tool,cal->stage,cal->baseline_ready,cal->result.signal,cal->result.mhz,
                 cal->result.quality,cal->saved_valid,scout.capture_errors);
        reply(status);
        return true;
    }
    if (scout.page == SCOUT_MENU) {
        static const char *const phases[] = {"ANALOG", "DIGITAL", "CONTROL", "REMOTEID", "REST"};
        const int64_t now = esp_timer_get_time();
        const bool analog = scout.all.analog_at && now - scout.all.analog_at < SCOUT_ALL_ANALOG_AGE_US;
        char status[420], drfsr_id[36] = "-";
        scout_drfsr_result_t drfsr = {0};
        unsigned drfsr_pct = 0, drfsr_cards = 0;
        if (scout_drfsr_classify_live(now, &drfsr)) {
            const char *name = scout_drfsr_primary_name(&drfsr);
            if (name && name[0]) {
                size_t j = 0;
                for (; name[j] && j + 1 < sizeof(drfsr_id); ++j)
                    drfsr_id[j] = name[j] == ' ' ? '_' : name[j];
                drfsr_id[j] = '\0';
                drfsr_pct = scout_drfsr_primary_pct(&drfsr);
                drfsr_cards = drfsr.cards_fused;
            }
        }
        int percent = 0;
        bool charging = false;
        const bool battery = scout_battery(&percent,&charging);
        snprintf(status,sizeof(status),"FPV_SCOUT " SCOUT_BUILD_VERSION " ready=%u mode=ALL phase=%s analog_mhz=%u digital_mhz=%u elrs_hops=%u ctrl_passes=%u remote_reports=%u passes=%u errors=%u heap=%u options=%u battery=%u percent=%d mv=%d ma=%d mah=%lu drfsr=%s drfsr_pct=%u drfsr_cards=%u\n",
                 scout.up,phases[scout.all.phase],analog ? scout_channels[scout.all.analog_channel].mhz : 0,
                 scout.all.digital.shown.mhz,scout.control.elrs_hops,scout.control.passes,scout_rid_recent(now),
                 scout.sweeps,scout.capture_errors,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                 scout_options.crc != 0,battery,percent,scout_meter.mv,scout_meter.ma,(unsigned long)scout_meter.kept.capacity_mah,
                 drfsr_id,drfsr_pct,drfsr_cards);
        reply(status);
        return true;
    }
    if (scout.page == SCOUT_SIGNAL_LOG) {
        char status[92];
        snprintf(status,sizeof(status),"FPV_SCOUT " SCOUT_BUILD_VERSION " ready=%u mode=LOG entries=%u run=%lu first_run=%lu\n",
                 scout.up,(unsigned)scout_log_list_count(),(unsigned long)scout_log.run,
                 (unsigned long)(scout_log.profile_count ? scout_log.profiles[0].first.run : 0));
        reply(status);
        return true;
    }
    if (scout.page == SCOUT_REMOTE_ID) {
        char status[250];
        snprintf(status,sizeof(status),"FPV_SCOUT " SCOUT_BUILD_VERSION " ready=%u mode=REMOTEID active=%u failed=%u channel=%u frames=%u matches=%u ble=%u ble_active=%u ble_frames=%u ble_matches=%u names=%u\n",
                 scout.up,scout_rid != NULL,scout_rid == NULL,scout_rid ? scout_rid->channel : 0,
                 scout_rid_frames(),scout_rid ? scout_rid->matches : 0,
                 scout_rid && scout_rid->ble_enabled,scout_rid && scout_rid->ble_window,
                 scout_rid_ble_frames(),scout_rid ? scout_rid->ble_matches : 0,
                 scout_rid ? scout_rid->name_matches : 0);
        reply(status);
        return true;
    }
    if (scout.page == SCOUT_CONTROL) {
        const scout_control_t *c = &scout.control;
        char status[460];
        snprintf(status,sizeof(status),"FPV_SCOUT " SCOUT_BUILD_VERSION " ready=%u mode=CONTROL ctrl_passes=%u ctrl_errors=%u waterfall_rows=%u elrs_hops=%u elrs_sf=%u elrs_prob=%u elrs_dbfs=%d elrs_lq=%u dji_matches=%u dji_prob=%u dji_dbfs=%d dji_lq=%u link_family=%s link_device=%s link_mhz=%u link_period_us=%u link_burst_us=%u link_bw_khz=%u link_bursts=%u link_score=%u\n",
                 scout.up,c->passes,c->errors,scout.waterfall_count,c->elrs_hops,c->elrs_sf,
                 c->elrs_hops ? scout_control_probability(&c->elrs,c->passes) : 0,c->elrs.dbfs,c->elrs.quality,
                 c->dji_matches,c->dji_matches ? scout_control_probability(&c->dji,c->passes) : 0,c->dji.dbfs,c->dji.quality,
                 c->link_at ? scout_link_family_name(c->link.family) : "-",
                 c->link_at && c->link.device >= 0 ? scout_link_device_name(c->link.device) : "-",
                 c->link_mhz,(unsigned)c->link.period_us,(unsigned)c->link.burst_us,(unsigned)c->link.bw_khz,c->link.bursts,c->link.score);
        reply(status);
        return true;
    }
    static const char *const modes[] = {"SCAN", "VERIFY", "HIT", "LOCK"};
    char status[384], rssi[12] = "--", lq[8] = "--";
    const scout_channel_t channel = scout_current_channel();
    const int64_t now = esp_timer_get_time();
    if (scout.scan.mode == FPV_LOCK) scout_signal_labels(now, rssi, lq);
    const char *mode = scout.tuner_open ? "TUNE" : scout.page == SCOUT_SPECTRUM ? (scout.spectrum_held ? "HOLD" : "SPECTRUM") :
        scout.rechecking ? "RECHECK" : scout.comparing ? "COMPARE" : modes[scout.scan.mode];
    static const char *const rf_kinds[] = {"NONE", "UNKNOWN", "O4_LIKE", "AVATAR_LIKE", "DJI_LIKE"};
    const scout_rf_hit_t rf = scout.digital.shown;
    snprintf(status, sizeof(status), "FPV_SCOUT " SCOUT_BUILD_VERSION " ready=%u mode=%s freq=%u passes=%u pass_ms=%u captures=%u errors=%u heap=%u control=%s channel=%s rows=%u hsync=%u vsync=%u rescan=%s contenders=%u compare_ms=%u lock_ms=%u rssi=%s lq=%s rf=%s rf_mhz=%u rf_width_khz=%u sync_age_ms=%lld video_age_ms=%lld\n",
             scout.up, mode, channel.mhz, scout.sweeps,
             (unsigned)(scout.sweep_us / 1000), scout.captures, scout.capture_errors,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             scout.manual ? "MANUAL" : "AUTO",
             channel.name, sv_v.rows,
             (unsigned)(sv_v.lv_ok && now - sv_v.last_sync_us < 500000),
             (unsigned)sv_v.tv_ok, scout.auto_rescan ? "ON" : "OFF",
             scout.last_compared, (unsigned)(scout.compare_us / 1000), (unsigned)(scout.lock_us / 1000), rssi, lq,
             rf_kinds[rf.kind], rf.mhz, rf.width_khz,
             (long long)(scout.scan.last_sync ? (now - scout.scan.last_sync) / 1000 : -1),
             (long long)(sv_v.last_row_us ? (now - sv_v.last_row_us) / 1000 : -1));
    reply(status);
    return true;
}

static bool scout_read_evidence(fpv_evidence_t *evidence) {
    uint32_t elapsed;
    *evidence = (fpv_evidence_t){0};
    if (fast_capture(FPV_SAMPLES, 2, &elapsed)) {
        scout.errors++;
        scout.capture_errors++;
        return false;
    }
    scout.captures++;
    scout.errors = 0;
    *evidence = fpv_detect(DUMP_BUF, scout.bins);
    return true;
}

static void scout_detect_channel(void) {
    fpv_evidence_t evidence;
    unsigned before = scout.scan.mode;
    const bool captured = scout_read_evidence(&evidence);
    if (before == FPV_LOCK) {
        const bool good = captured && evidence.polarity == scout.scan.polarity &&
                          (evidence.h_pairs >= 4 || evidence.v_pairs >= 2);
        scout.lq_history = (uint16_t)((scout.lq_history << 1) | good);
        if (scout.lq_samples < 16) scout.lq_samples++;
        if (good) {
            const int64_t observed_at = esp_timer_get_time();
            scout_log_analog(observed_at);
            if (evidence.h_pairs >= 4) scout.carrier_khz = fpv_carrier_khz(scout.bins, FPV_BINS);
            const uint16_t exact = scout_exact_mhz(scout_current_channel().mhz, scout.carrier_khz);
            if (scout.lq_samples >= 6)
                scout_smartaudio_analog(exact,scout_lq(),scout_level_db(exact,observed_at),observed_at);
        }
    }
    if (captured) {
        if (fpv_observe(&scout.scan, evidence, esp_timer_get_time())) scout_confirmed();
    } else if (scout.scan.mode == FPV_VERIFY) {
        fpv_resume(&scout.scan);
    }
    if (!scout.manual && before == FPV_VERIFY && scout.scan.mode == FPV_SCAN) scout_start_auto(false);
    if (before != scout.scan.mode) scout.dirty = true;
}

static void scout_scan_refresh(int64_t now) {
    if (scout.page != SCOUT_SCAN_PAGE) return;   /* the menu cycle also sweeps under other pages */
    const bool held = scout.scan.mode == FPV_HIT || scout.scan.mode == FPV_LOCK;
    /* Leave the tuner on the video channel while acquiring or recovering field sync. */
    const bool fresh_video = sv_v.tv_ok && sv_v.last_row_us && scout.scan.last_sync &&
                             now - sv_v.last_row_us < SCOUT_VIDEO_RECENT_US &&
                             now - scout.scan.last_sync < SCOUT_VIDEO_RECENT_US;
    /* One waterfall row = 20 sweep slices. While held on a channel a slice used to wait 200 ms
     * (4 s per row); 50 ms gives ~1 s per row for a few ms of retune every 50 ms. */
    const int64_t sweep_period = scout.scan.mode == FPV_SCAN ? 20000 : 50000;
    if (scout.scan.mode != FPV_VERIFY && (!held || fresh_video || scout_full_view >= SCOUT_FULL_WATERFALL) &&
        now - scout.spectrum_tick >= sweep_period)
        scout_update_spectrum(now);
    if (scout.dirty || now - scout.last_draw >= 150000)
        scout_draw(esp_timer_get_time());
    if (scout.video_live) {
        if (scout.video_full) {
            const scout_channel_t channel = scout_current_channel();
            char strength[12], quality[8], overlay[64];
            scout_signal_labels(now,strength,quality);
            snprintf(overlay,sizeof(overlay),"%u MHz   RSSI %s   LQ %s",channel.mhz,strength,quality);
            scout_video_render_mode(esp_timer_get_time(),overlay);
        } else if (!scout_full_view) scout_video_render(esp_timer_get_time());
    }
    bool sync = scout_analog_live(scout.scan.last_sync, now);
    /* Geiger rate = link quality / 10 clicks per second (LQ 100 % -> 10/s), at least 1 while locked. */
    const int lq = scout_lq();
    scout_led_analog_hz = held && sync && !scout.errors && lq >= 0 ? (lq >= 20 ? (unsigned)lq / 10 : 1) : 0;
}

static void scout_shortlist(fpv_evidence_t evidence) {
    if (evidence.h_pairs < 4 && evidence.v_pairs < 2) return;
    const int mhz = (int)scout_channels[scout.channel].mhz;
    if (abs(mhz - (int)scout.skipped_mhz) <= 10) return;
    if (scout.rechecking && mhz == (int)scout_channels[scout.recheck_channel].mhz) return;
    /* The menu sweep keeps no strength, so a zeroed channel stays out of it: the next one can be found. */
    if (scout.page != SCOUT_SCAN_PAGE && scout.page != SCOUT_SIGNAL_CAL &&
        scout_friendly(CYD_SIGNAL_ANALOG, (uint32_t)mhz, SCOUT_LEVEL_LIKELY, esp_timer_get_time())) {
        scout_smartaudio_analog((uint16_t)mhz, 100, scout_level_db((unsigned)mhz, esp_timer_get_time()), esp_timer_get_time());   /* friendly is still occupied */
        return;
    }
    for (unsigned i = 0; i < scout.candidate_count; i++)
        if (mhz == (int)scout_channels[scout.candidates[i].channel].mhz) return;

    const int32_t strength = scout_measure_signal();
    if (strength == INT32_MIN) return;
    unsigned index = 0;
    while (index < scout.candidate_count && strength <= scout.candidates[index].strength)
        index++;
    if (index == SCOUT_CONTENDERS) return;
    if (scout.candidate_count < SCOUT_CONTENDERS) scout.candidate_count++;
    for (unsigned i = scout.candidate_count - 1; i > index; i--)
        scout.candidates[i] = scout.candidates[i - 1];
    scout.candidates[index] = (scout_candidate_t){
        .channel = scout.channel, .strength = strength,
        .sync = {.mode=FPV_VERIFY, .polarity=evidence.polarity, .deadline=INT64_MAX},
    };
}

static void scout_complete_recheck(int winner, int64_t now) {
    if (winner >= 0) {
        const scout_candidate_t chosen = scout.candidates[winner];
        printf("SCOUT recheck switched %u -> %u MHz\n",
               scout_channels[scout.recheck_channel].mhz, scout_channels[chosen.channel].mhz);
        scout_clear_signal();
        scout.channel = chosen.channel;
        scout.scan = chosen.sync;
        scout_confirmed();
    } else {
        scout.channel = scout.recheck_channel;
        scout.rechecking = scout.comparing = false;
        scout.candidate_count = 0;
        scout.tuned = false;
        scout.next_check = 0;
        scout.dirty = true;
        printf("SCOUT recheck stayed %u MHz\n", scout_channels[scout.channel].mhz);
    }
    scout.recheck_after = now + SCOUT_RECHECK_COOLDOWN_US;
}

static unsigned scout_check_coverage(const scout_candidate_t *candidate) {
    return 100 * candidate->valid_h / candidate->observations;
}

static unsigned scout_check_picture(const scout_candidate_t *candidate) {
    return candidate->video_checks ? 256 * candidate->clean_lines / candidate->video_checks : 0;
}

static int scout_recheck_winner(void) {
    const unsigned count = scout.candidate_count - 1;
    const scout_candidate_t *current = &scout.candidates[count];
    if (current->observations < SCOUT_RECHECK_MIN_CHECKS) return -1;
    const unsigned current_coverage = scout_check_coverage(current);
    const unsigned current_picture = scout_check_picture(current);
    int best = -1;
    unsigned best_coverage = 0, best_picture = 0;
    for (unsigned i = 0; i < count; ++i) {
        const scout_candidate_t *candidate = &scout.candidates[i];
        if (candidate->sync.mode != FPV_HIT || candidate->observations < SCOUT_RECHECK_MIN_CHECKS)
            continue;
        const unsigned coverage = scout_check_coverage(candidate);
        const unsigned picture = scout_check_picture(candidate);
        const bool comparable_picture = current->video_checks >= SCOUT_COMPARE_VIDEO_MIN &&
                                        candidate->video_checks >= SCOUT_COMPARE_VIDEO_MIN;
        const bool steadier = coverage >= current_coverage + SCOUT_RECHECK_GAIN &&
                              (!comparable_picture || picture + 128 >= current_picture);
        const bool cleaner = comparable_picture && coverage + 5 >= current_coverage &&
                             picture >= current_picture + 256;
        if ((steadier || cleaner) && (best < 0 || coverage > best_coverage ||
            (coverage == best_coverage && picture > best_picture))) {
            best = (int)i;
            best_coverage = coverage;
            best_picture = picture;
        }
    }
    /* The shortlist's RSSI order resolves equivalent improvements. */
    return best;
}

static void scout_finish_comparison(int64_t now) {
    if (scout.rechecking) {
        scout.last_compared = scout.candidate_count;
        scout.compare_us = now - scout.compare_start;
        const int winner = scout_recheck_winner();
        const int64_t last_sync = scout.candidates[scout.candidate_count - 1].sync.last_sync;
        if (winner < 0 && last_sync > scout.scan.last_sync) scout.scan.last_sync = last_sync;
        scout_complete_recheck(winner, now);
        return;
    }
    int best = -1;
    unsigned best_quality = 0;
    /* Candidates are already ordered by RF strength. Use it to break ties. */
    for (unsigned i = 0; i < scout.candidate_count; i++) {
        const scout_candidate_t *c = &scout.candidates[i];
        if (c->sync.mode != FPV_HIT || !c->observations) continue;
        const unsigned quality = 256 * c->h_pairs / c->observations;
        if (best < 0 || quality > best_quality) {
            best = (int)i;
            best_quality = quality;
        }
    }
    if (best >= 0 && scout.candidates[best].video_checks >= SCOUT_COMPARE_VIDEO_MIN) {
        const int reference = best;
        const int mhz = scout_channels[scout.candidates[reference].channel].mhz;
        unsigned clean = 256 * scout.candidates[reference].clean_lines / scout.candidates[reference].video_checks;
        const unsigned minimum = clean + 256;
        /* Overlapping frequencies can decode the same sync while clipping the picture. */
        for (unsigned i = 0; i < scout.candidate_count; ++i) {
            const scout_candidate_t *c = &scout.candidates[i];
            if ((int)i == reference || c->sync.mode != FPV_HIT || !c->observations ||
                c->video_checks < SCOUT_COMPARE_VIDEO_MIN ||
                abs((int)scout_channels[c->channel].mhz - mhz) > SCOUT_NEARBY_MHZ) continue;
            const unsigned score = 256 * c->clean_lines / c->video_checks;
            if (score >= minimum && score > clean) {
                best = (int)i;
                clean = score;
                best_quality = 256 * c->h_pairs / c->observations;
            }
        }
    }
    scout.last_compared = scout.candidate_count;
    scout.compare_us = now - scout.compare_start;
    scout.lock_us = best >= 0 ? now - scout.sweep_start : 0;
    if (best >= 0) {
        /* Export the chosen exact channel first, then other independently validated
         * contenders. Adjacent responses to one carrier collapse in the live table. */
        for (unsigned i = 0; i < scout.candidate_count; ++i) {
            const scout_candidate_t *candidate = &scout.candidates[i];
            if ((int)i != best && (candidate->sync.mode != FPV_HIT || candidate->observations < 3)) continue;
            const uint16_t exact = scout_exact_mhz(scout_channels[candidate->channel].mhz, candidate->carrier_khz);
            scout_smartaudio_analog(exact,scout_check_coverage(candidate),scout_level_db(exact,now),now);
        }
    }
    if (best < 0) {
        scout_start_auto(false);
    } else {
        const scout_candidate_t winner = scout.candidates[best];
        scout_clear_signal();
        scout.channel = winner.channel;
        scout.scan = winner.sync;
        scout_confirmed();
        printf("SCOUT cleanest %s %u contenders=%u quality=%u\n",
               scout_channels[scout.channel].name, scout_channels[scout.channel].mhz,
               scout.last_compared, best_quality);
    }
    scout_scan_refresh(now);
}

static void scout_compare_step(int64_t now) {
    if (scout.tuned && now >= scout.compare_until) {
        scout.tuned = false;
        if (++scout.compare_index == scout.candidate_count) {
            scout.compare_index = 0;
            if (++scout.compare_round == SCOUT_COMPARE_ROUNDS) {
                scout_finish_comparison(now);
                return;
            }
        }
    }
    scout_candidate_t *candidate = &scout.candidates[scout.compare_index];
    if (!scout.tuned) {
        scout.channel = candidate->channel;
        scout_tune();
        scout.compare_until = esp_timer_get_time() + SCOUT_COMPARE_DWELL_US;
        scout.compare_next_video = scout.compare_until - SCOUT_COMPARE_DWELL_US + 3000;
    }
    fpv_evidence_t evidence;
    const bool captured = scout_read_evidence(&evidence);
    if (scout.rechecking && !captured) return;
    fpv_observe(&candidate->sync, evidence, esp_timer_get_time());
    /* Expected vertical blanking windows carry little H evidence. */
    if (evidence.polarity != candidate->sync.polarity || evidence.v_pairs < 2 || evidence.h_pairs >= 4) {
        candidate->observations++;
        if (evidence.polarity == candidate->sync.polarity) {
            candidate->h_pairs += evidence.h_pairs;
            if (evidence.h_pairs >= 4) candidate->valid_h++;
            if (evidence.h_pairs >= 4 && scout_smartaudio_auto()) candidate->carrier_khz = fpv_carrier_khz(scout.bins, FPV_BINS);
        }
    }
    if (captured && now >= scout.compare_next_video && (evidence.v_pairs < 2 || evidence.h_pairs >= 4)) {
        scout.compare_next_video = now + SCOUT_COMPARE_VIDEO_US;
        candidate->video_checks++;
        if (evidence.polarity == candidate->sync.polarity && evidence.h_pairs >= 4)
            candidate->clean_lines += scout_video_quality(evidence.polarity);
    }
}

static void scout_sweep_step(int64_t now) {
    if (!scout.channel && !scout.rechecking) {
        if (scout.dirty) scout_scan_refresh(now);
        scout.sweep_start = now = esp_timer_get_time();
    }
    scout_tune();
    fpv_evidence_t evidence;
    if (scout_read_evidence(&evidence)) scout_shortlist(evidence);
    if (scout.page == SCOUT_SCAN_PAGE && !scout.rechecking && now - scout.sweep_label_at >= 75000) {
        scout_draw_scan_channel(true);
        scout.sweep_label_at = now;
        if (now - scout.spectrum_tick >= 75000) scout_update_spectrum(now);
    }
    scout.tuned = false;
    if (++scout.channel < SCOUT_COUNT) return;

    now = esp_timer_get_time();
    scout.sweeps++;
    scout.sweep_us = now - scout.sweep_start;
    scout.channel = 0;
    scout.skipped_mhz = 0;
    if (scout.rechecking) {
        if (!scout.candidate_count) {
            scout_complete_recheck(-1, now);
            return;
        }
        scout.candidates[scout.candidate_count++] = (scout_candidate_t){
            .channel = scout.recheck_channel,
            .sync = {.mode=FPV_VERIFY, .polarity=scout.scan.polarity, .deadline=INT64_MAX},
        };
    }
    if (scout.candidate_count) {
        scout.comparing = true;
        scout.compare_index = scout.compare_round = 0;
        scout.channel = scout.candidates[0].channel;
        scout.dirty = true;
        if (scout.page == SCOUT_SCAN_PAGE) scout_draw(now);
        scout.compare_start = esp_timer_get_time();
    } else {
        scout.last_compared = 0;
        scout.compare_us = scout.lock_us = 0;
        scout_scan_refresh(now);
    }
}

static void scout_spectrum_page_step(int64_t now) {
    const bool updated = !scout.spectrum_held && scout_update_spectrum(now);
    if (scout.dirty || updated) scout_draw_spectrum_page(now);
}

#if defined(SCOUT_RUST_CORE)
static void scout_control_measure(scout_control_reading_t *signal, scout_rf_quality_t quality) {
    const uint64_t full_scale = 2u * 512u * 512u;
    const uint32_t power = quality.power ? quality.power : 1;
    signal->dbfs = (db100_u64(power) - db100_u64(full_scale) - 50) / 100;
    signal->quality = quality.coherence;
    signal->seen = true;
}

/* A26: park on one 10 MHz slice for SCOUT_LINK_DWELL_US with the continuous engine, turn every
 * 512 samples into a 128-bin max-hold line and let the Rust core time the bursts across hops. */
static void scout_link_dwell(scout_control_t *c, int64_t now) {
    static void *state;
    if (!state) state = heap_caps_malloc(scout_bursts_size(), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t *block = heap_caps_malloc(CONT_WORDS * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    int32_t *x = heap_caps_malloc(SCOUT_LINK_NFFT * 8, MALLOC_CAP_8BIT);
    uint32_t *mx = heap_caps_malloc(SCOUT_LINK_NFFT * 8, MALLOC_CAP_8BIT);
    const unsigned mhz = scout_link_slice_mhz(c->link_slice++);
    if (!state || !block || !x || !mx || !cs_init(SCOUT_LINK_NFFT) ||
        !scout_bursts_init(state, SCOUT_LINK_NFFT, SCOUT_LINK_BIN_HZ, SCOUT_LINK_LINE_US)) {
        c->errors++;
        free(block); free(x); free(mx);
        return;
    }
    uint32_t *acc = mx + SCOUT_LINK_NFFT;   /* unused in max-hold mode */
    uint8_t line[SCOUT_LINK_NFFT];
    const unsigned sh = __builtin_ctz(SCOUT_LINK_NFFT) - 6;
    frequency_mhz = mhz;
    c5_khz_offset = 0;
    rx_channel_mode = rx_bandwidth_phy_mode(20);
    rx_analog_filter = rx_bandwidth_dcap(20);
    rx_ready = false;
    static cont_t cont;
    cont_start(&cont, SCOUT_LINK_RATE_IDX, block, CONT_WORDS);
    const int64_t start = esp_timer_get_time();
    while (esp_timer_get_time() - start < SCOUT_LINK_DWELL_US) {
        if (!cont_next(&cont)) { c->errors++; break; }
        const uint32_t t0 = (uint32_t)(cont.blk_t0 - start);
        for (unsigned at = 0; at + SCOUT_LINK_STEP <= CONT_WORDS; at += SCOUT_LINK_STEP) {
            memset(mx, 0, SCOUT_LINK_NFFT * 4);
            cs_segment(block + at, x, acc, mx, SCOUT_LINK_NFFT, sh, 1);
            for (unsigned bin = 0; bin < SCOUT_LINK_NFFT; bin++) line[bin] = cs_u8f(mx[cs_hpos[bin]], sh);
            scout_bursts_line(state, line, t0 + at / 10u);
        }
    }
    cont_stop(&cont);
    free(block); free(x); free(mx);
    rx_ready = false;
    scout_link_timing_t found;
    if (scout_bursts_result(state, &found) && found.family >= 0) {
        c->link = found;
        c->link_at = now;
        c->link_mhz = (uint16_t)mhz;
    }
}

static void scout_control_capture(int64_t now) {
    scout_control_t *c = &scout.control;
    const unsigned block = c->step / 21, channel = c->step % 21;
    const bool dji = channel == 20;
    const unsigned elrs_channel = ((block * 20 + channel) * 19 + c->phase) % 80;
    frequency_mhz = dji ? 2410 + 21 * block : 2400 + elrs_channel;
    c5_khz_offset = 0;
    rx_channel_mode = rx_bandwidth_phy_mode(dji ? 40 : 20);
    rx_analog_filter = rx_bandwidth_dcap(dji ? 40 : 20);
    rx_ready = false;
    prepare_rx();
    uint32_t elapsed;
    scout_rf_quality_t quality;
    if (dji) {
        if (spec_compute(1,256,16,spec_bins,&elapsed)) {
            c->errors++;
        } else {
            scout_rf_shape_t shape;
            scout_rf_shape(spec_bins,&shape);
            if (shape.width_khz >= 5000) {
                const unsigned mhz = ((int)frequency_mhz * 1000 + shape.offset_khz + 500) / 1000;
                if (mhz >= 2400 && mhz <= 2484) {
                    /* Center the candidate channel at DC and take up to 4 short captures (~1.6 ms)
                     * to span O2/O3/O4 TDD slots. Two independent OFDM timing locks confirm immediately,
                     * or a later lock on the same centre and timing profile confirms. */
                    frequency_mhz = mhz;
                    rx_ready = false;
                    prepare_rx();
                    unsigned hits = 0;
                    uint32_t last_match = 0;
                    scout_rf_quality_t best_q = {0};
                    for (unsigned attempt = 0; attempt < 4 && hits < 2; ++attempt) {
                        if (fast_capture(FPV_SAMPLES,1,&elapsed)) {
                            c->errors++;
                            break;
                        }
                        const uint32_t match = scout_rf_timing(DUMP_BUF,FPV_SAMPLES,SCOUT_TIMING_O4 | SCOUT_TIMING_DJI_15,&quality);
                        if (match == SCOUT_TIMING_O4 || match == SCOUT_TIMING_DJI_15) {
                            if (last_match && last_match != match) hits = 0;
                            hits++;
                            last_match = match;
                            if (quality.coherence >= best_q.coherence) best_q = quality;
                        }
                    }
                    if (hits) {
                        const bool same = c->dji_matches && c->dji_timing == last_match &&
                                          scout_rf_near(c->dji_mhz,mhz) && now-c->dji_at < SCOUT_CONTROL_AGE_US;
                        c->dji_matches = (hits >= 2 || same) ? 2 : 1;
                        c->dji_mhz = (uint16_t)mhz;
                        c->dji_width_khz = (uint16_t)shape.width_khz;
                        c->dji_timing = (uint8_t)last_match;
                        c->dji_at = now;
                        scout_control_measure(&c->dji,best_q);
                    }
                }
            }
        }
    } else {
        unsigned got;
        // The ELRS channel plan starts at 2400.4 MHz. The DDC recenters
        // and filters a single hop before the LoRa timing check.
        if (!ddc_snapshot(16,1600,2,10,400000,&elapsed,&got)) {
            c->errors++;
        } else {
            unsigned sf = scout_elrs_chirps(DUMP_BUF,got,sin_tab,&quality);
            if (sf) {
                if (c->elrs_sf != sf) c->elrs_hops = 0;
                if (!c->elrs_hops) {
                    c->elrs_mhz = frequency_mhz;
                    c->elrs_hops = 1;
                } else if (abs((int)c->elrs_mhz - (int)frequency_mhz) >= 2) {
                    c->elrs_hops = 2;
                }
                c->elrs_sf = sf;
                c->elrs_at = now;
                scout_control_measure(&c->elrs,quality);
            }
        }
    }
    if (++c->step == 84) {
        if (scout.page == SCOUT_CONTROL) scout_link_dwell(c, now);
        c->step = 0;
        c->phase = (c->phase + 7) % 80;
        c->elrs.history = (c->elrs.history << 1) | c->elrs.seen;
        c->dji.history = (c->dji.history << 1) | c->dji.seen;
        c->elrs.seen = c->dji.seen = false;
        c->passes++;
    }
}
#endif

static void scout_control_step(int64_t now) {
    scout_control_t *c = &scout.control;
    const unsigned had_elrs = c->elrs_hops, had_dji = c->dji_matches;
    if (now - c->elrs_at >= SCOUT_CONTROL_AGE_US) c->elrs_hops = 0;
    if (now - c->dji_at >= SCOUT_CONTROL_AGE_US) { c->dji_matches = 0; c->dji_timing = 0; c->dji_width_khz = 0; }
    const bool had_link = c->link_at != 0;
    if (had_link && now - c->link_at >= 3 * 8000000) c->link_at = 0;   /* a dwell visits each slice every 8 passes */
    if (had_elrs >= 2 && !c->elrs_hops) scout_log_lost(SCOUT_LOG_ELRS,0,now);
    if (had_dji >= 2 && !c->dji_matches) scout_log_lost(SCOUT_LOG_DJI_CONTROL,c->dji_mhz,now);
    bool updated = false;
    if (scout.page == SCOUT_CONTROL && now - scout.spectrum_tick >= 150000) {
        updated = scout_update_spectrum(now);
    }
#if defined(SCOUT_RUST_CORE)
    else scout_control_capture(now);
#endif
    if (c->elrs_hops >= 2 && c->elrs_at == now) scout_log_record(SCOUT_LOG_ELRS, 0, c->elrs.dbfs, now);
    if (c->dji_matches >= 2 && c->dji_at == now) scout_log_record(SCOUT_LOG_DJI_CONTROL, c->dji_mhz, c->dji.dbfs, now);
    if (scout.page == SCOUT_CONTROL && (scout.dirty || updated || had_elrs != c->elrs_hops || had_dji != c->dji_matches ||
                                        c->link_at == now || had_link != (c->link_at != 0)))
        scout_draw_control(updated);
}

static unsigned scout_wifi_mhz(unsigned ch) {
    return !ch ? 0 : ch < 14 ? 2407 + ch * 5 : ch == 14 ? 2484 : 5000 + ch * 5;
}

static void scout_remote_id_step(int64_t now) {
    static const uint8_t kinds[] = {SCOUT_LOG_RID_WIFI, SCOUT_LOG_RID_BLE, SCOUT_LOG_DRONE_NAME};
    const unsigned names = scout_rid ? scout_rid->name_matches : 0;
    const unsigned matches = scout_rid ? scout_rid->matches : 0;
    const unsigned ble = scout_rid ? scout_rid->ble_matches : 0;
    scout_rid_poll(now);
    for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; i++)
        if (scout_rid_fresh(&scout_rid->aircraft[i],now))
        {
            scout_fleet_dirty |= scout_fleet_observe(&scout_fleet,&scout_rid->aircraft[i].packet.report);

        }
    scout_fleet_checkpoint(now);
    if (scout_rid && scout_rid->ble_matches != ble) {
        scout_log_record(SCOUT_LOG_RID_BLE,0,scout_rid->latest_ble_rssi,now);
        scout.rid_log_seen[1] = now;
    }
    if (scout_rid && scout_rid->matches - scout_rid->ble_matches != matches - ble) {
        scout_log_record(SCOUT_LOG_RID_WIFI,scout_wifi_mhz(scout_rid->latest_wifi_channel),scout_rid->latest_wifi_rssi,now);
        scout.rid_log_seen[0] = now;
    }
    if (scout_rid && scout_rid->name_matches != names) {
        scout_log_record(SCOUT_LOG_DRONE_NAME,scout_wifi_mhz(scout_rid->latest_name_channel),scout_rid->latest_name_rssi,now);
        scout.rid_log_seen[2] = now;
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (scout.rid_log_seen[i] && now - scout.rid_log_seen[i] >= SCOUT_RID_EXPIRY_US) {
            scout_log_lost(kinds[i],0,now);
            scout.rid_log_seen[i] = 0;
        }
    }
}

static bool scout_cal_check_reference(int64_t now) {
    scout_signal_cal_t *cal = &scout.cal;
    scout_cal_reference_t *r = &cal->result;
    switch (cal->tool) {
    case SCOUT_CAL_ANALOG:
        if (scout.comparing) {
            scout_compare_step(now);
        } else if (scout.scan.mode != FPV_LOCK) {
            scout_sweep_step(now);
        } else {
            if (!scout.tuned) scout_tune();
            if (now >= cal->next_sample) {
                scout_detect_channel();
                cal->next_sample = now + 100000;
            }
            scout_video_capture();
            const int lq = scout_lq();
            if (scout.lq_samples == 16 && lq >= 75 && sv_v.tv_ok &&
                sv_v.rows * 5 >= (unsigned)SCOUT_VIDEO_H * 4) {
                r->mhz = scout_current_channel().mhz;
                r->signal = sv_v.pal ? 1 : 2;
                r->quality = lq;
                r->level = 100 * sv_v.rows / SCOUT_VIDEO_H;
                return true;
            }
        }
        break;
    case SCOUT_CAL_DIGITAL: {
        scout_spectrum_step(now);
        const scout_rf_hit_t hit = scout.digital.shown;
        if (hit.kind && hit.mhz) {
            r->signal = hit.kind;
            r->mhz = hit.mhz;
            r->level = hit.contrast > INT16_MAX ? INT16_MAX : hit.contrast;
            return true;
        }
        break;
    }
    case SCOUT_CAL_CONTROL: {
#if defined(SCOUT_RUST_CORE)
        scout_control_capture(now);
#endif
        const scout_control_t *c = &scout.control;
        if (c->elrs_hops >= 2 || c->dji_matches >= 2) {
            const bool elrs = c->elrs_hops >= 2;
            const scout_control_reading_t *reading = elrs ? &c->elrs : &c->dji;
            r->signal = elrs ? 1 : 2;
            r->level = reading->dbfs;
            r->quality = reading->quality;
            return true;
        }
        break;
    }
    case SCOUT_CAL_RID:
        scout_rid_poll(now);
        if (scout_rid) {
            if (scout_rid->matches > scout_rid->ble_matches) {
                r->signal |= 1;
                r->level = scout_rid->latest_wifi_rssi;
            }
            if (scout_rid->ble_matches) {
                r->signal |= 2;
                r->other_level = scout_rid->latest_ble_rssi;
            }
        }
        return r->signal == 3;
    }
    return false;
}

static void scout_cal_step(int64_t now) {
    scout_signal_cal_t *cal = &scout.cal;
    const bool active = cal->stage == SCOUT_CAL_BASELINE || cal->stage == SCOUT_CAL_CHECK;
    if (active && now >= cal->deadline) {
        scout_cal_finish(cal->tool == SCOUT_CAL_RID && cal->result.signal);
    } else if (cal->stage == SCOUT_CAL_BASELINE) {
        if (!scout.spectrum_step) cal->baseline_error = false;
        scout_spectrum_step(now);
        if (!scout.spectrum_step && scout.spectrum_valid && !cal->baseline_error) {
            if (cal->quiet_plot)
                for (unsigned i = 0; i < SCOUT_SPEC_W; ++i)
                    if (scout.spectrum_plot[i] > cal->quiet_plot[i]) cal->quiet_plot[i] = scout.spectrum_plot[i];
            cal->baseline_total += scout.floor_est;
            if (++cal->baseline_passes == 3) {
                cal->baseline_ready = true;
                cal->result.floor = cal->baseline_total / cal->baseline_passes;
                cal->stage = SCOUT_CAL_READY;
                scout.dirty = true;
            }
        }
    } else if (cal->stage == SCOUT_CAL_CHECK && scout_cal_check_reference(now)) {
        scout_cal_finish(true);
    }
    if (scout.dirty || (active && now - scout.last_draw >= 300000)) scout_draw_calibration(now);
}

/* Take turns on the same PHY. The normal scanner pages run their own routines. */
static void scout_all_step(int64_t now) {
    scout_all_t *all = &scout.all;
    const unsigned previous_phase = all->phase;
    switch (all->phase) {
    case SCOUT_ALL_ANALOG: {
        if (scout.comparing) {
            scout_compare_step(now);
            if (scout.comparing) break;
        } else {
            const unsigned sweeps = scout.sweeps;
            scout_sweep_step(now);
            if (scout.sweeps == sweeps || scout.comparing) break;
        }
        if (scout.scan.mode == FPV_LOCK) {
            all->analog_channel = scout.channel;
            all->analog_polarity = scout.scan.polarity;
            all->analog_at = now;
        } else all->analog_at = 0;   /* the completed sweep no longer finds it: stop warning now */
        scout.spectrum_step = 0;
        all->phase = SCOUT_ALL_DIGITAL;
        break;
    }
    case SCOUT_ALL_DIGITAL:
        scout_spectrum_step(now);
        if (!scout.spectrum_step) all->phase = SCOUT_ALL_CONTROL;
        break;
    case SCOUT_ALL_CONTROL:
        scout_control_step(now);
#if defined(SCOUT_RUST_CORE)
        if (scout.control.step) break;
#endif
        scout_rid_start();
        all->rid_until = esp_timer_get_time() + SCOUT_ALL_RID_US;
        all->phase = SCOUT_ALL_RID;
        break;
    case SCOUT_ALL_RID:
        if (now >= all->rid_until) {
            if (scout_rid) {   /* contacts this window did not hear: after two in a row they are gone */
                const int64_t window = all->rid_until - SCOUT_ALL_RID_US;
                const unsigned gone = scout_rid_sweep(scout_rid->aircraft,window) + scout_rid_sweep(scout_rid->names,window);
                if (gone) { scout.dirty = true; printf("SCOUT RID gone=%u\n",gone); }
            }
            scout_rid_suspend();
            if (saver_may_rest(scout_saver, now, scout_alert_live_at, scout_zero.until != 0) && esp_wifi_stop() == ESP_OK) {
                scout_radio_resting = true;
                all->rid_until = now + SAVER_REST_US;
                all->phase = SCOUT_ALL_REST;
                break;
            }
            scout_start_auto(false);
            all->phase = SCOUT_ALL_ANALOG;
        } else {
            const unsigned reports = scout_rid_recent(scout.last_draw), names = scout_rid_names(scout.last_draw);
            scout_remote_id_step(now);
            if (scout_rid_recent(now) != reports || scout_rid_names(now) != names) scout.dirty = true;
        }
        break;
    case SCOUT_ALL_REST:
        if (now < all->rid_until && scout_saver == SAVER_MAX && !scout_zero.until) break;
        scout_rest_end();
        scout_start_auto(false);
        all->phase = SCOUT_ALL_ANALOG;
        break;
    }
    if (scout.page == SCOUT_MENU && (scout.dirty || previous_phase != all->phase)) scout_draw_all(now);
}
/* The menu cycle under Settings, Alerts or the Signal Log: it scans, the page on screen draws.
 * Its own redraw requests are dropped (the menu redraws whole when it returns). */
static void scout_all_background(int64_t now) {
    const bool dirty = scout.dirty;
    scout_all_step(now);
    scout.dirty = dirty;
}

/* LED colours and Geiger rates for the current detections. A scanner page shows its own signal types;
 * elsewhere every type counts. Types that are active together take turns (cyd_turn.h). */
static void scout_indicator_update(int64_t now) {
    static SCOUT_ALERT_RAM int64_t consumed[4], rid_consumed[SCOUT_RID_CAPACITY];
    /* Clicks / edge halo must track live RF only — not 16 s menu/control card linger. */
    enum { SCOUT_INDICATOR_LIVE_US = 400000LL };
    unsigned hits = 0;
    unsigned hz[CYD_SIGNAL_REMOTE_ID + 1] = {0};
    if (scout.page == SCOUT_SCAN_PAGE) {
        if (scout_analog_live(scout.scan.last_sync, now))
            hz[CYD_SIGNAL_ANALOG] = scout_led_analog_hz;
    } else if (scout.all.analog_at && now - scout.all.analog_at < SCOUT_INDICATOR_LIVE_US) {
        hz[CYD_SIGNAL_ANALOG] = 5;   /* menu: only while the last detect is still fresh */
    }
    const scout_rf_hit_t rf = scout.page == SCOUT_SCAN_PAGE ? scout.digital.shown : scout.all.digital.shown;
    if (rf.kind && rf.mhz && scout_digital_hit_at && now - scout_digital_hit_at < SCOUT_INDICATOR_LIVE_US)
        hz[CYD_SIGNAL_DIGITAL] = scout_indicator_rate(true, rf.contrast, 0);
    /* Control links: link quality / 10 clicks per second, like analog; Remote ID: received dBm
     * (an uncalibrated display scale). */
    const scout_control_t *c = &scout.control;
    if (c->elrs_hops >= 2 && now - c->elrs_at < SCOUT_INDICATOR_LIVE_US)
        hz[CYD_SIGNAL_CONTROL] = c->elrs.quality >= 20 ? c->elrs.quality / 10 : 1;
    if (c->dji_matches >= 2 && now - c->dji_at < SCOUT_INDICATOR_LIVE_US) {
        const unsigned dji = c->dji.quality >= 20 ? c->dji.quality / 10 : 1;
        if (dji > hz[CYD_SIGNAL_CONTROL]) hz[CYD_SIGNAL_CONTROL] = dji;
    }
    for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; ++i) {
        if (!scout_rid_live(&scout_rid->aircraft[i],now) ||
            !scout_rid_wanted(&scout_rid->aircraft[i],now)) continue;
        if (now - scout_rid->aircraft[i].seen >= SCOUT_INDICATOR_LIVE_US) continue;
        const unsigned rid = scout_indicator_scale(scout_rid->aircraft[i].packet.rssi, -95, -40);
        if (rid > hz[CYD_SIGNAL_REMOTE_ID]) hz[CYD_SIGNAL_REMOTE_ID] = rid;
    }
    scout_alert_filter(hz, now);   /* sensitivity and zeroed signals */
    for (unsigned k = CYD_SIGNAL_ANALOG; k <= CYD_SIGNAL_REMOTE_ID; ++k)
        if ((scout.page == SCOUT_SCAN_PAGE && k > CYD_SIGNAL_DIGITAL) || (scout.page == SCOUT_CONTROL && k != CYD_SIGNAL_CONTROL) ||
            (scout.page == SCOUT_REMOTE_ID && k != CYD_SIGNAL_REMOTE_ID)) hz[k] = 0;
    /* Track/identity grace periods still serve the cards and classifier. Only new receive
     * timestamps can pulse the edge/LED/warble; no random pulses from those retained tracks. */
    const int64_t analog_at = scout.page == SCOUT_SCAN_PAGE ? scout.scan.last_sync : scout.all.analog_at;
    if (hz[CYD_SIGNAL_ANALOG] && scout_hit_new(&consumed[0], analog_at, now)) hits |= 1u;
    if (hz[CYD_SIGNAL_DIGITAL] && scout_hit_new(&consumed[1], scout_digital_hit_at, now) &&
        (scout_rf_near(scout_digital_hit_mhz, rf.mhz) ||
         scout_rf_same_family(scout_digital_hit_kind,rf.kind,scout_digital_hit_mhz,rf.mhz)) &&
        (rf.kind == SCOUT_RF_UNKNOWN || scout_digital_hit_kind == rf.kind)) hits |= 2u;
    /* Check both sources independently so a friendly ELRS hit cannot pulse for a stale DJI track. */
    const bool elrs_hit = scout_hit_new(&consumed[2], c->elrs_at, now);
    const bool dji_hit = scout_hit_new(&consumed[3], c->dji_at, now);
    if (hz[CYD_SIGNAL_CONTROL] &&
        ((elrs_hit && c->elrs_hops >= 2 && !scout_friendly(CYD_SIGNAL_CONTROL,1,scout_control_level(c->elrs.dbfs),now)) ||
         (dji_hit && c->dji_matches >= 2 && !scout_friendly(CYD_SIGNAL_CONTROL,2,scout_control_level(c->dji.dbfs),now)))) hits |= 4u;
    for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; ++i)
        if (hz[CYD_SIGNAL_REMOTE_ID] && scout_hit_new(&rid_consumed[i],scout_rid->aircraft[i].seen,now) &&
            scout_rid_wanted(&scout_rid->aircraft[i],now) &&
            now - scout_rid->aircraft[i].seen < SCOUT_INDICATOR_LIVE_US) hits |= 8u;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    unsigned fresh = 0;
#endif
    for (unsigned k = CYD_SIGNAL_ANALOG; k <= CYD_SIGNAL_REMOTE_ID; ++k) {
        const unsigned bit = 1u << (k - 1);
        if (!(hits & bit)) continue;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        /* One advance per detection burst, including after Back to Home. */
        if (!scout_hits_at[k] || now - scout_hits_at[k] >= APOSTLE_NOTICE_US) fresh |= bit;
#endif
        scout_hits_at[k] = now;
        scout_hit_count[k]++;
    }
#if SCOUT_APOSTLE_UI
    if (hits & 1u) {
        apostle_analog_sample = scout.page == SCOUT_SCAN_PAGE ? scout_current_channel() :
                                scout_channels[scout.all.analog_channel];
        apostle_notice_mhz[CYD_SIGNAL_ANALOG] = apostle_analog_sample.mhz;
    }
    if (hits & 2u) apostle_notice_mhz[CYD_SIGNAL_DIGITAL] = rf.mhz;
    if (hits & 4u) apostle_notice_mhz[CYD_SIGNAL_CONTROL] = dji_hit ? c->dji_mhz : 0;
#endif
    if (hits) {
        unsigned kind = 0, key = 0, level = 0;
        for (unsigned k = CYD_SIGNAL_ANALOG; k <= CYD_SIGNAL_REMOTE_ID; ++k) {
            unsigned candidate_key;
            const unsigned candidate_level = scout_alert_level(k,now,&candidate_key);
            if ((hits & (1u << (k - 1))) && candidate_level >= level) {
                kind = k; key = candidate_key; level = candidate_level;
            }
        }
        scout_threat_text(scout_warning.label,sizeof(scout_warning.label),kind,key,level);
        scout_drfsr_result_t result;
        if (scout_drfsr_classify_live(now,&result) &&
            (result.cards_fused >= 2 || result.top_prob_pct[0] >= 45 || result.ambiguous_sibling))
            scout_drfsr_format_label(&result,scout_warning.label,sizeof(scout_warning.label));
        scout_warning.kind = kind;
        scout_warning.at = now;
        scout_redraw_page();
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        if (scout_auto_detail && scout.page == SCOUT_MENU && !scout_dark && !scout.touching && fresh) {
            if (!(fresh & (1u << (kind - 1)))) {
                for (kind = CYD_SIGNAL_ANALOG; !(fresh & (1u << (kind - 1))); ++kind) {}
            }
            if (kind <= CYD_SIGNAL_DIGITAL) scout_open_video_result(kind == CYD_SIGNAL_DIGITAL);
            else scout_open_page(kind == CYD_SIGNAL_CONTROL ? SCOUT_CONTROL : SCOUT_REMOTE_ID);
        }
#endif
    } else if (scout_warning.at && now - scout_warning.at >= SCOUT_INDICATOR_LIVE_US) {
        /* Drop the edge/threat banner as soon as live pulses stop — do not linger for card ages. */
        memset(&scout_warning, 0, sizeof(scout_warning));
        scout_redraw_page();
    }
    cyd_indicator_hits(hits);
}

static void scout_page_step(int64_t now);
static void cyd_ui_step(void) {
    if (!scout.up) return;
    {   /* "SCOUT LOOP": the slowest step each 10 s. Buttons and swipes are sampled once a step, so a slow
         * step drops short presses and turns swipes into taps. */
        static int64_t last, window, worst;
        static unsigned steps;
        const int64_t t = esp_timer_get_time();
        if (last && t - last > worst) worst = t - last;
        last = t;
        steps++;
        if (!window) window = t;
        if (t - window >= 10000000) {
            printf("SCOUT LOOP steps=%u max_ms=%lld page=%u\n", steps, (long long)(worst / 1000), scout.page);
            window = t; worst = 0; steps = 0;
        }
    }
    if (scout_power_step(esp_timer_get_time())) { scout_smartaudio_active(false); vTaskDelay(pdMS_TO_TICKS(40)); return; }   /* powered down */
    /* Nothing to do but wait, with nobody looking: listening for Remote ID, or the radio resting. */
    const bool waiting = scout_saver != SAVER_OFF && scout_dark && SCOUT_BACKGROUND_PAGE(scout.page) &&
                         (scout.all.phase == SCOUT_ALL_RID || scout.all.phase == SCOUT_ALL_REST);
    scout_cpu_slow(waiting);
    scout_battery_step(esp_timer_get_time());
    scout_clock_step(esp_timer_get_time());
    scout_rid_log_checkpoint(esp_timer_get_time(),false);
    scout_page_step(esp_timer_get_time());
    scout_indicator_update(esp_timer_get_time());   /* use this step's loss result before drawing a flash */
    const bool output = scout.page != SCOUT_SIGNAL_CAL && scout.page != SCOUT_BENCH;
    scout_smartaudio_active(output);
    if (output) { scout_manual_log_tick(esp_timer_get_time()); scout_smartaudio_poll(esp_timer_get_time()); }
    scout_alerts_step(esp_timer_get_time());   /* after the page drew: the edge flash goes on top */
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    scout_watch_mask_corners();   /* panel 4-R5 mm fillet — every page, including video */
#endif
    if (waiting) vTaskDelay(pdMS_TO_TICKS(10));
}
static void scout_page_step(int64_t now) {
    if (scout.host) {
        scout.host = false;
        if (scout.rechecking) scout_complete_recheck(-1, now);
        scout.tuned = false;
        scout.next_check = 0;
        scout.dirty = true;
        /* Never carry partial evidence over a host capture or retune. */
        if (scout.scan.mode == FPV_VERIFY) fpv_resume(&scout.scan);
        scout.scan.last_sync = 0;
        scout.lq_history = scout.lq_samples = 0;
        scout.hold_started = now;
        scout_video_reset();
        scout.video_live = false;
        cyd_reclaim_pins();
        if (scout.page == SCOUT_REMOTE_ID) {
            memset(scout.rid_log_seen,0,sizeof(scout.rid_log_seen));
            scout_rid_start();
        }
        if (SCOUT_BACKGROUND_PAGE(scout.page)) scout_reopen_page(scout.page);
        if (scout.page == SCOUT_SCAN_PAGE && !scout.manual && scout.scan.mode == FPV_SCAN)
            scout_start_auto(false);
    }
    scout_input();
    scout_log_checkpoint(now);
    if (scout.tuner_open) {
        if (scout_wallpaper_visible() && cyd_frame_ready() && cyd_wallpaper_update(now)) scout.dirty = true;
        if (scout.dirty) scout_draw_tuner();
        return;
    }
    if (!scout_dark && scout.page != SCOUT_SCAN_PAGE && scout_wallpaper_visible() &&
        (scout.page == SCOUT_MENU || cyd_frame_ready()) && cyd_wallpaper_update(now)) {
        scout_menu_stale = true;
        scout.dirty = true;
    }
    if (scout.page == SCOUT_BENCH) {
        scout_bench_step(now);
        if (scout.dirty || (scout_bench.pattern == PAT_BOUNCE && now-scout.last_draw>=200000))
            scout_draw_bench(now);
        return;
    }
    if (scout.page == SCOUT_SPECTRUM) {
        scout_spectrum_page_step(now);
        return;
    }
    if (scout.page == SCOUT_CONTROL) {
        scout_control_step(now);
        return;
    }
    if (scout.page == SCOUT_MENU) {
        scout_all_step(now);
        return;
    }
    if (scout.page == SCOUT_REMOTE_ID) {
        scout_remote_id_step(now);
        if (scout.dirty || now - scout.last_draw >= 500000) scout_draw_remote_id(now);
        return;
    }
    if (scout.page == SCOUT_SIGNAL_CAL) {
        scout_cal_step(now);
        return;
    }
    if (scout.page == SCOUT_SIGNAL_LOG) {
        scout_all_background(now);
        if (scout.dirty || now - scout.last_draw >= 1000000) scout_draw_signal_log(now);
        return;
    }
    if (scout.page == SCOUT_ALERTS) {
        scout_all_background(now);
        if (scout.dirty) scout_draw_alerts();
        return;
    }
#if SCOUT_APOSTLE_UI
    if (scout.page == SCOUT_SETTINGS) {
        scout_all_background(now);
        if (scout.dirty) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
            scout_watch_hub_draw();
#else
            cyd_apostle_draw(APOSTLE_SETTINGS, apostle_settings_focus, NULL, 0);
#endif
            scout.dirty = false;
        }
        return;
    }
#endif
    if ((scout.page == SCOUT_BATTERY && now - scout.last_draw >= 5000000) ||
        (scout.page == SCOUT_CLOCK && now - scout.last_draw >= 1000000)) scout.dirty = true;
    if (scout.page == SCOUT_SETTINGS || scout.page == SCOUT_DISPLAY || scout.page == SCOUT_SIGNAL_SETTINGS || scout.page == SCOUT_BATTERY || scout.page == SCOUT_CLOCK) {
        scout_all_background(now);
        if (scout.dirty) scout_draw_settings_page();
        return;
    }
    if (scout.page!=SCOUT_SCAN_PAGE) {
        if (scout.dirty) scout_draw_settings();
        return;
    }
    if (scout.scan_plot_dirty && !scout.dirty) scout_draw_scan_plot();
    if (scout.rechecking) {
        if (now - scout.sweep_start >= SCOUT_RECHECK_MAX_US) scout_complete_recheck(-1, now);
        else if (scout.comparing) scout_compare_step(now);
        else scout_sweep_step(now);
        if (scout.dirty) scout_draw(now);
        return;
    }
    if (scout.comparing) {
        scout_compare_step(now);
        if (scout.dirty) scout_draw(now);
        return;
    }
    if (!scout.manual && scout.scan.mode == FPV_SCAN) {
        scout_sweep_step(now);
        return;
    }
    if (scout.scan.mode == FPV_VERIFY && now >= scout.scan.deadline) {
        if (!scout.manual) {
            scout_start_auto(false);
            return;
        }
        fpv_resume(&scout.scan);
        scout.dirty = true;
    }
    const int64_t check_started = esp_timer_get_time();
    if (!scout.tuned) scout_tune();
    bool held = scout.scan.mode == FPV_HIT || scout.scan.mode == FPV_LOCK;
    if (!held || check_started >= scout.next_check) {
        if (held) scout.next_check = check_started + 100000;
        scout_detect_channel();
    }
    if (scout.scan.mode == FPV_HIT || scout.scan.mode == FPV_LOCK) {
        const int64_t previous_row = sv_v.last_row_us;
        if (!scout_video_capture()) scout.capture_errors++;
        /* Decoded rows keep the picture (FRAME_HOLD) but must not refresh RF sync timestamps —
         * otherwise clicks/edge flash linger for seconds after the transmitter is gone. */
        (void)previous_row;
        now = esp_timer_get_time();
        const int64_t last_sync = scout.scan.last_sync ? scout.scan.last_sync : scout.hold_started;
        const int64_t last_activity = sv_v.last_row_us > last_sync ? sv_v.last_row_us : last_sync;
        if (now - last_activity >= sv_FRAME_HOLD_US)
            scout_log_lost(SCOUT_LOG_ANALOG,scout_current_channel().mhz,now);
        if (scout.auto_rescan && now - last_sync >= SCOUT_SYNC_TIMEOUT_US) {
            scout_start_auto(false);
            scout_scan_refresh(now);
            return;
        }
        bool live = scout_video_live(now);
        if (live != scout.video_live) scout.dirty = true;
        scout.video_live = live;
        scout.video_pal = sv_v.pal;
        if (scout_recheck_due(now)) {
            scout_start_recheck(now);
            scout_draw(now);
            return;
        }
    }
    scout_scan_refresh(esp_timer_get_time());
}
