/* SPDX-License-Identifier: GPL-3.0-or-later
 * Alerts: short spoken callouts with a confidence rating, per-type alert tones, Geiger clicks, the
 * screen-edge flash and the LED, all behind one sensitivity filter; the main button (screen, mute,
 * Zero); the PWR key (display on/off, hold 3 s for power off); and the Settings > Alerts page.
 * Included by cyd_ui.h after the drawing helpers.
 */
#pragma once
#include "cyd_voice.h"
#include "button_gesture.h"
#include "scout_jamming.h"
#include "scout_sightings.h"
#include "usb_log.h"
#include <time.h>

static bool scout_voice_on, scout_flash_on = true, scout_audio_ok, scout_muted, scout_stealth;
static uint8_t scout_volume = 1, scout_sensitivity = 1, scout_saver;
#define SCOUT_HAS_BUZZER (cyd_buzzer_pin() >= 0)
/* USB serial log: the SCOUT lines on the USB console, Off by default (NVS "cyd" usb_log). */
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
#define SCOUT_HAS_USB_LOG 1
#else
#define SCOUT_HAS_USB_LOG 0
#endif
static bool scout_usb_log = true;   /* the console is live at boot until scout_load_alerts applies the setting */
/* Vibration motor: Off, buzz on alert callouts, or callouts plus a short buzz per Geiger flash. Mute
 * and Zero stop both; the button-press buzz stays. */
enum { SCOUT_VIBE_OFF, SCOUT_VIBE_ALERTS, SCOUT_VIBE_GEIGER };
static uint8_t scout_vibe = SCOUT_VIBE_ALERTS, scout_vibe_level = 2;
#define SCOUT_HAS_VIBE (cyd_vibration_pin() >= 0)
/* From the AMOLED watch: the Geiger click sound pack, and the callout style - Detailed (type and
 * confidence, "Analog F P V. Likely.") or Simple (the watch's plain lines, "Analog video signal detected."). */
static const char *const scout_pack_names[CYD_CLICK_PACKS] = {"Classic", "Cricket", "Scritch", "Warble", "Ticking"};
static uint8_t scout_pack, scout_simple_voice;
/* Voice repeat: Single = once per signal (and again when it comes closer); Continuous = again every
 * 10 s while it stays; Limited = again every scout_repeat_minutes[scout_repeat_min]. */
enum { SCOUT_REPEAT_SINGLE, SCOUT_REPEAT_CONTINUOUS, SCOUT_REPEAT_LIMITED };
static uint8_t scout_repeat, scout_repeat_min = 1;
static const uint8_t scout_repeat_minutes[] = {1, 2, 5, 10, 15};
#define SCOUT_REPEAT_MINUTES_COUNT (sizeof(scout_repeat_minutes) / sizeof(scout_repeat_minutes[0]))
#define SCOUT_CONTINUOUS_US 10000000LL
#define SCOUT_HAS_CLICK cyd_has_clicks()
#define SCOUT_ALERT_FORGET_US 10000000LL   /* gone this long: the next detection is announced again */
#define SCOUT_TOAST_US 1500000LL
#define SCOUT_KINDS (CYD_SIGNAL_REMOTE_ID + 1)

/* Sensitivity Low / Medium / High: the lowest confidence that still alerts. */
static const uint8_t scout_min_level[3] = {SCOUT_LEVEL_CLOSE, SCOUT_LEVEL_LIKELY, SCOUT_LEVEL_POSSIBLE};

static void scout_alert_save(const char *key, uint8_t value) {
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("cyd", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_u8(nvs, key, value);
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (err != ESP_OK) printf("SCOUT %s save failed: %d\n", key, (int)err);
}

/* Buttons (27,38,54) and cards / panels (17,24,35) are the translucent colours. */
static void scout_apply_opacity(void) {
    cyd_translucent(CYD_RGB(27,38,54), CYD_RGB(17,24,35), scout_opacity_percent[scout_opacity] * 255u / 100u);
}
static void scout_cycle_opacity(void) {
    scout_opacity = (uint8_t)((scout_opacity + 1) % SCOUT_OPACITY_COUNT);
    scout_alert_save("opacity", scout_opacity);
    scout_apply_opacity();
    scout_menu_stale = true;
    scout.dirty = true;
}

/* Mute and Stealth (scout_indicator.h) applied to the settings. */
static scout_outputs_t scout_out(void) {
    return scout_outputs((scout_outputs_t){.voice = scout_voice_on, .clicks = scout_sound_on, .flash = scout_flash_on,
                                           .led = scout_led_on, .vibrate = scout_vibe != SCOUT_VIBE_OFF},
                         scout_muted, scout_stealth);
}
/* Mute covers the clicks and the motor's Geiger buzz; callouts check it themselves. */
static void scout_apply_mute(void) {
    const scout_outputs_t out = scout_out();
    cyd_indicator_enable(out.led, out.clicks);
    cyd_vibrate_geiger(scout_vibe == SCOUT_VIBE_GEIGER && out.vibrate);
}

enum { SCOUT_TIMEOUT_OFF, SCOUT_TIMEOUT_30S, SCOUT_TIMEOUT_1M, SCOUT_TIMEOUT_2M, SCOUT_TIMEOUT_5M, SCOUT_TIMEOUT_COUNT };
static const uint16_t scout_timeout_seconds[] = {0, 30, 60, 120, 300};
static const char *const scout_timeout_labels[] = {"Off", "30 s", "1 min", "2 min", "5 min"};
static uint8_t scout_timeout = SCOUT_TIMEOUT_2M;
static bool scout_wake_on_alert = true;

static void scout_load_alerts(void) {
    scout_fleet_load();
    scout_sightings_load();
    scout_mute_ranges_load();
    scout_audio_ok = scout_options.speaker != PART_NONE && cyd_audio_init();
    uint8_t voice = 1, flash = 1, volume = CONFIG_CYD_C5_VOLUME_DEFAULT, sensitivity = 1, muted = 0, repeat = 0, repeat_min = 1, opacity = 0, vibe = CONFIG_CYD_C5_VIBRATION_DEFAULT, vibe_level = 2, pack = 0, simple = 0, stealth = 0, usb_log = 0;
    bool usb_log_saved = false;
    uint8_t saver = SCOUT_DEVICE == DEVICE_TOUCH169 ? SAVER_SCREEN : SAVER_OFF;   /* the board with a battery connector and gauge */
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        nvs_get_u8(nvs, "opacity", &opacity);
        nvs_get_u8(nvs, "repeat", &repeat);
        nvs_get_u8(nvs, "repeat_min", &repeat_min);
        nvs_get_u8(nvs, "voice", &voice);
        nvs_get_u8(nvs, "flash", &flash);
        nvs_get_u8(nvs, "volume", &volume);
        nvs_get_u8(nvs, "sensitivity", &sensitivity);
        nvs_get_u8(nvs, "mute", &muted);
        nvs_get_u8(nvs, "vibe", &vibe);
        nvs_get_u8(nvs, "vibe_level", &vibe_level);
        nvs_get_u8(nvs, "pack", &pack);
        nvs_get_u8(nvs, "voice_style", &simple);
        nvs_get_u8(nvs, "saver", &saver);
        uint8_t wake_on_alert;
        if (nvs_get_u8(nvs, "wake_on_alert", &wake_on_alert) == ESP_OK)
            scout_wake_on_alert = wake_on_alert != 0;
        if (SCOUT_TOUCH) {
            uint8_t timeout;
            if (nvs_get_u8(nvs, "screen_timeout", &timeout) == ESP_OK && timeout < SCOUT_TIMEOUT_COUNT)
                scout_timeout = timeout;
        }
        nvs_get_u8(nvs, "stealth", &stealth);
        usb_log_saved = nvs_get_u8(nvs, "usb_log", &usb_log) == ESP_OK;
        nvs_close(nvs);
    }
    scout_voice_on = voice && scout_audio_ok;
    scout_flash_on = flash != 0;
    scout_volume = volume < 3 ? volume : 1;
    scout_sensitivity = sensitivity < 3 ? sensitivity : 1;
    scout_muted = muted != 0;
    scout_stealth = stealth != 0;
    scout_opacity = opacity < SCOUT_OPACITY_COUNT ? opacity : 0;
    scout_apply_opacity();
    scout_repeat = repeat <= SCOUT_REPEAT_LIMITED ? repeat : SCOUT_REPEAT_SINGLE;
    scout_repeat_min = repeat_min < SCOUT_REPEAT_MINUTES_COUNT ? repeat_min : 1;
    scout_vibe = vibe <= SCOUT_VIBE_GEIGER ? vibe : SCOUT_VIBE_ALERTS;
    scout_vibe_level = vibe_level < 3 ? vibe_level : 2;
    scout_pack = pack < CYD_CLICK_PACKS ? pack : 0;
    scout_simple_voice = simple != 0;
    scout_saver = saver < SAVER_COUNT ? saver : SAVER_OFF;
    cyd_click_pack(scout_pack);
    cyd_vibrate_level(scout_vibe_level);
    cyd_audio_volume(scout_volume);
    cyd_indicator_sound(scout_volume);
    scout_apply_mute();
    if (SCOUT_HAS_USB_LOG && !usb_log_wanted(usb_log_saved, usb_log)) {
        printf("SCOUT USBLOG off (Settings > Display > USB serial)\n");
        scout_usb_log = !usb_log_set(false, "/dev/console");
    }
}
static void scout_toggle_usb_log(void) {
    const bool on = !scout_usb_log;
    if (!on) printf("SCOUT USBLOG off\n");   /* the last line before the log goes quiet */
    if (!usb_log_set(on, "/dev/console")) return;
    scout_usb_log = on;
    if (on) printf("SCOUT USBLOG on\n");
    scout_alert_save("usb_log", on);
}

/* ------------------------------------------------------- confidence */
/* The current detection of one kind: its identity (key; 0 = none) and confidence. This one counts
 * friendly video too; scout_alert_level leaves every friendly signal out. */
static unsigned scout_alert_video_level(unsigned kind, int64_t now, unsigned *key) {
    *key = 0;
    if (kind == CYD_SIGNAL_ANALOG) {
        if (scout.page == SCOUT_SCAN_PAGE) {
            const unsigned mode = scout.scan.mode;
            if (mode != FPV_HIT && mode != FPV_LOCK && mode != FPV_VERIFY) return SCOUT_LEVEL_NONE;
            if (!scout_analog_live(scout.scan.last_sync, now) || scout.errors || scout.rechecking)
                return SCOUT_LEVEL_NONE;
            *key = scout_current_channel().mhz;
            if (mode == FPV_VERIFY) return SCOUT_LEVEL_POSSIBLE;
            if (mode != FPV_LOCK) return SCOUT_LEVEL_LIKELY;
            const int32_t strength = scout_rssi(now);
            const int lq = scout_lq();
            if (lq >= 80 && strength != INT32_MIN && strength >= 2500) return SCOUT_LEVEL_IMMINENT;
            if (lq >= 60 || (strength != INT32_MIN && strength >= 1500)) return SCOUT_LEVEL_CLOSE;
            return lq >= 0 && lq < 30 ? SCOUT_LEVEL_POSSIBLE : SCOUT_LEVEL_LIKELY;   /* weak link quality */
        }
        if (!scout.all.analog_at || now - scout.all.analog_at >= SCOUT_ALL_ANALOG_AGE_US) return SCOUT_LEVEL_NONE;
        *key = scout_channels[scout.all.analog_channel].mhz;   /* the menu sweep keeps no strength */
        return SCOUT_LEVEL_LIKELY;
    }
    if (kind == CYD_SIGNAL_DIGITAL) {
        static scout_rf_dwell_t dwell;
        const scout_rf_hit_t rf = scout.page == SCOUT_SCAN_PAGE ? scout.digital.shown : scout.all.digital.shown;
        if (!scout_rf_dwelt_hit(&dwell, rf, now)) return SCOUT_LEVEL_NONE;
        if (scout_mute_covers(rf.mhz)) return SCOUT_LEVEL_NONE;   /* A11: a muted range (e.g. LTE 46) */
        *key = rf.mhz;
        return scout_digital_level(&rf);
    }
    return SCOUT_LEVEL_NONE;
}

