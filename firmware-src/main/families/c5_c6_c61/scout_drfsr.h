/* SPDX-License-Identifier: GPL-3.0-or-later
 * DRF-SR multi-signal Bayesian drone classifier FFI for SignalScout.
 *
 * Fuses live observables across all four SignalScout cards (Analog Video,
 * Digital Video, Control Links / ELRS, and Remote ID / Wi-Fi OUI & SSID)
 * inside the zero-allocation #![no_std] Rust core (rust-scout/src/drfsr_fuse.rs)
 * backed by DRF-SR flash tables (rust-scout/src/drfsr_tables.rs).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "scout_digital.h"

typedef struct {
    uint32_t digital_width_khz;
    uint32_t control_bw_khz;
    uint32_t control_period_us;
    uint16_t analog_mhz;
    uint16_t digital_mhz;
    uint16_t control_mhz;
    uint16_t dji_product_type;
    uint8_t analog_active;
    uint8_t digital_active;
    uint8_t digital_timing_flags;
    uint8_t control_active;
    int8_t control_family;
    uint8_t control_elrs_sf;
    uint8_t control_dji_2g4;
    uint8_t rid_active;
    uint8_t has_mac;
    uint8_t has_cta2063;
    uint8_t ssid_len;
    uint8_t _pad[3];
    uint8_t mac[6];
    uint8_t cta2063[4];
    uint8_t ssid[32];
} scout_drfsr_scene_t;
_Static_assert(sizeof(scout_drfsr_scene_t) == 76, "matches ScoutDrfsrScene in drfsr_fuse.rs");

typedef struct {
    int16_t top_drone[3];
    int16_t top_maker;
    int16_t sibling_group;
    int16_t top_score_x10[3];
    uint8_t top_prob_pct[3];
    uint8_t maker_prob_pct;
    uint8_t cards_fused;
    uint8_t ambiguous_sibling;
    uint8_t _pad[2];
} scout_drfsr_result_t;
_Static_assert(sizeof(scout_drfsr_result_t) == 24, "matches ScoutDrfsrResult in drfsr_fuse.rs");

#if defined(SCOUT_RUST_CORE)
extern bool scout_drfsr_classify(const scout_drfsr_scene_t *scene, scout_drfsr_result_t *out);
extern const char *scout_drfsr_drone_name(int index);
extern const char *scout_drfsr_maker_name(int index);
extern const char *scout_drfsr_sibling_name(int index);
extern uint32_t scout_drfsr_protocol_count(void);
extern uint32_t scout_drfsr_drone_count(void);
#else
static inline bool scout_drfsr_classify(const scout_drfsr_scene_t *scene, scout_drfsr_result_t *out) {
    (void)scene;
    if (out) memset(out, 0, sizeof(*out));
    return false;
}
static inline const char *scout_drfsr_drone_name(int index) { (void)index; return ""; }
static inline const char *scout_drfsr_maker_name(int index) { (void)index; return ""; }
static inline const char *scout_drfsr_sibling_name(int index) { (void)index; return ""; }
static inline uint32_t scout_drfsr_protocol_count(void) { return 0; }
static inline uint32_t scout_drfsr_drone_count(void) { return 0; }
#endif

static inline void scout_drfsr_scene_init(scout_drfsr_scene_t *scene) {
    memset(scene, 0, sizeof(*scene));
    scene->control_family = -1;
}

static inline uint8_t scout_drfsr_timing_for_kind(uint8_t kind) {
    switch (kind) {
    case SCOUT_RF_O4:     return SCOUT_TIMING_O4;
    case SCOUT_RF_AVATAR: return SCOUT_TIMING_AVATAR;
    case SCOUT_RF_DJI:    return SCOUT_TIMING_DJI_15;
    default:              return 0;
    }
}

static inline void scout_drfsr_set_mac(scout_drfsr_scene_t *scene, const uint8_t mac[6]) {
    if (!scene || !mac) return;
    memcpy(scene->mac, mac, 6);
    scene->has_mac = 1;
}

static inline void scout_drfsr_set_cta2063(scout_drfsr_scene_t *scene, const char *serial) {
    if (!scene || !serial) return;
    if (strlen(serial) < 4) return;
    memcpy(scene->cta2063, serial, 4);
    scene->has_cta2063 = 1;
}

static inline void scout_drfsr_set_ssid(scout_drfsr_scene_t *scene, const char *ssid) {
    if (!scene || !ssid || !ssid[0]) return;
    size_t n = strlen(ssid);
    if (n > sizeof(scene->ssid)) n = sizeof(scene->ssid);
    memcpy(scene->ssid, ssid, n);
    scene->ssid_len = (uint8_t)n;
}

/* Primary display name (honest sibling group when RF cannot separate siblings). */
static inline const char *scout_drfsr_primary_name(const scout_drfsr_result_t *res) {
    if (!res) return "";
    if (res->ambiguous_sibling && res->sibling_group >= 0) {
        const char *sib = scout_drfsr_sibling_name(res->sibling_group);
        if (sib && sib[0]) return sib;
    }
    if (res->top_drone[0] >= 0) return scout_drfsr_drone_name(res->top_drone[0]);
    return "";
}

static inline uint8_t scout_drfsr_primary_pct(const scout_drfsr_result_t *res) {
    if (!res) return 0;
    if (res->ambiguous_sibling && res->sibling_group >= 0) return res->maker_prob_pct;
    return res->top_prob_pct[0];
}

/* Format concise sunlight-readable label, e.g. "DJI O4 FPV + ELRS 88%" or "DJI O4 Aircraft 96%". */
static inline void scout_drfsr_format_label(const scout_drfsr_result_t *res, char *out, size_t size) {
    if (!out || !size) return;
    out[0] = '\0';
    const char *name = scout_drfsr_primary_name(res);
    if (!name || !name[0]) return;
    snprintf(out, size, "%s %u%%", name, (unsigned)scout_drfsr_primary_pct(res));
}
