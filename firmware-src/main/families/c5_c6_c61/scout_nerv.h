/* SPDX-License-Identifier: GPL-3.0-or-later
 * NERV-style warning plate (Waveshare 1.69): the one place and look for every warning and popup.
 * Black plate, hazard stripes, a severity word and one plain line. Included by scout_alerts.h. */
#pragma once

enum { SCOUT_NERV_NOTICE, SCOUT_NERV_CAUTION, SCOUT_NERV_ALERT, SCOUT_NERV_WARNING, SCOUT_NERV_EMERGENCY };
typedef struct { int severity; char line[40]; uint16_t line_colour; } scout_nerv_t;

static bool scout_dark;   /* defined with the power handling in scout_alerts.h */
static struct { char text[40]; uint16_t accent; int64_t until; } scout_nerv_popup;

static uint16_t scout_nerv_accent(int severity) {
    return severity >= SCOUT_NERV_WARNING ? CYD_RGB(255,48,32) :
           severity == SCOUT_NERV_ALERT ? CYD_RGB(255,120,0) : CYD_RGB(255,184,46);
}

static bool scout_nerv_hidden(void) {
    return scout_dark || scout.page == SCOUT_BENCH || scout_full_view || scout.video_full || scout.tuner_open;
}

static int scout_nerv_y(void) {
    if (scout.page == SCOUT_MENU || scout.page == SCOUT_SCAN_PAGE)
        return SCOUT_SPEC_Y + (cyd_landscape() ? 0 : 3);   /* over the waterfall */
    return cyd_height() - 66;
}

static void scout_nerv_upper(char *out, size_t size, const char *text) {
    size_t i = 0;
    for (; text[i] && i + 1 < size; ++i)
        out[i] = text[i] == '_' ? ' ' : text[i] >= 'a' && text[i] <= 'z' ? (char)(text[i] - 32) : text[i];
    out[i] = 0;
}

/* What the plate says now: a popup first, then the live threat, then jamming. */
static bool scout_nerv_content(int64_t now, scout_nerv_t *n) {
    static int held_level;
    static int64_t held_at;
    const uint16_t cream = CYD_RGB(255,227,169);
    if (scout_nerv_popup.until && now < scout_nerv_popup.until) {
        const uint16_t c = scout_nerv_popup.accent;
        n->severity = c == CYD_RED || c == CYD_RGB(255,70,60) || c == CYD_RGB(255,96,96) ? SCOUT_NERV_EMERGENCY :
                      c == CYD_RGB(255,192,96) || c == CYD_RGB(255,120,0) ? SCOUT_NERV_CAUTION : SCOUT_NERV_NOTICE;
        scout_nerv_upper(n->line, sizeof(n->line), scout_nerv_popup.text);
        n->line_colour = cream;
        return true;
    }
    if (scout_nerv_hidden()) return false;
    const char *jamming = scout_jamming_text(now);
    if (jamming) {   /* above drone warnings, which stay until tapped and would hide it */
        n->severity = SCOUT_NERV_EMERGENCY;
        snprintf(n->line, sizeof(n->line), "%s", jamming);
        n->line_colour = cream;
        return true;
    }
    if (scout_warning.at) {
        const uint16_t kinds[] = {CYD_RGB(255,227,169), CYD_RGB(255,210,0), CYD_RGB(255,120,0),
                                         CYD_RGB(0,230,90), CYD_RGB(40,110,255)};
        const unsigned kind = scout_warning.kind <= CYD_SIGNAL_REMOTE_ID ? scout_warning.kind : 0;
        const unsigned key = scout_warning.key;
        /* Keep the highest level briefly so the word does not flap between two readings. */
        if ((int)scout_warning.level >= held_level || now - held_at > 1500000) {
            held_level = scout_warning.level;
            held_at = now;
        }
        n->severity = held_level < SCOUT_NERV_CAUTION ? SCOUT_NERV_CAUTION :
                      held_level > SCOUT_NERV_EMERGENCY ? SCOUT_NERV_EMERGENCY : held_level;
        n->line_colour = kinds[kind];
        /* A drone-model guess says nothing true about an analog video carrier: keep type and frequency. */
        if (scout_warning.model && kind != CYD_SIGNAL_ANALOG) scout_nerv_upper(n->line, sizeof(n->line), scout_warning.label);
        else if (kind == CYD_SIGNAL_ANALOG) snprintf(n->line, sizeof(n->line), "ANALOG VIDEO %u MHz", key % 10000u);
        else if (kind == CYD_SIGNAL_DIGITAL) snprintf(n->line, sizeof(n->line), "DIGITAL VIDEO %u MHz", key % 10000u);
        else if (kind == CYD_SIGNAL_CONTROL)
            snprintf(n->line, sizeof(n->line), "%s", key == 3 ? "ELRS + DJI LINK" : key == 2 ? "DJI CONTROL LINK" : "ELRS CONTROL LINK");
        else snprintf(n->line, sizeof(n->line), "REMOTE ID x%u", key % 1000u);
        return true;
    }
    return false;
}