static SCOUT_ALERT_RAM scout_rid_recall_t scout_rid_contacts;
static scout_rid_absence_t scout_dji_absence[2];
static bool scout_dji_no_rid[SCOUT_KINDS];
static bool scout_dji_warning(void) {
    return scout_dji_no_rid[CYD_SIGNAL_DIGITAL] || scout_dji_no_rid[CYD_SIGNAL_CONTROL];
}
static unsigned scout_dji_priority(unsigned kind, unsigned level, bool dji, int64_t now) {
    const unsigned slot = kind == CYD_SIGNAL_CONTROL;
    scout_dji_no_rid[kind] = scout_rid_absent(&scout_dji_absence[slot],dji && scout_rid,
        scout_rid_recent(now) != 0,scout_rid ? scout_rid->listened_us : 0,now);
    return scout_dji_no_rid[kind] ? SCOUT_LEVEL_IMMINENT : level;
}
static unsigned scout_alert_level(unsigned kind, int64_t now, unsigned *key) {
    *key = 0;
    if (kind == CYD_SIGNAL_CONTROL) {
        const scout_control_t *c = &scout.control;
        int dbfs = INT32_MIN;
        if (c->elrs_hops >= 2 && now - c->elrs_at < SCOUT_CONTROL_AGE_US &&
            !scout_friendly(kind, 1, scout_control_level(c->elrs.dbfs), now)) { *key |= 1; dbfs = c->elrs.dbfs; }
        if (c->dji_matches >= 2 && now - c->dji_at < SCOUT_CONTROL_AGE_US &&
            !scout_friendly(kind, 2, scout_control_level(c->dji.dbfs), now)) { *key |= 2; if (c->dji.dbfs > dbfs) dbfs = c->dji.dbfs; }
        return scout_dji_priority(kind,*key ? scout_control_level(dbfs) : SCOUT_LEVEL_NONE,(*key & 2) != 0,now);
    }
    if (kind == CYD_SIGNAL_REMOTE_ID) {
        int best = INT32_MIN;
        for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; ++i) {
            if (!scout_rid_live(&scout_rid->aircraft[i], now) ||
                !scout_rid_wanted(&scout_rid->aircraft[i], now)) continue;
            /* The key is the contact count: it only grows for an aircraft that is new, not for one
             * coming back within SCOUT_RID_GRACE_US. */
            *key = scout_rid_recall(&scout_rid_contacts, &scout_rid->aircraft[i].packet, now);
            if (scout_rid->aircraft[i].packet.rssi > best) best = scout_rid->aircraft[i].packet.rssi;
            /* A21: the same serial on another visit (gone longer than the grace period) counts again. */
            const scout_rid_packet_t *p = &scout_rid->aircraft[i].packet;
            const uint16_t seen = p->title ? 0 : scout_sighting_contact(p->report.id, now, SCOUT_RID_GRACE_US, (uint32_t)time(NULL));
            if (seen) {
                printf("SCOUT RID seen id=%s count=%u\n", p->report.id, seen);
                if (!scout_sightings_save()) printf("SCOUT RID sightings save failed\n");
            }
        }
        return *key ? scout_rid_level(best) : SCOUT_LEVEL_NONE;
    }
    const unsigned level = scout_alert_video_level(kind, now, key);
    const bool wanted = level && !scout_friendly(kind, *key, level, now);
    if (kind == CYD_SIGNAL_DIGITAL) {
        const scout_rf_hit_t rf = scout.page == SCOUT_SCAN_PAGE ? scout.digital.shown : scout.all.digital.shown;
        return scout_dji_priority(kind,wanted ? level : SCOUT_LEVEL_NONE,wanted && rf.kind == SCOUT_RF_O4,now);
    }
    return wanted ? level : SCOUT_LEVEL_NONE;
}

/* Same signal? A digital centre wanders a few MHz between sweeps; for Remote ID (key = contact
 * count) no new contact since the last callout means nothing new. */
static bool scout_alert_same(unsigned kind, unsigned key, unsigned other) {
    if (!key || !other) return false;
    if (kind == CYD_SIGNAL_DIGITAL) return (key > other ? key - other : other - key) <= 15;
    if (kind == CYD_SIGNAL_REMOTE_ID) return key <= other;
    return key == other;
}

/* ------------------------------------------------------------ callouts */
static SCOUT_ALERT_RAM struct { unsigned key, level; int64_t seen, spoken; } scout_said[SCOUT_KINDS];   /* what each kind last called out */
static SCOUT_ALERT_RAM struct { unsigned key, level; int64_t at; } scout_settle[SCOUT_KINDS];   /* a callout waiting to firm up */
#define SCOUT_SETTLE_US 1500000LL

static bool scout_alert_allowed(unsigned level) {
    return level && level >= scout_min_level[scout_sensitivity];   /* mute keeps the flash and LED: not here */
}

/* Called by scout_indicator_update: filtered signals neither click, flash nor light the LED. */
static void scout_alert_filter(unsigned hz[SCOUT_KINDS], int64_t now) {
    for (unsigned k = CYD_SIGNAL_ANALOG; k < SCOUT_KINDS; k++) {
        unsigned key;
        const unsigned level = scout_alert_level(k, now, &key);
        if (!scout_alert_allowed(level)) hz[k] = 0;
    }
}

/* --------------------------------------------------------- overlays */
static int64_t scout_toast_until;
#define SCOUT_PANEL CYD_RGB(17,24,35)
#define SCOUT_PANEL_X (SCOUT_NARROW ? 6 : 24)   /* 172 px: room for "Zero: nothing found" */
/* A centred panel: line1 in the accent colour, an optional line2, and with progress >= 0 a bar. */
static void scout_overlay(const char *line1, const char *line2, uint16_t accent, int progress_permille) {
    const int width = cyd_width(), height = cyd_height();
    const int x = SCOUT_PANEL_X, w = width - 2 * x, h = progress_permille >= 0 ? 74 : 48, y = height / 2 - h / 2;
    scout_round(x,y,w,h,10,SCOUT_PANEL);
    scout_center(x,y+(line2 ? 6 : 15),w,line1,accent,SCOUT_PANEL);
    if (line2) scout_center(x,y+26,w,line2,CYD_RGB(238,243,250),SCOUT_PANEL);
    if (progress_permille >= 0) {
        cyd_fill(x+14,y+h-16,w-28,6,CYD_RGB(27,38,54));
        cyd_fill(x+14,y+h-16,(w-28)*progress_permille/1000,6,accent);
    }
}
/* Updates a drawn progress panel in place (only line2 and the bar's filled part): no flicker. */
static void scout_overlay_update(const char *line2, uint16_t accent, int progress_permille) {
    const int x = SCOUT_PANEL_X, w = cyd_width() - 2 * x, h = 74, y = cyd_height() / 2 - h / 2;
    if (line2) scout_center(x,y+26,w,line2,CYD_RGB(238,243,250),SCOUT_PANEL);
    cyd_fill(x+14,y+h-16,(w-28)*progress_permille/1000,6,accent);
}
static void scout_toast(const char *text, uint16_t accent, int64_t now) {
    scout_overlay(text, NULL, accent, -1);
    scout_toast_until = now + SCOUT_TOAST_US;
}

/* Jamming is reported as its own kind so it never looks like a drone. */
#define SCOUT_SIGNAL_JAMMING 5

/* Call once per spectrum update with the current plot. Emits a serial line when jamming state changes. */
static void scout_jamming_step(const int16_t *plot, unsigned n, int64_t now) {
    static bool was;
    const bool now_jam = scout_jamming_update(plot, n, now);
    if (now_jam != was) {
        printf("SCOUT ALERT jam %s t_us=%lld\n", now_jam ? "on" : "off", (long long)now);
        if (now_jam) scout_toast("Jamming", CYD_RGB(255,96,96), now);
        was = now_jam;
    }
}
static void scout_redraw_page(void) { scout_menu_stale = true; scout.dirty = true; }
static void scout_warning_ack(void) {
    memset(&scout_warning,0,sizeof(scout_warning));
    scout_redraw_page();
}

static void scout_say(uint8_t clip) { if (scout_audio_ok && !scout_stealth) cyd_audio_say(&clip, 1); }

/* Zero: learn what is on air as friendly. Again with something new on air: add it. Again while all is
 * quiet (or still listening): forget the list. */
static void scout_zero_press(int64_t now) {
    unsigned key, wanted = 0;
    cyd_audio_stop();
    if (scout_zero.until <= now)
        for (unsigned k = CYD_SIGNAL_ANALOG; k < SCOUT_KINDS; k++) wanted += scout_alert_level(k, now, &key) != 0;
    if (scout_zero.until > now || (scout_zero.count && !wanted)) {
        scout_zero = (scout_zero_t){0};
        memset(scout_said, 0, sizeof(scout_said));
        scout_say(CYD_VOICE_REACKNOWLEDGED);
        scout_toast("Zero Cleared", CYD_RGB(255,192,96), now);
        return;
    }
    scout_zero.until = now + SCOUT_ZERO_WINDOW_US;
    scout_say(CYD_VOICE_IGNORED);
    scout_toast("Zeroing...", CYD_RGB(64,218,190), now);
}
static void scout_zero_step(int64_t now) {
    if (!scout_zero.until || now < scout_zero.until) return;
    char text[32];
    scout_zero.until = 0;
    if (scout_zero.count) snprintf(text, sizeof(text), "Zeroed: %u friendly", scout_zero.count);
    else strcpy(text, "Zero: nothing found");
    scout_toast(text, CYD_RGB(64,218,190), now);
}
/* Signal mute (triple press): whatever is alerting now stays quiet for 10 minutes. Pressed again
 * with nothing new on air it steps the same signals to an hour, until restart, then lifts it. */
/* Mark what kind k has alerting now: as a 10 minute signal mute, or as a friend. Returns how many were new. */
static unsigned scout_mark(unsigned k, int64_t now, bool as_friend) {
    unsigned key, added = 0;
    const unsigned level = scout_alert_level(k, now, &key);
    if (!level) return 0;
#define SCOUT_MARK(key_, level_) (added += as_friend ? scout_friend_add(&scout_zero, k, (key_), (level_)) \
                                                  : scout_hush_add(&scout_zero, k, (key_), (level_), now))
    if (k == CYD_SIGNAL_CONTROL) {
        for (unsigned bit = 1; bit <= 2; bit <<= 1)
            if (key & bit) SCOUT_MARK(bit, level);
    } else if (k == CYD_SIGNAL_REMOTE_ID) {
        for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; ++i) {
            const scout_rid_packet_t *p = &scout_rid->aircraft[i].packet;
            if (!scout_rid_wanted(&scout_rid->aircraft[i], now) || !scout_rid_stable(p)) continue;
            if (as_friend && p->report.operator_id[0]) {
                scout_fleet_dirty |= scout_fleet_observe(&scout_fleet,&p->report);
                const int f = scout_fleet_find(&scout_fleet,&p->report);
                if (f >= 0 && !scout_fleet.entry[f].friendly) {
                    scout_fleet.entry[f].friendly = 1; scout_fleet_dirty = true; added++;
                }
            } else SCOUT_MARK(scout_rid_key(p), scout_rid_level(p->rssi));
        }
        if (as_friend && scout_fleet_dirty) (void)scout_fleet_save();
    } else SCOUT_MARK(key, level);
#undef SCOUT_MARK
    return added;
}
/* A hold on a menu card: what that card warns about becomes friendly. Held on a card with nothing to
 * warn about (friends are hidden), that kind's friends and signal mutes are forgotten. */
static void scout_friend_card(unsigned k, int64_t now) {
    static const char *const kinds[] = {"", "Analog", "Digital", "Control", "Remote ID"};
    char text[40];
    cyd_audio_stop();
    const unsigned added = scout_mark(k, now, true);
    if (added) {
        snprintf(text, sizeof(text), "%s: %u friendly", kinds[k], added);
        scout_say(CYD_VOICE_IGNORED);
        scout_toast(text, CYD_RGB(64,218,190), now);
    } else {
        unsigned gone = scout_zero_forget(&scout_zero, k);
        if (k == CYD_SIGNAL_REMOTE_ID) {
            for (unsigned i = 0; i < scout_fleet.count; i++) {
                gone += scout_fleet.entry[i].friendly; scout_fleet.entry[i].friendly = 0;
            }
            if (gone) { scout_fleet_dirty = true; (void)scout_fleet_save(); }
        }
        scout_said[k].key = 0;   /* a forgotten friend is announced again */
        snprintf(text, sizeof(text), gone ? "%s friendlies cleared" : "%s: no friendlies", kinds[k]);
        if (gone) scout_say(CYD_VOICE_REACKNOWLEDGED);
        scout_toast(text, CYD_RGB(255,192,96), now);
    }
    printf("SCOUT ALERT friend kind=%u added=%u\n", k, added);
    if (scout_fleet_dirty && !scout_fleet_save())
        scout_toast("Fleet save failed; retry pending", CYD_RGB(255,192,96), now);
    scout_redraw_page();
}
static void scout_hush_press(int64_t now) {
    unsigned added = 0;
    cyd_audio_stop();
    for (unsigned k = CYD_SIGNAL_ANALOG; k < SCOUT_KINDS; k++) added += scout_mark(k, now, false);
    static const char *const stages[] = {"Signal mute off", "Muted for 10 min", "Muted for 1 hour", "Muted until restart"};
    unsigned stage = SCOUT_HUSH_10_MIN;
    if (!added) {
        if (!scout_hush_count(&scout_zero, now)) { scout_toast("Nothing to mute", CYD_RGB(145,161,182), now); return; }
        stage = scout_hush_next(&scout_zero, now);
    }
    printf("SCOUT ALERT hush stage=%u added=%u\n", stage, added);
    if (stage) scout_say(CYD_VOICE_IGNORED);
    scout_toast(stages[stage], stage ? CYD_RGB(255,192,96) : CYD_RGB(64,218,190), now);
    scout_redraw_page();
}
/* Stealth: voice, clicks, flash and LED off, vibration on. A setting of its own, so the others are
 * kept as they were for when it is switched off. */
