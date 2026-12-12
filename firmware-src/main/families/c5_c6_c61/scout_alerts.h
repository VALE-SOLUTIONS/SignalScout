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

static bool scout_voice_on, scout_flash_on = true, scout_audio_ok, scout_muted, scout_stealth;
static uint8_t scout_volume = 1, scout_sensitivity = 1, scout_saver;
#define SCOUT_HAS_BUZZER (cyd_buzzer_pin() >= 0)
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

/* Jamming is reported as its own kind so it never looks like a drone. */
#define SCOUT_SIGNAL_JAMMING 5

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

static void scout_load_alerts(void) {
    scout_fleet_load();
    scout_audio_ok = scout_options.speaker != PART_NONE && cyd_audio_init();
    uint8_t voice = 1, flash = 1, volume = CONFIG_CYD_C5_VOLUME_DEFAULT, sensitivity = 1, muted = 0, repeat = 0, repeat_min = 1, opacity = 0, vibe = CONFIG_CYD_C5_VIBRATION_DEFAULT, vibe_level = 2, pack = 0, simple = 0, stealth = 0;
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
        nvs_get_u8(nvs, "stealth", &stealth);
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
            *key = scout_current_channel().mhz;
            if (mode == FPV_VERIFY) return SCOUT_LEVEL_POSSIBLE;
            const bool sync = scout.scan.last_sync && now - scout.scan.last_sync < 1000000;
            if (mode != FPV_LOCK || !sync) return SCOUT_LEVEL_LIKELY;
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
        if (!scout_rf_dwelt(&dwell, rf.kind ? rf.mhz : 0, now)) return SCOUT_LEVEL_NONE;
        *key = rf.mhz;
        return scout_digital_level(&rf);
    }
    return SCOUT_LEVEL_NONE;
}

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
        if (c->elrs_hops >= 2 && now - c->elrs_at < 8000000 &&
            !scout_friendly(kind, 1, scout_control_level(c->elrs.dbfs), now)) { *key |= 1; dbfs = c->elrs.dbfs; }
        if (c->dji_matches >= 2 && now - c->dji_at < 8000000 &&
            !scout_friendly(kind, 2, scout_control_level(c->dji.dbfs), now)) { *key |= 2; if (c->dji.dbfs > dbfs) dbfs = c->dji.dbfs; }
        return scout_dji_priority(kind,*key ? scout_control_level(dbfs) : SCOUT_LEVEL_NONE,(*key & 2) != 0,now);
    }
    if (kind == CYD_SIGNAL_REMOTE_ID) {
        int best = INT32_MIN;
        for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; ++i) {
            if (!scout_rid_wanted(&scout_rid->aircraft[i], now)) continue;
            /* The key is the contact count: it only grows for an aircraft that is new, not for one
             * coming back within SCOUT_RID_GRACE_US. */
            *key = scout_rid_recall(&scout_rid_contacts, &scout_rid->aircraft[i].packet, now);
            if (scout_rid->aircraft[i].packet.rssi > best) best = scout_rid->aircraft[i].packet.rssi;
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
static void scout_redraw_page(void) { scout_menu_stale = true; scout.dirty = true; }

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
