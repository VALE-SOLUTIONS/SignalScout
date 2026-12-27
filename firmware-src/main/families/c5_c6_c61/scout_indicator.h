/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

/* Consume each receive timestamp once. Cached tracks, redraws and page changes are not hits.
 * A delayed UI iteration must not replay old activity as though RF were arriving now. */
#define SCOUT_HIT_FRESH_US 250000LL
static inline bool scout_hit_new(int64_t *consumed, int64_t at, int64_t now) {
    if (!at || at <= *consumed || at > now) return false;
    *consumed = at;
    return now - at < SCOUT_HIT_FRESH_US;
}

/* A held video channel is not a live signal after its sync pulses stop. */
#define SCOUT_ANALOG_LIVE_US 250000LL
static inline bool scout_analog_live(int64_t last_sync, int64_t now) {
    return last_sync && now >= last_sync && now - last_sync < SCOUT_ANALOG_LIVE_US;
}

/* Relative spectral contrast in 0.01 dB. This is neither dBm nor VTX watts.
 * shortcut: uncalibrated 3..30 dB display scale; calibrate with real RF measurements.
 */
/* Geiger-style mean flash rate: 1 Hz at or below lo, 30 Hz at or above hi. */
static unsigned scout_indicator_scale(int32_t value,int32_t lo,int32_t hi) {
    if(value<=lo)return 1;
    if(value>=hi)return 30;
    return 1+(unsigned)(value-lo)*29/(unsigned)(hi-lo);
}
static unsigned scout_indicator_rate(bool active,int32_t contrast,int64_t age) {
    if(!active || age<0 || age>5000000)return 0;
    return scout_indicator_scale(contrast,300,3000);
}

/* What actually reaches the user, from the settings. Mute: no voice, clicks or alert buzz; the flash
 * and LED keep showing. Stealth: nothing seen or heard from a distance (no voice, clicks, flash or
 * LED); the vibration motor stays, so the alert is felt. */
typedef struct { bool voice, clicks, flash, led, vibrate; } scout_outputs_t;
static inline scout_outputs_t scout_outputs(scout_outputs_t settings, bool muted, bool stealth) {
    const bool loud = !muted && !stealth;
    return (scout_outputs_t){.voice = settings.voice && loud, .clicks = settings.clicks && loud,
                             .flash = settings.flash && !stealth, .led = settings.led && !stealth,
                             .vibrate = settings.vibrate && !muted};
}

/* Alert presets: one tap sets the alert settings, Advanced still reaches each one. Numbers as in
 * scout_alerts.h: vibe 0 off / 1 alerts / 2 + Geiger, repeat 0 single / 1 continuous / 2 limited,
 * volume and sensitivity 0 low / 1 medium / 2 high. */
enum { SCOUT_PRESET_NORMAL, SCOUT_PRESET_QUIET, SCOUT_PRESET_STEALTH, SCOUT_PRESET_LOUD, SCOUT_PRESETS };
#define SCOUT_PRESET_CUSTOM SCOUT_PRESETS   /* the settings match no preset */
typedef struct { bool voice, clicks, flash, led, stealth; uint8_t vibe, repeat, volume, sensitivity; } scout_alert_setup_t;
static inline scout_alert_setup_t scout_preset(unsigned preset) {
    scout_alert_setup_t s = {.voice = true, .clicks = true, .flash = true, .led = true, .vibe = 1, .volume = 1, .sensitivity = 1};
    if (preset == SCOUT_PRESET_QUIET) s.voice = s.clicks = false;
    else if (preset == SCOUT_PRESET_STEALTH) s.stealth = true;   /* Normal underneath: Stealth off brings it all back */
    else if (preset == SCOUT_PRESET_LOUD) { s.repeat = 1; s.volume = 2; s.sensitivity = 2; }
    return s;
}
static inline bool scout_setup_same(scout_alert_setup_t a, scout_alert_setup_t b) {
    return a.voice == b.voice && a.clicks == b.clicks && a.flash == b.flash && a.led == b.led && a.stealth == b.stealth &&
           a.vibe == b.vibe && a.repeat == b.repeat && a.volume == b.volume && a.sensitivity == b.sensitivity;
}
/* has: what the board can do, so a board without a speaker still shows Normal as Normal. Stealth
 * counts whatever is under it. */
static inline scout_alert_setup_t scout_setup_mask(scout_alert_setup_t s, scout_alert_setup_t has) {
    s.voice &= has.voice; s.clicks &= has.clicks; s.flash &= has.flash; s.led &= has.led;
    if (!has.vibe) s.vibe = 0;
    if (!has.voice) s.repeat = 0;
    return s;
}
static inline unsigned scout_preset_match(scout_alert_setup_t now, scout_alert_setup_t has) {
    if (now.stealth) return SCOUT_PRESET_STEALTH;
    for (unsigned p = 0; p < SCOUT_PRESETS; p++)
        if (scout_setup_same(scout_setup_mask(scout_preset(p), has), scout_setup_mask(now, has))) return p;
    return SCOUT_PRESET_CUSTOM;
}

/* Page themes: base blended toward accent by alpha/255. Colours are in the panel's byte order
 * (CYD_RGB swaps the bytes), so they are swapped back to blend. */
static inline uint16_t scout_tint(uint16_t base, uint16_t accent, unsigned alpha) {
    const unsigned a = (uint16_t)(base >> 8 | base << 8), c = (uint16_t)(accent >> 8 | accent << 8);
    const unsigned r = ((a >> 11) * (255 - alpha) + (c >> 11) * alpha) / 255;
    const unsigned g = (((a >> 5) & 63) * (255 - alpha) + ((c >> 5) & 63) * alpha) / 255;
    const unsigned b = ((a & 31) * (255 - alpha) + (c & 31) * alpha) / 255;
    const uint16_t v = (uint16_t)(r << 11 | g << 5 | b);
    return (uint16_t)(v >> 8 | v << 8);
}

/* The threat readout every page carries: kind, key and level in a few words. */
static inline void scout_threat_text(char *out, unsigned size, unsigned kind, unsigned key, unsigned level) {
    static const char *const levels[] = {"", "POSSIBLE", "LIKELY", "CLOSE", "IMMINENT"};
    const char *lv = level <= 4 ? levels[level] : "";
    if (!kind || !level) { out[0] = 0; return; }
    if (kind == 1) snprintf(out, size, "VIDEO %u  %s", key, lv);
    else if (kind == 2) snprintf(out, size, "DIGITAL %u  %s", key, lv);
    else if (kind == 3) snprintf(out, size, "%s  %s", key == 3 ? "ELRS+DJI" : key == 2 ? "DJI LINK" : "ELRS", lv);
    else snprintf(out, size, "REMOTE ID x%u  %s", key, lv);
}