static void scout_set_stealth(bool on, int64_t now) {
    cyd_audio_stop();
    scout_stealth = on;
    scout_alert_save("stealth", on);
    scout_apply_mute();
    if (on && scout_vibe != SCOUT_VIBE_OFF) cyd_vibrate(2, 120);   /* felt, not heard */
    scout_toast(on ? "Stealth on" : "Stealth off", on ? CYD_RGB(255,192,96) : CYD_RGB(64,218,190), now);
}
/* Mute silences voice, tones, clicks and alert vibration; the screen flash and LED keep showing (Zero stops those). */
static void scout_toggle_mute(int64_t now) {
    cyd_audio_stop();
    scout_muted = !scout_muted;
    scout_alert_save("mute", scout_muted);
    scout_apply_mute();
    scout_say(scout_muted ? CYD_VOICE_MUTED : CYD_VOICE_UNMUTED);   /* confirmation even when muting */
    scout_toast(scout_muted ? "Alerts Muted" : "Alerts On", scout_muted ? CYD_RGB(255,192,96) : CYD_RGB(64,218,190), now);
    if (scout.page == SCOUT_ALERTS) scout.dirty = true;
}

/* A short buzz that confirms a button press (boards with a motor, unless Vibration is off). */
static void scout_haptic(void) { if (scout_vibe != SCOUT_VIBE_OFF) cyd_vibrate(1, 60); }

/* ------------------------------------------------------------- power */
/* Screen off: the panel sleeps with its backlight off and nothing is sent to it. Scanning, sound, LED and
 * vibration go on.
 * PWR: press = screen off / on, hold = power-off countdown; at 3 s the
 * UI powers down (on battery the board's power switch also cuts the supply at about 3 s).
 * A press while off restarts at once. */
static bool scout_dark, scout_off;
static bool scout_auto_dark;       /* turned off by the battery saver: any touch wakes it */
static int64_t scout_active_at;    /* the latest touch, button press or callout */
static int64_t scout_alert_live_at;   /* the latest moment an alert was allowed through */
#define SCOUT_WAKE_WINDOW_US 30000000LL

static void scout_set_dark(bool dark) {
    if (scout_dark == dark) return;
    scout_dark = dark;
    scout_auto_dark = false;
    scout_active_at = esp_timer_get_time();
    cyd_display_sleep(dark);
    if (dark) return;
    scout_video_invalidate();   /* what was drawn meanwhile never reached the panel */
    scout_redraw_page();
}

static void scout_set_saver(unsigned mode) {
    scout_saver = (uint8_t)mode;
    scout_alert_save("saver", scout_saver);
    scout_active_at = esp_timer_get_time();
    scout.dirty = true;
}
static void scout_set_wake_on_alert(bool enabled) {
    if (scout_wake_on_alert == enabled) return;
    scout_wake_on_alert = enabled;
    scout_alert_save("wake_on_alert", enabled);
    scout.dirty = true;
}
static void scout_screen_step(int64_t now) {
    static bool dim;
    if (scout_dark) { dim = false; return; }
    /* Live video, the bench and a calibration are watched without touching anything. */
    if ((scout.page == SCOUT_SCAN_PAGE && scout.video_live) || scout.page == SCOUT_BENCH || scout.page == SCOUT_SIGNAL_CAL)
        scout_active_at = now;
    const int64_t idle = now - scout_active_at;
    const unsigned level = SCOUT_TOUCH ? saver_touch_screen(scout_saver, scout_timeout_seconds[scout_timeout], idle) :
                                         saver_screen(scout_saver, idle);
    if (level == SCREEN_OFF) { scout_set_dark(true); scout_auto_dark = true; return; }
    if ((level == SCREEN_DIM) != dim) { dim = !dim; cyd_backlight_dim(dim); }
}

/* The main button, the same on every board: BOOT on touch boards, the added Alert button on any. */
static void scout_main_button(bool down, int64_t now) {
    static gesture_t gesture;
    const unsigned action = gesture_step(&gesture, down, now);
    if (!action) return;
    static const char *const names[] = {"", "press", "double", "hold", "triple"};
    printf("SCOUT INPUT button=%s\n", names[action]);
    scout_active_at = now;
    scout_haptic();
    if (action == GESTURE_PRESS) scout_set_dark(!scout_dark);
    else if (action == GESTURE_DOUBLE) scout_toggle_mute(now);
    else if (action == GESTURE_TRIPLE) scout_hush_press(now);
    else scout_zero_press(now);
}
/* Navigation buttons: with the screen off a press only wakes it. Call with each press. */
static bool scout_wake(void) {
    scout_active_at = esp_timer_get_time();
    if (!scout_dark) return false;
    scout_set_dark(false);
    return true;
}

#define SCOUT_SLAP_US 1500000LL

/* Every touch passes through here. A tap reaches the page on release, at the spot it landed, so a
 * slap (palm or finger held 1.5 s anywhere) can mute / unmute without pressing what is under it.
 * Screen off: touches are ignored (pocket), except that while an alert is live (or for 30 s after),
 * or when the battery saver turned it off, a touch wakes the screen. A waking or slapping touch is swallowed until released. */
#define SCOUT_SWIPE_PX 36   /* a touch that moved this far is a swipe, not a tap (CYD taps stay under 20 px) */
#define SCOUT_SLAP_STILL_PX 30   /* a slap is a hold that stays put */
static bool scout_touch_gate(bool raw, int *x, int *y) {
    static bool pressed, swallow, tap;
    static int64_t down_at;
    static int tap_x, tap_y, last_x, last_y, moved;
    static touch_lift_t lift;
    const int64_t now = esp_timer_get_time();
    const bool down = touch_lift_step(&lift, raw, now);   /* a drag that skips contact for a moment stays one touch */
    if (tap) { tap = false; return false; }   /* the tap's one-step press ends: the page sees a release */
    if (scout_dark) {
        if (down && !pressed && (scout_auto_dark || (scout_alert_live_at && now - scout_alert_live_at < SCOUT_WAKE_WINDOW_US))) {
            scout_set_dark(false);
            swallow = true;
        }
        pressed = down;
        return false;
    }
    if (down && !pressed) {
        down_at = now; tap_x = last_x = *x; tap_y = last_y = *y; moved = 0;
        if (now < scout_touch_quiet_until) swallow = true;   /* lift-off bounce right after a page change */
    }
    if (raw) {   /* the position is only read while touching */
        scout_active_at = now;
        last_x = *x;
        last_y = *y;
        const int far = abs(last_x - tap_x) > abs(last_y - tap_y) ? abs(last_x - tap_x) : abs(last_y - tap_y);
        if (far > moved) moved = far;
    }
    const bool released = !down && pressed;
    pressed = down;
    if (swallow) { swallow = down; return false; }
    if (down && moved < SCOUT_SLAP_STILL_PX && now - down_at >= SCOUT_SLAP_US) {
        swallow = true;
        scout_toggle_mute(now);   /* slap: mute / unmute, on every page */
        return false;
    }
    if (!released) return false;
    const int dx = last_x - tap_x, dy = last_y - tap_y;
    printf("SCOUT INPUT touch dx=%d dy=%d ms=%lld\n", dx, dy, (long long)((now - down_at) / 1000));
    /* A held finger that crept a little is a hold (friend a card), not a slow swipe. */
    const bool crept = now - down_at >= SCOUT_FRIEND_HOLD_US && abs(dx) < 60 && abs(dy) < 60;
    if (crept) { /* falls through to the tap below */ }
    else if (abs(dx) >= SCOUT_SWIPE_PX && abs(dx) > abs(dy)) { scout_swipe = dx < 0 ? SCOUT_SWIPE_LEFT : SCOUT_SWIPE_RIGHT; return false; }
    else if (abs(dy) >= SCOUT_SWIPE_PX) { scout_swipe = dy < 0 ? SCOUT_SWIPE_UP : SCOUT_SWIPE_DOWN; scout_swipe_dy = dy; return false; }
    *x = tap_x;
    *y = tap_y;
    scout_tap_held_us = now - down_at;
    tap = true;
    return true;
}

static void scout_power_down(void) {
    scout_say(CYD_VOICE_POWER_OFF);
    scout_overlay("Powering down", NULL, CYD_RGB(255,120,0), 1000);
    vTaskDelay(pdMS_TO_TICKS(1100));   /* let the callout finish */
    cyd_audio_stop();
    scout_battery_save();
    scout_rid_log_checkpoint(esp_timer_get_time(),true);
    scout_log_checkpoint(esp_timer_get_time());
    if (scout_fleet_dirty) (void)scout_fleet_save();
    if (scout_clock_now(esp_timer_get_time())) scout_clock_save(scout_clock_now(esp_timer_get_time()), false);
    scout_rid_stop();
    cyd_indicator_signals(NULL);
    cyd_display_sleep(true);
    scout_off = true;
}

/* Returns true while powered down or counting down: the page then neither scans nor draws, so
 * nothing paints over the countdown panel. */
static bool scout_power_step(int64_t now) {
    static bool previous, held;
    static int64_t down_at;
    static int shown = -1;
    const bool key = cyd_power_key();
    const bool pressed = key && !previous, released = !key && previous;
    previous = key;
    if (scout_off) {
        if (pressed) esp_restart();
        return true;
    }
    if (pressed) { down_at = now; held = false; }
    if (key && now - down_at >= 600000) {
        const uint16_t orange = CYD_RGB(255,120,0);
        const int left = 3 - (int)((now - down_at) / 1000000);
        const int progress = (int)((now - down_at) * 1000 / 3000000);
        char count[32];
        snprintf(count, sizeof(count), "Release to cancel  %d", left);
        if (!held) {   /* first frame of the hold: wake the screen and draw the whole panel once */
            scout_set_dark(false);
            cyd_border(0, 0);
            scout_overlay("Powering off", count, orange, progress);
            held = true;
            shown = left;
        } else scout_overlay_update(left != shown ? count : NULL, orange, progress);
        shown = left;
        if (now - down_at >= 3000000) { scout_power_down(); shown = -1; return true; }
        return true;
    }
    if (released) {
        if (held) { shown = -1; scout_redraw_page(); }   /* cancelled */
        else if (now - down_at >= 30000) {
            scout_set_dark(!scout_dark);
        }
    }
    return false;
}