static bool scout_nerv_active(int64_t now) {
    scout_nerv_t n;
    return scout_nerv_content(now, &n);
}

/* Composed row by row so a repaint never blinks. progress < 0: no bar. */
static void scout_nerv_plate(int y, const scout_nerv_t *n, int progress, unsigned phase) {
    static const char *const words[] = {"NOTICE", "CAUTION", "ALERT", "WARNING", "EMERGENCY"};
    const int x = SCOUT_NERV_X, w = cyd_width() - 2 * x, h = SCOUT_NERV_H + (progress >= 0 ? 10 : 0);
    const uint16_t accent = scout_nerv_accent(n->severity), black = CYD_RGB(8,6,4);
    const char *word = words[n->severity];
    const int word_w = cyd_label_width(word, CYD_FONT_UI), line_w = cyd_label_width(n->line, CYD_FONT_SMALL);
    const int text_w = line_w > word_w ? line_w : word_w;
    int cap = n->severity == SCOUT_NERV_NOTICE ? 8 : 20;   /* stripe block at each end */
    if (cap > (w - text_w - 6) / 2) cap = (w - text_w - 6) / 2 > 0 ? (w - text_w - 6) / 2 : 0;
    uint16_t *row = cyd_band();
    for (int r = 0; r < h; r++) {
        const bool edge = r == 0 || r == h - 1;
        for (int i = 0; i < w; i++) {
            const bool block = i < cap || i >= w - cap;
            row[i] = edge || (cap && (i == cap || i == w - cap - 1)) ? accent :
                     block && ((unsigned)(i + r + (int)phase * 5) / 5u & 1u) ? accent : black;
            if (progress >= 0 && r >= SCOUT_NERV_H && r < h - 3 && i >= cap + 6 && i < w - cap - 6)
                row[i] = i - cap - 6 < (w - 2 * cap - 12) * progress / 1000 ? accent : CYD_RGB(60,30,20);
        }
        cyd_label_overlay_row(row, x, y + r, w, x + (w - word_w) / 2, y + 1, word, accent, CYD_FONT_UI);
        cyd_label_overlay_row(row, x, y + r, w, x + (w - line_w) / 2, y + 18, n->line, n->line_colour, CYD_FONT_SMALL);
        cyd_blit(x, y + r, w, 1, row);
    }
}

/* Warning and emergency stripes march at 2 Hz. */
static unsigned scout_nerv_phase(int64_t now, int severity) {
    return severity >= SCOUT_NERV_WARNING ? (unsigned)(now / 1000000) & 1u : 0;
}

/* A warning on the main screen flashes: half a second over the waterfall, half a second off. */
static bool scout_nerv_flash_off(int64_t now) {
    if (scout_nerv_popup.until && now < scout_nerv_popup.until) return false;
    return (scout.page == SCOUT_MENU || scout.page == SCOUT_SCAN_PAGE) && ((now / 500000) & 1);
}

static bool scout_nerv_showing(int64_t now) {
    return scout_nerv_active(now) && !scout_nerv_flash_off(now);
}

static void scout_nerv_paint(int64_t now) {
    scout_nerv_t n;
    if (!scout_dark && !scout_nerv_flash_off(now) && scout_nerv_content(now, &n))
        scout_nerv_plate(scout_nerv_y(), &n, -1, scout_nerv_phase(now, n.severity));
}