/* ------------------------------------------------------------ voice */
static bool scout_alert_on[SCOUT_KINDS];
static struct { unsigned kind, key, level; } scout_threat;   /* the strongest alert now, for the readout */
static const char *const scout_alert_kinds[SCOUT_KINDS] = {"none", "analog", "digital", "control", "remote_id"};
static void scout_alert_voice(int64_t now) {
    static const uint8_t level_clip[] = {0, CYD_VOICE_POSSIBLE, CYD_VOICE_LIKELY, CYD_VOICE_CLOSE, CYD_VOICE_IMMINENT};
    scout_threat.kind = scout_threat.level = 0;
    for (unsigned k = CYD_SIGNAL_ANALOG; k < SCOUT_KINDS; k++) {
        unsigned key;
        const unsigned level = scout_alert_level(k, now, &key);
        if (scout_alert_allowed(level) && (level > scout_threat.level || (level && scout_dji_no_rid[k]))) {
            scout_threat.kind = k; scout_threat.key = key; scout_threat.level = level;
        }
        if (scout_alert_allowed(level) != scout_alert_on[k]) {   /* for tools/field-test */
            scout_alert_on[k] = !scout_alert_on[k];
            printf("SCOUT ALERT %s kind=%s key=%u level=%u t_us=%lld\n", scout_alert_on[k] ? "on" : "off",
                   scout_alert_kinds[k], key, level, (long long)now);
        }
        if (!scout_alert_allowed(level)) {
            const int64_t forget = k == CYD_SIGNAL_REMOTE_ID ? SCOUT_RID_GRACE_US : SCOUT_ALERT_FORGET_US;
            if (scout_said[k].key && now - scout_said[k].seen > forget) scout_said[k].key = 0;
            continue;
        }
        const bool same = scout_alert_same(k, key, scout_said[k].key);   /* Remote ID: fewer aircraft is not news */
        scout_said[k].seen = now;
        scout_alert_live_at = now;
        if (same && key < scout_said[k].key) scout_said[k].key = key;   /* so the count climbing back is */
        /* Repeat setting: the same signal is called out again, at its current confidence, once the
         * interval since its last callout has passed. */
        const int64_t repeat_us = scout_repeat == SCOUT_REPEAT_CONTINUOUS ? SCOUT_CONTINUOUS_US :
                                  scout_repeat == SCOUT_REPEAT_LIMITED ? scout_repeat_minutes[scout_repeat_min] * 60000000LL : 0;
        const bool repeat = same && repeat_us && now - scout_said[k].spoken >= repeat_us;
        if (repeat && (!scout_hits_at[k] || now - scout_hits_at[k] >= SCOUT_HIT_FRESH_US)) continue;
        /* Announce a new signal, or the same one coming closer; never a fade (no chatter). */
        if (same && level <= scout_said[k].level && !repeat) { scout_settle[k].at = 0; continue; }
        /* Settle first: a signal usually firms up within a second (hit, then lock), so wait and call
         * it out once at the highest confidence reached; "contact imminent" and repeats go out at once. */
        if (!scout_settle[k].at || !scout_alert_same(k, key, scout_settle[k].key)) {
            scout_settle[k].at = now;
            scout_settle[k].key = key;
            scout_settle[k].level = level;
        }
        if (level > scout_settle[k].level) scout_settle[k].level = level;
        if (!repeat && scout_settle[k].level < SCOUT_LEVEL_IMMINENT && now - scout_settle[k].at < SCOUT_SETTLE_US) continue;
        const unsigned said_level = repeat && level < scout_settle[k].level ? level : scout_settle[k].level;
        scout_settle[k].at = 0;
        scout_said[k].key = key;
        scout_said[k].level = said_level;
        scout_said[k].spoken = now;
        scout_active_at = now;
        printf("SCOUT ALERT say kind=%s key=%u level=%u t_us=%lld\n", scout_alert_kinds[k], key, said_level, (long long)now);
        const scout_outputs_t out = scout_out();
        if (saver_wake_on_detection(scout_wake_on_alert, scout_dark, scout_stealth, !same)) scout_set_dark(false);
        if (out.vibrate) {   /* more and longer pulses the closer it is */
            static const uint8_t pulses[] = {0, 1, 1, 2, 3};
            cyd_vibrate(pulses[said_level], said_level >= SCOUT_LEVEL_IMMINENT ? 350 : 220);
        }
        if (!out.voice) continue;
        uint8_t clips[5];
        unsigned n = 0;
        clips[n++] = (uint8_t)CYD_AUDIO_TONE(k);
        if (scout_simple_voice) {   /* the watch's lines: what it is, no confidence */
            static const uint8_t simple[] = {0, CYD_VOICE_SIMPLE_ANALOG, CYD_VOICE_SIMPLE_DIGITAL,
                                             CYD_VOICE_SIMPLE_CONTROL, CYD_VOICE_SIMPLE_REMOTE};
            clips[n++] = simple[k];
            cyd_audio_say(clips, n);
            continue;
        }
        if (k == CYD_SIGNAL_ANALOG) clips[n++] = CYD_VOICE_ANALOG;
        else if (k == CYD_SIGNAL_DIGITAL) {
            const scout_rf_hit_t rf = scout.page == SCOUT_SCAN_PAGE ? scout.digital.shown : scout.all.digital.shown;
            clips[n++] = rf.kind == SCOUT_RF_O4 ? CYD_VOICE_DJI_O4 : rf.kind == SCOUT_RF_AVATAR ? CYD_VOICE_AVATAR : CYD_VOICE_DIGITAL;
        } else if (k == CYD_SIGNAL_CONTROL) {
            if (key & 1) clips[n++] = CYD_VOICE_ELRS;
            if (key & 2) clips[n++] = CYD_VOICE_DJI_CONTROL;
        } else clips[n++] = CYD_VOICE_REMOTE_ID;
        /* Absence is an alert priority, not a claim that distance is "contact imminent". */
        if (!scout_dji_no_rid[k]) clips[n++] = level_clip[said_level];
        cyd_audio_say(clips, n);
    }
}

/* ------------------------------------------------------- edge flash */
typedef struct {
    uint32_t source;
    int64_t at;
    int32_t level;
    int8_t trend;
} scout_flash_sample_t;
static SCOUT_ALERT_RAM scout_flash_sample_t scout_flash_samples[3];

static void scout_flash_sample(unsigned slot, uint32_t source, int64_t at, int32_t centidb) {
    scout_flash_sample_t *sample = &scout_flash_samples[slot];
    if (!at || !source) { sample->at = 0; sample->trend = 0; return; }
    if (sample->source == source && sample->at == at) return;
    const int32_t delta = centidb - sample->level;
    const bool comparable = sample->source == source && sample->at && at > sample->at && at - sample->at <= 20000000;
    *sample = (scout_flash_sample_t){source,at,centidb,comparable ? (delta >= 300) - (delta <= -300) : 0};
}

static void scout_flash_samples_update(int64_t now) {
    const int32_t analog = scout.page == SCOUT_SCAN_PAGE && scout.scan.mode == FPV_LOCK ? scout_rssi(now) : INT32_MIN;
    scout_flash_sample(0,analog == INT32_MIN ? 0 : scout_current_channel().mhz,scout.spectrum_updated,
                       analog == INT32_MIN ? 0 : analog);
    const scout_rf_hit_t digital = scout.page == SCOUT_SCAN_PAGE ? scout.digital.shown : scout.all.digital.shown;
    const bool have_digital = digital.kind && (scout.page == SCOUT_SCAN_PAGE ||
                                              (SCOUT_BACKGROUND_PAGE(scout.page) && scout.all.phase != SCOUT_ALL_DIGITAL));
    scout_flash_sample(1,have_digital ? ((uint32_t)digital.kind << 16) | digital.mhz : 0,
                       scout.spectrum_updated,digital.contrast);
    const scout_control_t *control = &scout.control;
    const bool elrs = control->elrs_hops >= 2 && now-control->elrs_at < SCOUT_CONTROL_AGE_US;
    const bool dji = control->dji_matches >= 2 && now-control->dji_at < SCOUT_CONTROL_AGE_US;
    scout_flash_sample(2,elrs == dji ? 0 : elrs ? 1 : 2,elrs ? control->elrs_at : control->dji_at,
                       100 * (elrs ? control->elrs.dbfs : control->dji.dbfs));
}

static int scout_flash_direction(cyd_signal_t kind, int64_t now) {
    if (kind >= CYD_SIGNAL_ANALOG && kind <= CYD_SIGNAL_CONTROL) {
        const scout_flash_sample_t *sample = &scout_flash_samples[kind-CYD_SIGNAL_ANALOG];
        return sample->at && now-sample->at < 10000000 ? sample->trend : 0;
    }
    if (kind == CYD_SIGNAL_REMOTE_ID) {
        const scout_rid_entry_t *only = NULL;
        for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; i++) {
            const scout_rid_entry_t *entry = &scout_rid->aircraft[i];
            if (!scout_rid_live(entry,now) || !scout_rid_wanted(entry,now)) continue;
            if (only) return 0;  /* the flash identifies a signal type, not one of several contacts */
            only = entry;
        }
        if (only) return scout_rid_trend(only,now);
    }
    return 0;
}

/* All active halo colours share a Geiger pulse. The fade uses steps to limit display traffic. */
static void scout_alert_flash(int64_t now) {
    unsigned strength = 0, step = 0, count = 0;
    cyd_border_segment_t segments[4];
    if (SCOUT_TOUCH) scout_flash_samples_update(now);
    /* Not over video that reaches the screen edges (full screen, landscape preview): every video row
     * would cover the flash and send it again, which flickers. */
    const bool edge_video = scout.page == SCOUT_SCAN_PAGE &&
                            (scout_full_view || (scout.video_live && SCOUT_VIDEO_X < 18));
    if (scout_out().flash && !scout_dark && !edge_video) {
        int64_t at;
        const unsigned mask = cyd_indicator_halo(&at);
        const int64_t age = now - at;
        strength = !at || !mask || age < 0 ? 0 : age < 90000 ? 220 : age < 180000 ? 140 : age < 300000 ? 70 : 0;
        if (strength) {
            static const uint16_t colours[] = {0, CYD_RGB(255,210,0), CYD_RGB(255,120,0), CYD_RGB(0,230,90), CYD_RGB(40,110,255)};
            step = (unsigned)(age / 60000) * 3;
            for (unsigned kind = CYD_SIGNAL_ANALOG; kind <= CYD_SIGNAL_REMOTE_ID; kind++) {
                if (!(mask & (1u << (kind - 1)))) continue;
                segments[count++] = (cyd_border_segment_t){colours[kind], SCOUT_TOUCH ? scout_flash_direction(kind, now) : 0};
            }
        }
    }
    cyd_border_segments(segments, count, strength, step);
}

/* Battery warnings (the watch's): "Battery low" at 15 % and below, every 5 minutes; "Battery critical"
 * at 5 % and below, every minute. Not while charging. A toast always; the voice unless off or muted. */
static void scout_battery_warn(int64_t now) {
    static int64_t next_at;
    static unsigned last_level;
    int percent;
    bool charging;
    if (!scout_battery(&percent, &charging) || charging) { last_level = 0; return; }
    const unsigned level = percent <= 5 ? 2 : percent <= 15 ? 1 : 0;
    if (level == last_level && now < next_at) return;
    last_level = level;
    if (!level) return;
    next_at = now + (level == 2 ? 60 : 300) * 1000000LL;
    scout_toast(level == 2 ? "Battery critical" : "Battery low", level == 2 ? CYD_RGB(255,70,60) : CYD_RGB(255,192,96), now);
    if (scout_out().voice) scout_say(level == 2 ? CYD_VOICE_BATTERY_CRITICAL : CYD_VOICE_BATTERY_LOW);
}

/* Last warning, retained until tapped or restarted. The edge/warble alone indicate fresh RF. */
static void scout_threat_draw(void) {
    static SCOUT_ALERT_RAM char shown[64];
    char text[64];
    static const uint16_t colours[] = {0, CYD_RGB(255,210,0), CYD_RGB(255,120,0), CYD_RGB(0,230,90), CYD_RGB(40,110,255)};
    const bool hidden = scout_dark || scout.page == SCOUT_MENU || scout.page == SCOUT_BENCH || scout_full_view ||
#if SCOUT_APOSTLE_UI
                        scout.page == SCOUT_REMOTE_ID || scout.page == SCOUT_SPECTRUM || scout.page == SCOUT_SETTINGS ||
#endif
                        scout.video_full || scout.tuner_open;
    scout_warning_text(text, sizeof(text), esp_timer_get_time());
    if (hidden) text[0] = 0;
    const bool jam = !hidden && !text[0] && scout_jamming_active();   /* a drone alert outranks it */
    if (jam) snprintf(text,sizeof(text),"JAMMING");
    const bool changed = strcmp(text, shown) != 0;
    if (!changed && !(text[0] && scout_title_painted)) return;
    scout_title_painted = false;
    if (!text[0]) {   /* gone: the page's own title comes back */
        shown[0] = 0;
        if (!hidden) scout_redraw_page();
        return;
    }
    strcpy(shown, text);
    const int x = SCOUT_TOUCH ? 72 : 8, w = cyd_width() - x - 8;
    const int font = cyd_label_width(text, CYD_FONT_UI) <= w - 12 ? CYD_FONT_UI : CYD_FONT_SMALL;
    const scout_bg_label_t label[] = {{x + (w - cyd_label_width(text, font)) / 2, font == CYD_FONT_UI ? 11 : 14, text, CYD_RGB(10,14,20), font}};
    scout_pill(x, 6, w, 28, jam ? CYD_RGB(255,96,96) : colours[scout_warning.kind <= CYD_SIGNAL_REMOTE_ID ? scout_warning.kind : 0], label, 1);
}

/* A18 Track: while tracking, a click that comes faster the stronger the tracked signal is. Mute and Stealth apply. */
static void scout_hunt_click(int64_t now) {
    static int64_t next_at;
    if (!scout_hunt_active() || scout.page != SCOUT_SPECTRUM || !scout_out().clicks) { next_at = 0; return; }
    if (now < next_at) return;
    cyd_audio_click(CYD_SIGNAL_ANALOG);
    next_at = now + scout_hunt_interval_us(scout_hunt.rssi - scout.floor_est);
}
static void scout_alerts_step(int64_t now) {
    static int64_t warning_second;
    if (scout_warning.at && now / 1000000 != warning_second) {
        warning_second = now / 1000000;
        scout_redraw_page();
    }
    if (scout_toast_until && now >= scout_toast_until) { scout_toast_until = 0; scout_redraw_page(); }
    scout_hunt_click(now);
    scout_zero_step(now);
    if (scout.page != SCOUT_BENCH) scout_alert_voice(now);
    scout_threat_draw();
    scout_alert_flash(now);
    scout_battery_warn(now);
    scout_screen_step(now);
}

/* ------------------------------------------------------ settings page */
/* Rows a board cannot use are left out. Switching a setting never plays it: Test alerts does. */
enum { SCOUT_ALERT_VOICE, SCOUT_ALERT_REPEAT, SCOUT_ALERT_REPEAT_MIN, SCOUT_ALERT_CLICKS, SCOUT_ALERT_FLASH,
       SCOUT_ALERT_LED, SCOUT_ALERT_VOLUME, SCOUT_ALERT_VIBE, SCOUT_ALERT_VIBE_LEVEL, SCOUT_ALERT_PACK, SCOUT_ALERT_STYLE, SCOUT_ALERT_SENSITIVITY, SCOUT_ALERT_STEALTH, SCOUT_ALERT_LTE, SCOUT_ALERT_TEST, SCOUT_ALERT_MORE,
       SCOUT_ALERT_MAX_ROWS };
#define SCOUT_ALERT_MIN_PITCH 28   /* more rows than fit at this pitch: the list goes over pages ("More") */
static unsigned scout_alert_page, scout_alert_pages = 1;
#define SCOUT_ALERT_Y 42
/* Rows share the height under the title: up to 36 px apart, closer when a board shows many. */
static int scout_alert_pitch(unsigned count) {
    const int fit = (cyd_height() - SCOUT_ALERT_Y - 2) / (int)count;
    return fit < 36 ? fit : 36;
}
#define SCOUT_ALERT_H(pitch) ((pitch) - 4)

static unsigned scout_alert_rows(uint8_t rows[SCOUT_ALERT_MAX_ROWS]) {
    uint8_t all[SCOUT_ALERT_MAX_ROWS];
    unsigned n = 0;
    if (scout_audio_ok) rows[n++] = SCOUT_ALERT_VOICE;
    if (scout_audio_ok) rows[n++] = SCOUT_ALERT_REPEAT;
    if (scout_audio_ok && scout_repeat == SCOUT_REPEAT_LIMITED) rows[n++] = SCOUT_ALERT_REPEAT_MIN;
    if (scout_audio_ok) rows[n++] = SCOUT_ALERT_STYLE;
    if (SCOUT_HAS_CLICK) rows[n++] = SCOUT_ALERT_CLICKS;
    if (SCOUT_HAS_CLICK) rows[n++] = SCOUT_ALERT_PACK;
    if (cyd_frame_ready()) rows[n++] = SCOUT_ALERT_FLASH;
    if (CYD_PIN_LED >= 0) rows[n++] = SCOUT_ALERT_LED;
    if (scout_audio_ok || SCOUT_HAS_BUZZER) rows[n++] = SCOUT_ALERT_VOLUME;
    if (SCOUT_HAS_VIBE) rows[n++] = SCOUT_ALERT_VIBE;
    if (SCOUT_HAS_VIBE && scout_vibe != SCOUT_VIBE_OFF) rows[n++] = SCOUT_ALERT_VIBE_LEVEL;
    rows[n++] = SCOUT_ALERT_SENSITIVITY;
    rows[n++] = SCOUT_ALERT_STEALTH;
    rows[n++] = SCOUT_ALERT_LTE;
    rows[n++] = SCOUT_ALERT_TEST;
#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    const unsigned fit = SCOUT_ALERT_MAX_ROWS;   /* the watch list scrolls (swipe), no More row */
#else
    const unsigned fit = (unsigned)((cyd_height() - SCOUT_ALERT_Y - 2) / SCOUT_ALERT_MIN_PITCH);
#endif
    if (n <= fit) { scout_alert_pages = 1; scout_alert_page = 0; return n; }
    /* Paged: each page shows fit - 1 rows and the More row. */
    memcpy(all, rows, n);
    const unsigned per = fit - 1;
    scout_alert_pages = (n + per - 1) / per;
    scout_alert_page %= scout_alert_pages;
    unsigned count = 0;
    for (unsigned i = scout_alert_page * per; i < n && count < per; i++) rows[count++] = all[i];
    rows[count++] = SCOUT_ALERT_MORE;
    return count;
}

#ifndef SCOUT_ROW_T_DEFINED
#define SCOUT_ROW_T_DEFINED
typedef struct { const char *name, *value; bool on; } scout_row_t;
#endif
static void scout_draw_rows(const char *title, const scout_row_t *rows, unsigned count);

static void scout_draw_alert_list(void) {
    static const char *const volumes[] = {"Low", "Medium", "High"};
    static const char *const sensitivities[] = {"Low", "Medium", "High"};
    static const char *const vibes[] = {"Off", "Alerts", "+ Geiger"};
    static const char *const repeats[] = {"Single", "Continuous", "Limited"};
    static char minutes[12], more[16];
    uint8_t ids[SCOUT_ALERT_MAX_ROWS];
    scout_row_t out[SCOUT_ALERT_MAX_ROWS];
    const unsigned count = scout_alert_rows(ids);
    for (unsigned i = 0; i < count; i++) {
        const char *name = ""; const char *value = NULL; bool on = false;
        switch (ids[i]) {
        case SCOUT_ALERT_VOICE: name = "Voice"; on = scout_voice_on; value = on ? "On" : "Off"; break;
        case SCOUT_ALERT_REPEAT: name = "Voice repeat"; on = true; value = repeats[scout_repeat]; break;
        case SCOUT_ALERT_REPEAT_MIN:
            snprintf(minutes, sizeof(minutes), "%u min", scout_repeat_minutes[scout_repeat_min]);
            name = "Repeat every"; on = true; value = minutes; break;
        case SCOUT_ALERT_CLICKS: name = "Geiger clicks"; on = scout_sound_on; value = on ? "On" : "Off"; break;
        case SCOUT_ALERT_PACK: name = "Click sound"; on = true; value = scout_pack_names[scout_pack]; break;
        case SCOUT_ALERT_STYLE: name = "Callout style"; on = true; value = scout_simple_voice ? "Simple" : "Detailed"; break;
        case SCOUT_ALERT_FLASH: name = "Screen flash"; on = scout_flash_on; value = on ? "On" : "Off"; break;
        case SCOUT_ALERT_LED: name = "LED"; on = scout_led_on; value = on ? "On" : "Off"; break;
        case SCOUT_ALERT_VOLUME: name = "Volume"; on = true; value = volumes[scout_volume]; break;
        case SCOUT_ALERT_VIBE: name = "Vibration"; on = scout_vibe != SCOUT_VIBE_OFF; value = vibes[scout_vibe]; break;
        case SCOUT_ALERT_VIBE_LEVEL: name = "Vibration level"; on = true; value = volumes[scout_vibe_level]; break;
        case SCOUT_ALERT_SENSITIVITY: name = "Sensitivity"; on = true; value = sensitivities[scout_sensitivity]; break;
        case SCOUT_ALERT_STEALTH: name = "Stealth"; on = scout_stealth; value = on ? "On" : "Off"; break;
        case SCOUT_ALERT_LTE: name = "Mute LTE 46 digital"; on = scout_mute_lte_on(); value = on ? "On" : "Off"; break;
        case SCOUT_ALERT_TEST: name = "Test alerts"; break;
        case SCOUT_ALERT_MORE:
            snprintf(more, sizeof(more), "More  %u/%u", scout_alert_page + 1, scout_alert_pages);
            name = more; break;
        }
        out[i] = (scout_row_t){name, value, on};
    }
    scout_draw_rows(scout_muted ? "ALERTS  MUTED" : (scout_stealth ? "ALERTS  STEALTH" : "ALERTS"), out, count);
}

static void scout_set_indicator(bool sound, bool value) {
    scout_alert_save(sound ? "sound" : "led", value);
    if (sound) scout_sound_on = value; else scout_led_on = value;
    scout_apply_mute();
}

/* The phrase, each kind's tone in turn, then the four colours with clicks on LED and screen edge. */
static void scout_alert_test(void) {
    const uint8_t clips[] = {CYD_VOICE_VOICE_TEST, CYD_AUDIO_TONE(1), CYD_AUDIO_TONE(2), CYD_AUDIO_TONE(3), CYD_AUDIO_TONE(4)};
    if (scout_audio_ok && scout_voice_on) cyd_audio_say(clips, sizeof(clips));
    cyd_indicator_test();
    if (scout_vibe != SCOUT_VIBE_OFF) cyd_vibrate(3, 220);
}
static void scout_alert_list_input(int x, int y) {
    if (x >= 8 && x < 66 && y >= 6 && y < 34) { scout_alert_advanced = false; scout.dirty = true; return; }   /* Back: the presets */
    if (x < 16 || x >= cyd_width() - 16 || y < SCOUT_ALERT_Y) return;
    uint8_t rows[SCOUT_ALERT_MAX_ROWS];
    const unsigned count = scout_alert_rows(rows);
    const int pitch = scout_alert_pitch(count);
    const unsigned row = (unsigned)((y - SCOUT_ALERT_Y) / pitch);
    if (row >= count || (y - SCOUT_ALERT_Y) % pitch >= SCOUT_ALERT_H(pitch)) return;
    switch (rows[row]) {
    case SCOUT_ALERT_VOICE:
        scout_voice_on = !scout_voice_on;
        scout_alert_save("voice", scout_voice_on);
        if (!scout_voice_on) cyd_audio_stop();
        break;
    case SCOUT_ALERT_REPEAT:
        scout_repeat = (uint8_t)((scout_repeat + 1) % 3);
        scout_alert_save("repeat", scout_repeat);
        break;
    case SCOUT_ALERT_REPEAT_MIN:
        scout_repeat_min = (uint8_t)((scout_repeat_min + 1) % SCOUT_REPEAT_MINUTES_COUNT);
        scout_alert_save("repeat_min", scout_repeat_min);
        break;
    case SCOUT_ALERT_CLICKS: scout_set_indicator(true, !scout_sound_on); break;
    case SCOUT_ALERT_MORE: scout_alert_page++; break;
    case SCOUT_ALERT_PACK:
        scout_pack = (uint8_t)((scout_pack + 1) % CYD_CLICK_PACKS);
        scout_alert_save("pack", scout_pack);
        cyd_click_pack(scout_pack);
        break;
    case SCOUT_ALERT_STYLE:
        scout_simple_voice = !scout_simple_voice;
        scout_alert_save("voice_style", scout_simple_voice);
        break;
    case SCOUT_ALERT_FLASH: scout_flash_on = !scout_flash_on; scout_alert_save("flash", scout_flash_on); break;
    case SCOUT_ALERT_LED: scout_set_indicator(false, !scout_led_on); break;
    case SCOUT_ALERT_VOLUME:
        scout_volume = (uint8_t)((scout_volume + 1) % 3);
        scout_alert_save("volume", scout_volume);
        cyd_audio_volume(scout_volume);
        cyd_indicator_sound(scout_volume);
        break;
    case SCOUT_ALERT_VIBE:
        scout_vibe = (uint8_t)((scout_vibe + 1) % 3);
        scout_alert_save("vibe", scout_vibe);
        scout_apply_mute();
        break;
    case SCOUT_ALERT_VIBE_LEVEL:
        scout_vibe_level = (uint8_t)((scout_vibe_level + 1) % 3);
        scout_alert_save("vibe_level", scout_vibe_level);
        cyd_vibrate_level(scout_vibe_level);
        break;
    case SCOUT_ALERT_SENSITIVITY:
        scout_sensitivity = (uint8_t)((scout_sensitivity + 1) % 3);
        scout_alert_save("sensitivity", scout_sensitivity);
        break;
    case SCOUT_ALERT_STEALTH: scout_set_stealth(!scout_stealth, esp_timer_get_time()); break;
    case SCOUT_ALERT_LTE:   /* A11: digital alerts 5150-5925 MHz, where LTE band 46 (LAA) looks like a digital link */
        scout_mute_lte_preset(!scout_mute_lte_on());
        if (!scout_mute_ranges_save()) scout_toast("Save failed", CYD_RGB(255,192,96), esp_timer_get_time());
        break;
    case SCOUT_ALERT_TEST: scout_alert_test(); break;
    }
    scout.dirty = true;
}

/* -------------------------------------------------------- settings hub */
#ifndef CONFIG_CYD_C5_TOUCH
#define CONFIG_CYD_C5_TOUCH 0   /* Kconfig leaves a disabled bool undefined */
#endif
/* Settings: six tiles - the four signal types (their own settings and calibration), Display, and
 * the Signal Calibration page. Alerts has its own tile on the menu. */
#define SCOUT_HUB_TILE_H(height) (((height) - 42 - 12 - 12) / 3)
static uint8_t scout_settings_kind = CYD_SIGNAL_ANALOG;   /* the signal type SCOUT_SIGNAL_SETTINGS shows */
static const char *const scout_kind_names[] = {"", "Analog", "Digital", "Control links", "Remote ID"};
static const uint16_t scout_kind_colours[] = {0, CYD_RGB(255,210,0), CYD_RGB(255,120,0), CYD_RGB(0,230,90), CYD_RGB(40,110,255)};
#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* Watch Settings hub: a native list (replaces the letterboxed 170x320 Apostle art). */
enum { SCOUT_WATCH_HUB_ROWS = 8 };
static const char *const scout_watch_hub_names[SCOUT_WATCH_HUB_ROWS] = {
    "Alerts", "Display", "Video", "Control links", "Remote ID", "Calibration", "Clock", "Auto detail"};
static void scout_watch_hub_open(unsigned row) {
    switch (row) {
    case 0: scout_open_page(SCOUT_ALERTS); break;
    case 1: scout_open_page(SCOUT_DISPLAY); break;
    case 2: case 3: case 4:
        scout_settings_kind = (uint8_t)(CYD_SIGNAL_ANALOG + (row - 2));
        scout_open_page(SCOUT_SIGNAL_SETTINGS);
        break;
    case 5: scout_open_page(SCOUT_SIGNAL_CAL); break;
    case 6: scout_open_page(SCOUT_CLOCK); break;
    default: scout_auto_detail = !scout_auto_detail; break;
    }
}
#ifndef SCOUT_ROW_T_DEFINED
#define SCOUT_ROW_T_DEFINED
typedef struct { const char *name, *value; bool on; } scout_row_t;
#endif
static void scout_draw_rows(const char *title, const scout_row_t *rows, unsigned count);
static void scout_watch_hub_draw(void) {
    scout_row_t rows[SCOUT_WATCH_HUB_ROWS];
    for (unsigned i = 0; i < SCOUT_WATCH_HUB_ROWS; ++i) rows[i] = (scout_row_t){scout_watch_hub_names[i], i == SCOUT_WATCH_HUB_ROWS - 1 ? (scout_auto_detail ? "ON" : "OFF") : NULL, false};
    scout_draw_rows("Settings", rows, SCOUT_WATCH_HUB_ROWS);
}
#endif

/* A list page: title, Back, and full-width rows (name left, value right; a NULL value = a button). */
#ifndef SCOUT_ROW_T_DEFINED
#define SCOUT_ROW_T_DEFINED
typedef struct { const char *name, *value; bool on; } scout_row_t;
#endif
#if SCOUT_APOSTLE_UI
static int scout_setup_pitch(unsigned count) {
    if (!count) return SCOUT_SETUP_ROW_PITCH_MAX;
    int pitch = (SCOUT_SETUP_FOOT_Y - SCOUT_SETUP_ROW_Y - 4) / (int)count;
    if (pitch > SCOUT_SETUP_ROW_PITCH_MAX) pitch = SCOUT_SETUP_ROW_PITCH_MAX;
    if (pitch < 22) pitch = 22;
    return pitch;
}
static int scout_setup_row_h(unsigned count) {
    const int pitch = scout_setup_pitch(count);
    return pitch - 6 < 22 ? pitch - 4 : pitch - 6;
}
static void scout_apostle_box(int x, int y, int w, int h, uint16_t colour) {
    int cut = SCOUT_SETUP_CHAMFER;
    if (cut > w / 3) cut = w / 3;
    if (cut > h / 3) cut = h / 3;
    if (cut < 2) cut = 2;
    /* Top + bottom: skip the chamfered corners (TL / BR). */
    cyd_hline(x + cut, y, w - cut, colour);
    cyd_hline(x, y + h - 1, w - cut, colour);
    /* Left + right: skip the chamfered corners (TL / BR). */
    cyd_vline(x, y + cut, h - cut, colour);
    cyd_vline(x + w - 1, y, h - cut, colour);
    /* Top-left diagonal. */
    for (int i = 0; i <= cut; ++i) cyd_hline(x + i, y + cut - i, 1, colour);
    /* Bottom-right diagonal. */
    for (int i = 0; i <= cut; ++i) cyd_hline(x + w - 1 - i, y + h - 1 - (cut - i), 1, colour);
}
static void scout_apostle_setup_chrome(const char *banner, const char *title) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    /* Watch: same native chrome as home; the page title rides in the status banner. */
    (void)banner;
    cyd_watch_chrome(title, WATCH_AMBER, "TAP: SELECT    SWIPE: BACK");
    return;
#endif
    const int width = cyd_width(), height = cyd_height();
    const uint16_t bg = CYD_RGB(7,11,9), border = CYD_RGB(151,99,36), header = CYD_RGB(211,139,53);
    const uint16_t ink = CYD_RGB(8,11,9), amber = CYD_RGB(255,184,46), foot = CYD_RGB(38,31,16);
    const uint16_t foot_ink = CYD_RGB(194,138,62), foot_dim = CYD_RGB(160,120,64);
    cyd_fill(0, 0, width, height, bg);
    scout_apostle_box(6, 6, width - 12, height - 12, border);
    cyd_fill(8, 8, width - 16, 22, header);
    cyd_label(12, 12, "VALE", ink, header, CYD_FONT_UI);
    {
        const char *ss = "SIGNALSCOUT";
        cyd_label(width - 12 - cyd_label_width(ss, CYD_FONT_UI), 12, ss, ink, header, CYD_FONT_UI);
    }
    scout_round(12, 36, width - 24, 26, 4, CYD_RGB(16,26,18));
    scout_apostle_box(12, 36, width - 24, 26, amber);
    {
        const int tw = cyd_label_width(banner, CYD_FONT_UI);
        cyd_label((width - tw) / 2, 41, banner, amber, CYD_RGB(16,26,18), CYD_FONT_UI);
    }
    cyd_label(14, 70, title, amber, bg, CYD_FONT_TITLE);
    cyd_fill(12, SCOUT_SETUP_FOOT_Y, width - 24, 48, foot);
    scout_apostle_box(12, SCOUT_SETUP_FOOT_Y, width - 24, 48, CYD_RGB(161,108,45));
    {
        const char *a = "HOLD: ENTER";
        const char *b = "TAP: NEXT";
        const char *c = "GPIO0: BACK";
        cyd_label((width - cyd_label_width(a, CYD_FONT_UI)) / 2, SCOUT_SETUP_FOOT_Y + 8, a, foot_ink, foot, CYD_FONT_UI);
        cyd_label((width - cyd_label_width(b, CYD_FONT_UI)) / 2, SCOUT_SETUP_FOOT_Y + 26, b, foot_dim, foot, CYD_FONT_UI);
        cyd_label((width - cyd_label_width(c, CYD_FONT_SMALL)) / 2, SCOUT_SETUP_FOOT_Y + 42, c, foot_dim, foot, CYD_FONT_SMALL);
    }
}
#endif
static void scout_draw_rows(const char *title, const scout_row_t *rows, unsigned count) {
#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    {
        const int fit = (WATCH_CONTENT_B - WATCH_CONTENT_Y + (WATCH_ROW_PITCH - WATCH_ROW_H)) / WATCH_ROW_PITCH;
        if (scout_setup_page != scout.page) { scout_setup_page = scout.page; scout_setup_scroll = 0; }
        scout_setup_total = count;
        scout_setup_fit = (unsigned)fit;
        if (count && scout_setup_focus >= count) scout_setup_focus = 0;
        const unsigned max_scroll = count > (unsigned)fit ? count - (unsigned)fit : 0;
        if (scout_setup_scroll > max_scroll) scout_setup_scroll = max_scroll;
        const bool frame = cyd_frame_begin();
        scout_apostle_setup_chrome("CONFIGURATION", title);
        for (int slot = 0; slot < fit && scout_setup_scroll + (unsigned)slot < count; ++slot) {
            const unsigned i = scout_setup_scroll + (unsigned)slot;
            const int y = WATCH_CONTENT_Y + slot * WATCH_ROW_PITCH;
            const bool focused = i == scout_setup_focus;
            const uint16_t row_bg = focused ? WATCH_SEL_BG : WATCH_LANE_BG;
            const uint16_t label_fg = focused ? WATCH_INK_DARK : WATCH_DIM;
            const uint16_t value_fg = focused ? WATCH_INK_DARK : (rows[i].on ? WATCH_AMBER : WATCH_DIM);
            const int text_y = y + (WATCH_ROW_H - 18) / 2;
            cyd_watch_box(WATCH_CONTENT_X, y, WATCH_CONTENT_W - 6, WATCH_ROW_H, row_bg, WATCH_STROKE);
            if (!rows[i].value) {
                const int tw = cyd_label_width(rows[i].name, CYD_FONT_UI);
                cyd_label(WATCH_CONTENT_X + (WATCH_CONTENT_W - 6 - tw) / 2, text_y, rows[i].name,
                          label_fg, row_bg, CYD_FONT_UI);
                continue;
            }
            cyd_label(WATCH_CONTENT_X + 8, text_y, rows[i].name, label_fg, row_bg, CYD_FONT_UI);
            cyd_label(WATCH_CONTENT_X + WATCH_CONTENT_W - 6 - 8 - cyd_label_width(rows[i].value, CYD_FONT_UI),
                      text_y, rows[i].value, value_fg, row_bg, CYD_FONT_UI);
        }
        /* Scroll rail when the list is longer than the glass. */
        if (count > (unsigned)fit) {
            const int rail_x = WATCH_CONTENT_X + WATCH_CONTENT_W - 3, rail_y = WATCH_CONTENT_Y;
            const int rail_h = fit * WATCH_ROW_PITCH - (WATCH_ROW_PITCH - WATCH_ROW_H);
            const int thumb_h = rail_h * fit / (int)count < 12 ? 12 : rail_h * fit / (int)count;
            const int thumb_y = rail_y + (int)((rail_h - thumb_h) * scout_setup_scroll / (max_scroll ? max_scroll : 1));
            cyd_fill(rail_x, rail_y, 3, rail_h, CYD_RGB(38,31,16));
            cyd_fill(rail_x, thumb_y, 3, thumb_h, WATCH_AMBER);
        }
        if (frame) cyd_frame_end(0, 0);
        scout.dirty = false;
        return;
    }
#endif
#if SCOUT_APOSTLE_UI
    const int width = cyd_width();
    const uint16_t sel = CYD_RGB(183,125,48), idle = CYD_RGB(24,32,22), stroke = CYD_RGB(161,108,45);
    const uint16_t ink = CYD_RGB(8,11,9), dim = CYD_RGB(213,161,91), on = CYD_RGB(255,184,46);
    if (count && scout_setup_focus >= count) scout_setup_focus = 0;
    scout_apostle_setup_chrome("CONFIGURATION", title);
    const int pitch = scout_setup_pitch(count), row_h = scout_setup_row_h(count);
    for (unsigned i = 0; i < count; i++) {
        const int y = SCOUT_SETUP_ROW_Y + (int)i * pitch, text_y = y + (row_h - 23) / 2;
        const bool focused = i == scout_setup_focus;
        const uint16_t row_bg = focused ? sel : idle;
        const uint16_t label_fg = focused ? ink : dim;
        const uint16_t value_fg = focused ? ink : (rows[i].on ? on : dim);
        scout_round(12, y, width - 24, row_h, 4, row_bg);
        scout_apostle_box(12, y, width - 24, row_h, stroke);
        if (!rows[i].value) {
            const int tw = cyd_label_width(rows[i].name, CYD_FONT_TITLE);
            cyd_label(12 + (width - 24 - tw) / 2, text_y, rows[i].name, label_fg, row_bg, CYD_FONT_TITLE);
            continue;
        }
        cyd_label(20, text_y, rows[i].name, label_fg, row_bg, CYD_FONT_TITLE);
        cyd_label(width - 28 - cyd_label_width(rows[i].value, CYD_FONT_TITLE), text_y, rows[i].value,
                  value_fg, row_bg, CYD_FONT_TITLE);
    }
    scout.dirty = false;
#else
    const int width = cyd_width(), card_w = width - 32;
    const uint16_t bg = CYD_RGB(10,14,20), button = CYD_RGB(27,38,54);
    const uint16_t white = CYD_RGB(238,243,250), muted = CYD_RGB(145,161,182), teal = CYD_RGB(64,218,190);
    const bool buffered = scout_wallpaper_visible() && cyd_frame_begin();
    const scout_bg_label_t heading[] = {{SCOUT_TITLE_X,8,title,white,CYD_FONT_TITLE}};
    scout_background(0,cyd_height(),bg,heading,1);
    scout_back_button(button,white);
    const int pitch = scout_alert_pitch(count), row_h = SCOUT_ALERT_H(pitch);
    for (unsigned i = 0; i < count; i++) {
        const int y = SCOUT_ALERT_Y + (int)i * pitch, text_y = y + (row_h - 16) / 2;
        scout_round(16,y,card_w,row_h,row_h < 26 ? 7 : 9,button);
        if (!rows[i].value) { scout_center(16,text_y,card_w,rows[i].name,white,button); continue; }
        const cyd_font_t font = SCOUT_TOUCH && row_h < 18 ? CYD_FONT_SMALL : CYD_FONT_UI;
        cyd_label(28,text_y,rows[i].name,muted,button,font);
        cyd_label(16+card_w-12-cyd_label_width(rows[i].value,font),text_y,rows[i].value,
                  rows[i].on ? teal : muted,button,font);
    }
    if (buffered) cyd_frame_end(0,0);
    scout.dirty = false;
#endif
}
static int scout_row_hit(int x, int y, unsigned count) {
#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    {
        const int fit = (WATCH_CONTENT_B - WATCH_CONTENT_Y + (WATCH_ROW_PITCH - WATCH_ROW_H)) / WATCH_ROW_PITCH;
        if (x < WATCH_CONTENT_X || x >= WATCH_CONTENT_X + WATCH_CONTENT_W - 6 || y < WATCH_CONTENT_Y) return -1;
        const int slot = (y - WATCH_CONTENT_Y) / WATCH_ROW_PITCH;
        if (slot >= fit || (y - WATCH_CONTENT_Y) % WATCH_ROW_PITCH >= WATCH_ROW_H) return -1;
        const unsigned row = scout_setup_scroll + (unsigned)slot;
        if (row >= count) return -1;
        scout_setup_focus = row;
        return (int)row;
    }
#endif
#if SCOUT_APOSTLE_UI
    const int pitch = scout_setup_pitch(count), row_h = scout_setup_row_h(count);
    if (x < 12 || x >= cyd_width() - 12 || y < SCOUT_SETUP_ROW_Y) return -1;
    const int row = (y - SCOUT_SETUP_ROW_Y) / pitch;
    return row < (int)count && (y - SCOUT_SETUP_ROW_Y) % pitch < row_h ? row : -1;
#else
    if (x < 16 || x >= cyd_width() - 16 || y < SCOUT_ALERT_Y) return -1;
    const int pitch = scout_alert_pitch(count), row = (y - SCOUT_ALERT_Y) / pitch;
    return row < (int)count && (y - SCOUT_ALERT_Y) % pitch < SCOUT_ALERT_H(pitch) ? row : -1;
#endif
}

/* ------------------------------------------------------- alert presets */
/* The Alerts page (menu tile): Normal / Quiet / Stealth / Loud, Test alerts, and Advanced for the
 * full list above. The preset in force is lit; settings changed in Advanced light none ("Custom"). */
enum { SCOUT_PRESET_ROW_TEST = SCOUT_PRESETS, SCOUT_PRESET_ROW_ADVANCED, SCOUT_PRESET_ROWS };
static scout_alert_setup_t scout_alert_setup(void) {
    return (scout_alert_setup_t){.voice = scout_voice_on, .clicks = scout_sound_on, .flash = scout_flash_on, .led = scout_led_on,
        .stealth = scout_stealth, .vibe = scout_vibe, .repeat = scout_repeat, .volume = scout_volume, .sensitivity = scout_sensitivity};
}
static scout_alert_setup_t scout_alert_has(void) {
    return (scout_alert_setup_t){.voice = scout_audio_ok, .clicks = SCOUT_HAS_CLICK, .flash = cyd_frame_ready(),
                                 .led = CYD_PIN_LED >= 0, .vibe = SCOUT_HAS_VIBE};
}
static void scout_use_preset(unsigned preset, int64_t now) {
    const scout_alert_setup_t s = scout_preset(preset);
    cyd_audio_stop();
    scout_voice_on = s.voice && scout_audio_ok;
    scout_alert_save("voice", s.voice);
    scout_flash_on = s.flash;
    scout_alert_save("flash", s.flash);
    scout_sound_on = s.clicks;
    scout_alert_save("sound", s.clicks);
    scout_led_on = s.led;
    scout_alert_save("led", s.led);
    scout_vibe = s.vibe;
    scout_alert_save("vibe", s.vibe);
    scout_repeat = s.repeat;
    scout_alert_save("repeat", s.repeat);
    scout_sensitivity = s.sensitivity;
    scout_alert_save("sensitivity", s.sensitivity);
    scout_volume = s.volume;
    scout_alert_save("volume", s.volume);
    cyd_audio_volume(scout_volume);
    cyd_indicator_sound(scout_volume);
    static const char *const names[] = {"Normal", "Quiet", "Stealth", "Loud"};
    printf("SCOUT ALERT preset=%s\n", names[preset]);
    if (s.stealth != scout_stealth) scout_set_stealth(s.stealth, now);   /* toasts, buzzes, applies */
    else { scout_apply_mute(); scout_toast(names[preset], CYD_RGB(64,218,190), now); }
}
static void scout_draw_alerts(void) {
    if (scout_alert_advanced) { scout_draw_alert_list(); return; }
    static const char *const names[] = {"Normal", "Quiet", "Stealth", "Loud"};
    static const char *const what[] = {"Everything", "Flash + LED", "Vibrate only", "Repeat, max"};
    const unsigned active = scout_preset_match(scout_alert_setup(), scout_alert_has());
    scout_row_t rows[SCOUT_PRESET_ROWS];
    for (unsigned p = 0; p < SCOUT_PRESETS; p++) rows[p] = (scout_row_t){names[p], what[p], p == active};
    rows[SCOUT_PRESET_ROW_TEST] = (scout_row_t){"Test alerts", NULL, false};
    rows[SCOUT_PRESET_ROW_ADVANCED] = (scout_row_t){active == SCOUT_PRESET_CUSTOM ? "Advanced (custom)" : "Advanced", NULL, false};
    scout_draw_rows(scout_muted ? "Alerts  MUTED" : "Alerts", rows, SCOUT_PRESET_ROWS);
}
static void scout_alerts_input(int x, int y) {
    if (scout_alert_advanced) { scout_alert_list_input(x, y); return; }
    if (x >= 8 && x < 66 && y >= 6 && y < 34) { scout_open_page(SCOUT_MENU); scout.dirty = true; return; }
    const int row = scout_row_hit(x, y, SCOUT_PRESET_ROWS);
    if (row < 0) return;
    if (row < SCOUT_PRESETS) scout_use_preset((unsigned)row, esp_timer_get_time());
    else if (row == SCOUT_PRESET_ROW_TEST) scout_alert_test();
    else { scout_alert_advanced = true; scout_alert_page = 0;
#if SCOUT_APOSTLE_UI
           scout_setup_focus = 0;
#endif
         }
    scout.dirty = true;
}

/* Display rows; the list depends on the board (SD wallpapers, touch calibration). */
enum { SCOUT_DISP_ORIENTATION, SCOUT_DISP_FLIP, SCOUT_DISP_MIRROR, SCOUT_DISP_WALLPAPER, SCOUT_DISP_NEXT_IMAGE, SCOUT_DISP_OPACITY,
       SCOUT_DISP_START, SCOUT_DISP_TOUCH_CAL, SCOUT_DISP_SAVER, SCOUT_DISP_TIMEOUT, SCOUT_DISP_WAKE_ALERT, SCOUT_DISP_BATTERY, SCOUT_DISP_CLOCK, SCOUT_DISP_USB_LOG, SCOUT_DISP_ROWS };
static unsigned scout_display_rows(uint8_t rows[SCOUT_DISP_ROWS]) {
    unsigned n = 0;
    rows[n++] = SCOUT_DISP_ORIENTATION;
    rows[n++] = SCOUT_DISP_FLIP;
    rows[n++] = SCOUT_DISP_MIRROR;
    rows[n++] = SCOUT_DISP_WALLPAPER;
    if (CONFIG_CYD_C5_TOUCH) rows[n++] = SCOUT_DISP_NEXT_IMAGE;   /* wallpapers from the SD card */
    if (cyd_frame_ready()) rows[n++] = SCOUT_DISP_OPACITY;
    rows[n++] = SCOUT_DISP_START;
    if (CONFIG_CYD_C5_TOUCH && !CYD_TOUCH_I2C) rows[n++] = SCOUT_DISP_TOUCH_CAL;
    if (SCOUT_TOUCH) {
        rows[n++] = SCOUT_DISP_TIMEOUT;
        rows[n++] = SCOUT_DISP_WAKE_ALERT;
    }
    rows[n++] = SCOUT_DISP_SAVER;
    if (scout_battery_present) rows[n++] = SCOUT_DISP_BATTERY;
    rows[n++] = SCOUT_DISP_CLOCK;
    if (SCOUT_HAS_USB_LOG) rows[n++] = SCOUT_DISP_USB_LOG;
    return n;
}

static void scout_draw_clock(void) {
    static const char *const names[SCOUT_CLOCK_ROWS] = {"Now", "Hour  +", "Minute  +", "Day  +", "Month  +", "Year  +"};
    const int64_t now = esp_timer_get_time();
    const clock_date_t d = scout_clock_shown(now);
    const int parts[SCOUT_CLOCK_ROWS] = {0, d.hour, d.minute, d.day, d.month, d.year};
    char text[SCOUT_CLOCK_ROWS][32];
    scout_row_t rows[SCOUT_CLOCK_ROWS];
    if (scout_clock_now(now)) clock_text(&scout_clock, scout_clock_now(now), text[0]);
    else strcpy(text[0], "Not set");
    for (unsigned i = 0; i < SCOUT_CLOCK_ROWS; i++) {
        if (i) snprintf(text[i], sizeof(text[i]), "%02d", parts[i]);
        rows[i] = (scout_row_t){names[i], text[i], scout_clock_now(now) != 0};
    }
    scout_draw_rows("Clock", rows, SCOUT_CLOCK_ROWS);
    scout.last_draw = now;
}

/* Battery page: what the meter knows. The last two rows are buttons. */
enum { SCOUT_BATT_CHARGE, SCOUT_BATT_LEFT, SCOUT_BATT_NOW, SCOUT_BATT_RUN, SCOUT_BATT_DRAW, SCOUT_BATT_LIFE,
       SCOUT_BATT_SIZE, SCOUT_BATT_RESET, SCOUT_BATT_ROWS };
static void scout_minutes_text(char out[16], int minutes) {
    if (minutes < 0) strcpy(out, "--");
    else if (minutes < 60) snprintf(out, 16, "%u min", (unsigned)minutes % 60);
    else snprintf(out, 16, "%u h %02u m", (unsigned)minutes / 60 % 1000, (unsigned)minutes % 60);
}
static void scout_draw_battery(void) {
    static const char *const names[SCOUT_BATT_ROWS] = {"Charge", "Time left", "Right now", "This run", "Average draw",
                                                       "Battery life", "Battery size", "Reset history"};
    const battery_meter_t *b = &scout_meter;
    char text[SCOUT_BATT_ROWS][48] = {0}, run[24];
    int percent;
    bool charging;
    if (scout_battery(&percent, &charging)) {
        if (battery_known(b)) snprintf(text[SCOUT_BATT_CHARGE], sizeof(text[0]), "%d%%  %ld mAh", percent, (long)b->kept.charge_uah / 1000);
        else snprintf(text[SCOUT_BATT_CHARGE], sizeof(text[0]), "%d%%", percent);
        snprintf(text[SCOUT_BATT_NOW], sizeof(text[0]), "%d.%02d V  %d mA", b->mv / 1000, b->mv / 10 % 100, b->ma);
    } else strcpy(text[SCOUT_BATT_CHARGE], "No battery");
    if (charging) strcpy(text[SCOUT_BATT_LEFT], "Charging");
    else scout_minutes_text(text[SCOUT_BATT_LEFT], battery_minutes_left(b));
    snprintf(run, sizeof(run), "%lu:%02lu", (unsigned long)b->kept.run_s / 3600, (unsigned long)b->kept.run_s / 60 % 60);
    snprintf(text[SCOUT_BATT_RUN], sizeof(text[0]), "%s h  %lu mAh", run, (unsigned long)b->kept.run_uah / 1000);
    if (battery_average_ma(b) >= 0) snprintf(text[SCOUT_BATT_DRAW], sizeof(text[0]), "%d mA", battery_average_ma(b));
    else strcpy(text[SCOUT_BATT_DRAW], "--");
    scout_minutes_text(text[SCOUT_BATT_LIFE], battery_life_minutes(b));
    if (b->kept.capacity_mah) snprintf(text[SCOUT_BATT_SIZE], sizeof(text[0]), "%lu mAh", (unsigned long)b->kept.capacity_mah);
    else strcpy(text[SCOUT_BATT_SIZE], "Tap to set");
    scout_row_t rows[SCOUT_BATT_ROWS];
    for (unsigned i = 0; i < SCOUT_BATT_ROWS; i++)
        rows[i] = (scout_row_t){names[i], i == SCOUT_BATT_RESET ? NULL : text[i], true};
    scout_draw_rows("Battery", rows, SCOUT_BATT_ROWS);
    scout.last_draw = esp_timer_get_time();
}

/* A signal type's settings rows: Auto rescan (analog), SmartAudio log (analog and digital, when built in), Calibrate. */
enum { SCOUT_SIG_RESCAN, SCOUT_SIG_LOG, SCOUT_SIG_CALIBRATE, SCOUT_SIG_ROWS };
static unsigned scout_signal_rows(uint8_t rows[SCOUT_SIG_ROWS]) {
    const bool video = scout_settings_kind == CYD_SIGNAL_ANALOG || scout_settings_kind == CYD_SIGNAL_DIGITAL;
    unsigned n = 0;
    if (scout_settings_kind == CYD_SIGNAL_ANALOG) rows[n++] = SCOUT_SIG_RESCAN;
    if (SCOUT_HAS_SMARTAUDIO && video) rows[n++] = SCOUT_SIG_LOG;
    rows[n++] = SCOUT_SIG_CALIBRATE;
    return n;
}
static void scout_draw_settings_page(void) {
    if (scout.page == SCOUT_BATTERY) { scout_draw_battery(); return; }
    if (scout.page == SCOUT_CLOCK) { scout_draw_clock(); return; }
    if (scout.page == SCOUT_DISPLAY) {
        static const char *const modes[] = {"Main", "All", "Off"}, *const savers[] = {"Off", "Screen", "Max"};
        char opacity[8];
        snprintf(opacity, sizeof(opacity), "%u%%", scout_opacity_percent[scout_opacity]);
        uint8_t ids[SCOUT_DISP_ROWS];
        scout_row_t rows[SCOUT_DISP_ROWS];
        const unsigned count = scout_display_rows(ids);
        for (unsigned i = 0; i < count; i++) {
            switch (ids[i]) {
            case SCOUT_DISP_ORIENTATION: rows[i] = (scout_row_t){"Orientation", cyd_landscape() ? "Landscape" : "Portrait", true}; break;
            case SCOUT_DISP_FLIP: rows[i] = (scout_row_t){"Flip 180", cyd_flipped() ? "On" : "Off", cyd_flipped()}; break;
            case SCOUT_DISP_MIRROR: rows[i] = (scout_row_t){"Mirror display", cyd_mirrored() ? "On" : "Off", cyd_mirrored()}; break;
            case SCOUT_DISP_WALLPAPER: rows[i] = (scout_row_t){"Wallpaper", modes[cyd_wallpaper_mode()], true}; break;
            case SCOUT_DISP_NEXT_IMAGE: rows[i] = (scout_row_t){"Next wallpaper image", NULL, false}; break;
            case SCOUT_DISP_OPACITY: rows[i] = (scout_row_t){"Button opacity", opacity, true}; break;
            case SCOUT_DISP_START: rows[i] = (scout_row_t){"Start page", scout_start_pages[scout.start_page].label, true}; break;
            case SCOUT_DISP_TOUCH_CAL: rows[i] = (scout_row_t){"Calibrate touch", NULL, false}; break;
            case SCOUT_DISP_SAVER: rows[i] = (scout_row_t){"Battery saver", savers[scout_saver], scout_saver != 0}; break;
            case SCOUT_DISP_TIMEOUT: rows[i] = (scout_row_t){"Screen timeout", scout_timeout_labels[scout_timeout], scout_timeout != SCOUT_TIMEOUT_OFF}; break;
            case SCOUT_DISP_WAKE_ALERT:
                rows[i] = (scout_row_t){"Wake on detection", scout_wake_on_alert ? "On" : "Off", scout_wake_on_alert};
                break;
            case SCOUT_DISP_BATTERY: rows[i] = (scout_row_t){"Battery", NULL, false}; break;
            case SCOUT_DISP_CLOCK: rows[i] = (scout_row_t){"Clock", NULL, false}; break;
            case SCOUT_DISP_USB_LOG: rows[i] = (scout_row_t){"USB serial", scout_usb_log ? "On" : "Off", scout_usb_log}; break;
            }
        }
        scout_draw_rows("Display", rows, count);
        return;
    }
    if (scout.page == SCOUT_SIGNAL_SETTINGS) {
        char calibrate[32];
        snprintf(calibrate, sizeof(calibrate), "Calibrate %s", scout_kind_names[scout_settings_kind]);
        uint8_t ids[SCOUT_SIG_ROWS];
        scout_row_t rows[SCOUT_SIG_ROWS];
        const unsigned n = scout_signal_rows(ids);
        for (unsigned i = 0; i < n; i++) {
            if (ids[i] == SCOUT_SIG_RESCAN) rows[i] = (scout_row_t){"Auto rescan", scout.auto_rescan ? "On" : "Off", scout.auto_rescan};
            else if (ids[i] == SCOUT_SIG_LOG) rows[i] = (scout_row_t){"SmartAudio log", scout_smartaudio_auto() ? "Auto" : "Manual", true};
            else rows[i] = (scout_row_t){calibrate, NULL, false};
        }
        scout_draw_rows(scout_kind_names[scout_settings_kind], rows, n);
        return;
    }
    /* The hub: 2 x 3 tiles. Signal types carry their colour bar, the rest an icon. */
    const int width = cyd_width(), height = cyd_height();
    const uint16_t bg = CYD_RGB(10,14,20), button = CYD_RGB(27,38,54), white = CYD_RGB(238,243,250);
    const bool buffered = scout_wallpaper_visible() && cyd_frame_begin();
    const scout_bg_label_t heading[] = {{SCOUT_TITLE_X,8,"Settings",white,CYD_FONT_TITLE}};
    scout_background(0,height,bg,heading,1);
    scout_back_button(button,white);
    static const char *const labels[] = {"Analog", "Digital", "Control", "Remote ID", "Display", "Calibration"};
    const int tile_w = (width - 40) / 2, tile_h = SCOUT_HUB_TILE_H(height);
    for (int i = 0; i < 6; i++) {
        const int x = 16 + (i % 2) * (tile_w + 8), y = 42 + (i / 2) * (tile_h + 6), w = tile_w;
        scout_round(x,y,w,tile_h,10,button);
        if (i < 4) cyd_fill(x + 10, y + tile_h / 2 - 11, 5, 22, scout_kind_colours[i + 1]);
        else scout_icon(i == 4 ? SCOUT_ICON_COMPOSITE : SCOUT_ICON_SETTINGS,
                        x + 10, y + tile_h / 2 - 7, CYD_RGB(64,218,190));
        cyd_label(x + 24 + (w - 24 - cyd_label_width(labels[i],CYD_FONT_UI)) / 2, y + tile_h / 2 - 8,
                  labels[i], white, button, CYD_FONT_UI);
    }
    if (buffered) cyd_frame_end(0,0);
    scout.dirty = false;
}

static void scout_settings_input(int x, int y) {
    if (x >= 8 && x < 66 && y >= 6 && y < 34) {   /* Back: sub-pages to Settings, Settings to the menu */
        scout_open_page(scout.page == SCOUT_SETTINGS ? SCOUT_MENU : SCOUT_SETTINGS);
        scout.dirty = true;
        return;
    }
    if (scout.page == SCOUT_CLOCK) {
        const int row = scout_row_hit(x, y, SCOUT_CLOCK_ROWS);
        if (row > 0) scout_clock_bump((unsigned)row, esp_timer_get_time());
        scout.dirty = true;
        return;
    }
    if (scout.page == SCOUT_BATTERY) {
        const int row = scout_row_hit(x, y, SCOUT_BATT_ROWS);
        if (row == SCOUT_BATT_SIZE) scout_battery_next_size();
        else if (row == SCOUT_BATT_RESET) {
            battery_reset_history(&scout_meter);
            scout_battery_save();
            scout_toast("History reset", CYD_RGB(64,218,190), esp_timer_get_time());
            return;
        }
        scout.dirty = true;
        return;
    }
    if (scout.page == SCOUT_DISPLAY) {
        uint8_t ids[SCOUT_DISP_ROWS];
        const unsigned count = scout_display_rows(ids);
        const int row = scout_row_hit(x, y, count);
        if (row < 0) return;
        switch (ids[row]) {
        case SCOUT_DISP_ORIENTATION: scout_apply_orientation(!cyd_landscape(), cyd_flipped()); break;
        case SCOUT_DISP_FLIP: scout_apply_orientation(cyd_landscape(), !cyd_flipped()); break;
        case SCOUT_DISP_MIRROR:
            cyd_set_mirrored(!cyd_mirrored());
            scout_redraw_page();
            break;
        case SCOUT_DISP_WALLPAPER: scout_navigation_action(SCOUT_NAV_WALLPAPER_MODE); break;
        case SCOUT_DISP_NEXT_IMAGE: scout_navigation_action(SCOUT_NAV_WALLPAPER); break;
        case SCOUT_DISP_OPACITY: scout_cycle_opacity(); break;
        case SCOUT_DISP_START: scout_navigation_action(SCOUT_NAV_START_PAGE); break;
        case SCOUT_DISP_TOUCH_CAL: scout_navigation_action(SCOUT_NAV_CALIBRATE); break;
        case SCOUT_DISP_SAVER: scout_set_saver((scout_saver + 1u) % SAVER_COUNT); break;
        case SCOUT_DISP_TIMEOUT:
            scout_timeout = (uint8_t)((scout_timeout + 1u) % SCOUT_TIMEOUT_COUNT);
            scout_alert_save("screen_timeout", scout_timeout);
            break;
        case SCOUT_DISP_WAKE_ALERT: scout_set_wake_on_alert(!scout_wake_on_alert); break;
        case SCOUT_DISP_BATTERY: scout_open_page(SCOUT_BATTERY); break;
        case SCOUT_DISP_CLOCK: scout_open_page(SCOUT_CLOCK); break;
        case SCOUT_DISP_USB_LOG: scout_toggle_usb_log(); break;
        }
        scout.dirty = true;
        return;
    }
    if (scout.page == SCOUT_SIGNAL_SETTINGS) {
        uint8_t ids[SCOUT_SIG_ROWS];
        const int row = scout_row_hit(x, y, scout_signal_rows(ids));
        if (row < 0) return;
        if (ids[row] == SCOUT_SIG_RESCAN) scout_toggle_rescan();
        else if (ids[row] == SCOUT_SIG_LOG) scout_toggle_log_mode();
        else {
            scout_open_page(SCOUT_SIGNAL_CAL);
            scout_cal_select(SCOUT_CAL_ANALOG + scout_settings_kind - CYD_SIGNAL_ANALOG);
        }
        scout.dirty = true;
        return;
    }
#if SCOUT_APOSTLE_UI && CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if (scout.page == SCOUT_SETTINGS) {
        const int row = scout_row_hit(x, y, SCOUT_WATCH_HUB_ROWS);
        if (row < 0) return;
        scout_watch_hub_open((unsigned)row);
        scout.dirty = true;
        return;
    }
#endif
    const int width = cyd_width(), tile_w = (width - 40) / 2, tile_h = SCOUT_HUB_TILE_H(cyd_height());
    if (x < 16 || x >= width - 16 || y < 42) return;
    const int col = (x - 16) / (tile_w + 8), row = (y - 42) / (tile_h + 6);
    if (row > 2 || (y - 42) % (tile_h + 6) >= tile_h) return;
    if (col > 1 || (x - 16) % (tile_w + 8) >= tile_w) return;
    const int tile = row * 2 + col;
    if (tile < 4) { scout_settings_kind = (uint8_t)(CYD_SIGNAL_ANALOG + tile); scout_open_page(SCOUT_SIGNAL_SETTINGS); }
    else if (tile == 4) scout_open_page(SCOUT_DISPLAY);
    else scout_open_page(SCOUT_SIGNAL_CAL);
    scout.dirty = true;
}

#if SCOUT_APOSTLE_UI
/* Setup pages: BOOT (T-Display) or touch focus helpers cycle/activate the highlight. */
static unsigned scout_setup_row_count(void) {
    switch (scout.page) {
    case SCOUT_DISPLAY: {
        uint8_t ids[SCOUT_DISP_ROWS];
        return scout_display_rows(ids);
    }
    case SCOUT_ALERTS:
        if (scout_alert_advanced) {
            uint8_t rows[SCOUT_ALERT_MAX_ROWS];
            return scout_alert_rows(rows);
        }
        return SCOUT_PRESET_ROWS;
    case SCOUT_SIGNAL_SETTINGS: {
        uint8_t ids[SCOUT_SIG_ROWS];
        return scout_signal_rows(ids);
    }
    case SCOUT_CLOCK: return SCOUT_CLOCK_ROWS;
    case SCOUT_BATTERY: return SCOUT_BATT_ROWS;
    case SCOUT_SIGNAL_CAL:
        return scout.cal.tool == SCOUT_CAL_MENU ? 4u : 1u;
    default: return 0;
    }
}
static void scout_setup_cycle_focus(void) {
    const unsigned n = scout_setup_row_count();
    if (!n) return;
    scout_setup_focus = (scout_setup_focus + 1u) % n;
    scout.dirty = true;
}
static void scout_setup_activate_focus(void) {
    const unsigned n = scout_setup_row_count();
    if (!n) return;
    if (scout_setup_focus >= n) scout_setup_focus = 0;
    if (scout.page == SCOUT_SIGNAL_CAL) {
        if (scout.cal.tool == SCOUT_CAL_MENU) {
            scout_cal_select(SCOUT_CAL_ANALOG + scout_setup_focus);
        } else {
            scout_cal_input(cyd_width() / 2, SCOUT_SETUP_FOOT_Y - 30);
        }
        return;
    }
    const int pitch = scout_setup_pitch(n), row_h = scout_setup_row_h(n);
    const int y = SCOUT_SETUP_ROW_Y + (int)scout_setup_focus * pitch + row_h / 2;
    const int x = cyd_width() / 2;
    if (scout.page == SCOUT_ALERTS) scout_alerts_input(x, y);
    else scout_settings_input(x, y);
}
#endif
