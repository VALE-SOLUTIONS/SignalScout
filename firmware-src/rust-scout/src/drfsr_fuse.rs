// SPDX-License-Identifier: GPL-3.0-or-later
//! Zero-allocation `#![no_std]` multi-signal Bayesian drone classifier for SignalScout,
//! backed by DRF-SR (`drfsr_tables.rs`).
//!
//! Fuses live observables from all four SignalScout scanner cards (Analog Video, Digital Video,
//! Control Links / ELRS, and Remote ID / Wi-Fi OUI & SSID) into calibrated drone, manufacturer,
//! and sibling-group probabilities using fixed-point integer log-odds (x100).

use crate::drfsr_tables::{
    BAND_1G3, BAND_2G4, BAND_433, BAND_5G2, BAND_5G8, BAND_868, BAND_915, DRONES, DrfsrDrone,
    DrfsrDroneLink, DrfsrProtocol, MAKERS, OUI_ENTRIES, PRESENCE_OPTIONAL, PRESENCE_PRIMARY,
    PRESENCE_SECONDARY, PROTOCOLS, ROLE_COMBO, ROLE_CONTROL, ROLE_ID, ROLE_TELEMETRY, ROLE_VIDEO,
    SIBLINGS, SSID_HINTS, TIMING_ANALOG_SYNC, TIMING_AVATAR_11K, TIMING_DJI_15K, TIMING_LORA_CSS,
    TIMING_O4_30K, TIMING_WIFI_156K, TIMING_WIFI_312K,
};

#[repr(C)]
#[derive(Clone, Copy)]
pub struct ScoutDrfsrScene {
    pub digital_width_khz: u32,
    pub control_bw_khz: u32,
    pub control_period_us: u32,
    pub analog_mhz: u16,
    pub digital_mhz: u16,
    pub control_mhz: u16,
    pub dji_product_type: u16,
    pub analog_active: u8,
    pub digital_active: u8,
    pub digital_timing_flags: u8,
    pub control_active: u8,
    pub control_family: i8,
    pub control_elrs_sf: u8,
    pub control_dji_2g4: u8,
    pub rid_active: u8,
    pub has_mac: u8,
    pub has_cta2063: u8,
    pub ssid_len: u8,
    pub _pad: [u8; 3],
    pub mac: [u8; 6],
    pub cta2063: [u8; 4],
    pub ssid: [u8; 32],
}

impl Default for ScoutDrfsrScene {
    fn default() -> Self {
        Self {
            digital_width_khz: 0,
            control_bw_khz: 0,
            control_period_us: 0,
            analog_mhz: 0,
            digital_mhz: 0,
            control_mhz: 0,
            dji_product_type: 0,
            analog_active: 0,
            digital_active: 0,
            digital_timing_flags: 0,
            control_active: 0,
            control_family: -1,
            control_elrs_sf: 0,
            control_dji_2g4: 0,
            rid_active: 0,
            has_mac: 0,
            has_cta2063: 0,
            ssid_len: 0,
            _pad: [0; 3],
            mac: [0; 6],
            cta2063: [0; 4],
            ssid: [0; 32],
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct ScoutDrfsrResult {
    pub top_drone: [i16; 3],
    pub top_maker: i16,
    pub sibling_group: i16,
    pub top_score_x10: [i16; 3],
    pub top_prob_pct: [u8; 3],
    pub maker_prob_pct: u8,
    pub cards_fused: u8,
    pub ambiguous_sibling: u8,
    pub _pad: [u8; 2],
}

impl Default for ScoutDrfsrResult {
    fn default() -> Self {
        Self {
            top_drone: [-1, -1, -1],
            top_maker: -1,
            sibling_group: -1,
            top_score_x10: [0, 0, 0],
            top_prob_pct: [0, 0, 0],
            maker_prob_pct: 0,
            cards_fused: 0,
            ambiguous_sibling: 0,
            _pad: [0; 2],
        }
    }
}

const _: () = assert!(core::mem::size_of::<ScoutDrfsrScene>() == 76);
const _: () = assert!(core::mem::size_of::<ScoutDrfsrResult>() == 24);

fn mhz_to_band_bit(mhz: u16) -> u8 {
    match mhz {
        430..=440 => BAND_433,
        860..=875 => BAND_868,
        900..=930 => BAND_915,
        1050..=1400 => BAND_1G3,
        2390..=2495 => BAND_2G4,
        5140..=5350 => BAND_5G2,
        5351..=5960 => BAND_5G8,
        _ => 0,
    }
}

/// Fast `#![no_std]` piecewise exp(-x / 220) approximation for x >= 0 (scaled by 1024).
/// Corresponds to softmax temperature T = 2.20 on x100 fixed-point log-odds.
fn exp_neg_scaled(diff_x100: i32) -> u32 {
    if diff_x100 <= 0 {
        return 1024;
    }
    if diff_x100 >= 1800 {
        return 0;
    }
    // Split diff / 220 into integer steps of ln(2) ~= 152.5 in x100 units:
    // 2^(-(diff / 152.5)) with linear interpolation between powers of two.
    let q = diff_x100 / 152;
    let rem = (diff_x100 % 152) as u32;
    if q >= 11 {
        return 0;
    }
    let hi = 1024u32 >> (q as u32);
    let lo = hi >> 1;
    // Linear interp between hi and lo over 152 steps
    hi - ((hi - lo) * rem) / 152
}

fn score_analog_against_proto(mhz: u16, p: &DrfsrProtocol) -> i32 {
    let mut pos = 0i32;
    let mut neg = 0i32;
    let band = if mhz != 0 { mhz_to_band_bit(mhz) } else { BAND_5G8 };
    if p.band_mask & band != 0 {
        pos += 220;
    } else {
        neg -= 850;
    }
    if p.timing_mask & TIMING_ANALOG_SYNC != 0 {
        pos += 780;
    } else {
        neg -= 850;
    }
    if p.role_mask & ROLE_VIDEO != 0 {
        pos += 100;
    } else {
        neg -= 300;
    }
    (pos * i32::from(p.evidence_wt)) / 100 + neg
}

fn score_digital_against_proto(
    mhz: u16,
    width_khz: u32,
    timing_flags: u8,
    p: &DrfsrProtocol,
) -> i32 {
    let mut pos = 0i32;
    let mut neg = 0i32;
    let band = if mhz != 0 { mhz_to_band_bit(mhz) } else { BAND_5G8 };

    if p.band_mask & band != 0 {
        pos += 220;
        if band == BAND_5G2 || band == BAND_915 {
            pos += 90;
        }
    } else {
        neg -= 850;
    }

    if p.role_mask & (ROLE_VIDEO | ROLE_COMBO) != 0 {
        pos += 100;
    } else {
        neg -= 350;
    }

    // Analog protocols cannot match a wideband digital OFDM detection
    if p.timing_mask & TIMING_ANALOG_SYNC != 0 {
        neg -= 700;
    }

    // Bandwidth check
    if width_khz > 0 && p.max_bw_khz > 0 {
        let lo = (p.min_bw_khz * 70) / 100;
        let hi = (p.max_bw_khz * 125) / 100;
        if width_khz >= lo && width_khz <= hi {
            pos += 250;
            // Rare ultra-wide 60 MHz O4 mode bonus
            if width_khz >= 48_000 && p.max_bw_khz >= 55_000 {
                pos += 220;
            } else if width_khz >= 32_000 && p.max_bw_khz >= 38_000 {
                pos += 110;
            }
        } else if width_khz > hi {
            neg -= 520;
        } else {
            neg -= 280;
        }
    }

    // OFDM timing / cyclic-prefix lag discriminators (O4 30 kHz, Avatar 10.94 kHz, DJI 15 kHz, Wi-Fi)
    if timing_flags != 0 {
        let overlap = timing_flags & p.timing_mask;
        if overlap != 0 {
            pos += 550;
            if overlap & TIMING_O4_30K != 0 {
                pos += 100;
            }
            if overlap & TIMING_AVATAR_11K != 0 {
                pos += 150;
            }
        } else if p.timing_mask & (TIMING_O4_30K | TIMING_AVATAR_11K | TIMING_DJI_15K | TIMING_WIFI_312K | TIMING_WIFI_156K) != 0 {
            neg -= 600;
        } else {
            neg -= 250;
        }
    }

    (pos * i32::from(p.evidence_wt)) / 100 + neg
}

fn score_control_against_proto(scene: &ScoutDrfsrScene, p: &DrfsrProtocol) -> i32 {
    let mut pos = 0i32;
    let mut neg = 0i32;

    let band = if scene.control_mhz != 0 {
        mhz_to_band_bit(scene.control_mhz)
    } else {
        BAND_2G4
    };
    if p.band_mask & band != 0 {
        pos += 220;
        if band == BAND_915 || band == BAND_868 || band == BAND_433 {
            pos += 100;
        }
    } else {
        neg -= 850;
    }

    if p.role_mask & (ROLE_CONTROL | ROLE_COMBO | ROLE_TELEMETRY) != 0 {
        pos += 100;
    } else {
        neg -= 400;
    }

    // ELRS LoRa CSS chirp lock (scout_elrs_chirps SF5-SF8)
    if scene.control_elrs_sf >= 5 && scene.control_elrs_sf <= 8 {
        if p.timing_mask & TIMING_LORA_CSS != 0 {
            pos += 650;
        } else {
            neg -= 750;
        }
    }

    // DJI 2.4 GHz OcuSync uplink/downlink detection (and OFDM timing: 15 kHz O2/O3 vs 30 kHz O4)
    if scene.control_dji_2g4 != 0 {
        if p.control_family == 2 {
            pos += 520;
        } else {
            neg -= 300;
        }
        if scene.digital_timing_flags != 0 {
            if scene.digital_timing_flags & p.timing_mask != 0 {
                pos += 450;
            } else if p.timing_mask & (TIMING_O4_30K | TIMING_DJI_15K | TIMING_AVATAR_11K) != 0 {
                neg -= 550;
            }
        }
    }

    // Control-link timing family match from bursts.rs / link_profiles.rs
    if scene.control_family >= 0 {
        if p.control_family == scene.control_family {
            pos += 580;
        } else if p.control_family >= 0 {
            neg -= 320;
        }
    }

    // Exact frame period match (within 4% exact, 12% partial)
    if scene.control_period_us > 0 {
        let mut best_rel = 1000u32;
        let mut has_any = false;
        for &ref_p in &p.exact_periods_us {
            if ref_p == 0 {
                continue;
            }
            has_any = true;
            let diff = scene.control_period_us.abs_diff(ref_p);
            let rel = (diff * 1000) / ref_p.max(1);
            if rel < best_rel {
                best_rel = rel;
            }
        }
        if has_any {
            if best_rel <= 40 {
                pos += 380;
            } else if best_rel <= 120 {
                pos += 100;
            } else {
                neg -= 220;
            }
        }
    }

    // Bandwidth check
    if scene.control_bw_khz > 0 && p.max_bw_khz > 0 {
        let lo = (p.min_bw_khz * 60) / 100;
        let hi = (p.max_bw_khz * 140) / 100;
        if scene.control_bw_khz >= lo && scene.control_bw_khz <= hi {
            pos += 220;
        } else {
            neg -= 300;
        }
    }

    (pos * i32::from(p.evidence_wt)) / 100 + neg
}

fn score_link_override(band: u8, bw_khz: u32, link: &DrfsrDroneLink, base: i32) -> i32 {
    let mut s = base;
    if link.tx_band_mask != 0 || link.rx_only_band_mask != 0 {
        if band != 0 && (link.tx_band_mask & band) != 0 {
            s += 80;
        } else if band != 0 && (link.rx_only_band_mask & band) != 0 {
            s -= 800;
        } else if band != 0 && link.tx_band_mask != 0 {
            s -= 750;
        }
    }
    if bw_khz > 0 && link.max_bw_khz > 0 {
        if bw_khz <= (link.max_bw_khz * 120) / 100 {
            s += 80;
            if bw_khz >= 48_000 && link.max_bw_khz >= 55_000 {
                s += 150;
            }
        } else {
            s -= 500;
        }
    }
    match link.presence {
        PRESENCE_PRIMARY => s += 90,
        PRESENCE_SECONDARY => {}
        PRESENCE_OPTIONAL => s -= 140,
        _ => {}
    }
    s
}

fn lookup_oui_maker(mac: &[u8; 6]) -> Option<u8> {
    if mac[0] & 0x02 != 0 {
        return None;
    }
    let hex_chars = b"0123456789ABCDEF";
    let mut digits = [0u8; 12];
    for i in 0..6 {
        digits[i * 2] = hex_chars[usize::from(mac[i] >> 4)];
        digits[i * 2 + 1] = hex_chars[usize::from(mac[i] & 0x0f)];
    }
    for entry in &OUI_ENTRIES {
        let len = entry.hex_prefix.len();
        if len <= 12 && &digits[..len] == entry.hex_prefix {
            return Some(entry.maker_idx);
        }
    }
    None
}

fn starts_ignore_case(haystack: &[u8], prefix: &[u8]) -> bool {
    if haystack.len() < prefix.len() {
        return false;
    }
    haystack[..prefix.len()].eq_ignore_ascii_case(prefix)
}

fn match_ssid_hint(ssid: &[u8]) -> Option<(i16, u8)> {
    if ssid.is_empty() {
        return None;
    }
    for hint in &SSID_HINTS {
        if starts_ignore_case(ssid, hint.prefix) {
            return Some((hint.drone_idx, hint.maker_idx));
        }
    }
    None
}

fn best_link_for_card(
    drone: &DrfsrDrone,
    proto_scores: &[i32; PROTOCOLS.len()],
    band: u8,
    bw_khz: u32,
) -> (i32, bool) {
    let mut best = i32::MIN;
    let mut is_primary = false;
    for link in &drone.links {
        if link.proto_idx < 0 || (link.proto_idx as usize) >= PROTOCOLS.len() {
            continue;
        }
        let s = score_link_override(band, bw_khz, link, proto_scores[link.proto_idx as usize]);
        if s > best {
            best = s;
            is_primary = link.presence == PRESENCE_PRIMARY;
        }
    }
    (best, is_primary)
}

/// Core `#![no_std]` multi-signal Bayesian drone classifier.
pub fn classify(scene: &ScoutDrfsrScene) -> Option<ScoutDrfsrResult> {
    let has_analog = scene.analog_active != 0;
    let has_digital = scene.digital_active != 0;
    let has_control = scene.control_active != 0
        || scene.control_elrs_sf >= 5
        || scene.control_family >= 0
        || scene.control_dji_2g4 != 0
        || scene.control_period_us > 0;
    let has_rid = scene.rid_active != 0
        || scene.has_mac != 0
        || scene.has_cta2063 != 0
        || scene.dji_product_type != 0
        || scene.ssid_len > 0;

    let cards_fused = u8::from(has_analog)
        + u8::from(has_digital)
        + u8::from(has_control)
        + u8::from(has_rid);
    if cards_fused == 0 {
        return None;
    }

    // Pre-score all protocols per active RF card
    let mut analog_scores = [0i32; PROTOCOLS.len()];
    let mut digital_scores = [0i32; PROTOCOLS.len()];
    let mut control_scores = [0i32; PROTOCOLS.len()];

    if has_analog {
        for (i, p) in PROTOCOLS.iter().enumerate() {
            analog_scores[i] = score_analog_against_proto(scene.analog_mhz, p);
        }
    }
    if has_digital {
        for (i, p) in PROTOCOLS.iter().enumerate() {
            digital_scores[i] = score_digital_against_proto(
                scene.digital_mhz,
                scene.digital_width_khz,
                scene.digital_timing_flags,
                p,
            );
        }
    }
    if has_control {
        for (i, p) in PROTOCOLS.iter().enumerate() {
            control_scores[i] = score_control_against_proto(scene, p);
        }
    }

    let oui_maker = if scene.has_mac != 0 {
        lookup_oui_maker(&scene.mac)
    } else {
        None
    };
    let ssid_len = usize::from(scene.ssid_len).min(scene.ssid.len());
    let ssid_hint = match_ssid_hint(&scene.ssid[..ssid_len]);

    let analog_band = if scene.analog_mhz != 0 {
        mhz_to_band_bit(scene.analog_mhz)
    } else {
        BAND_5G8
    };
    let digital_band = if scene.digital_mhz != 0 {
        mhz_to_band_bit(scene.digital_mhz)
    } else {
        BAND_5G8
    };
    let control_band = if scene.control_mhz != 0 {
        mhz_to_band_bit(scene.control_mhz)
    } else {
        BAND_2G4
    };

    let rf_cards = u8::from(has_analog) + u8::from(has_digital) + u8::from(has_control);

    // Score every commercial/FPV drone profile
    let mut drone_scores = [0i32; DRONES.len()];
    let mut max_score = i32::MIN;

    for (idx, drone) in DRONES.iter().enumerate() {
        let mut total = 0i32;
        let mut matched_cards = 0u8;
        let mut matched_primary = 0u8;

        if has_analog {
            let (s, prim) = best_link_for_card(drone, &analog_scores, analog_band, 18_000);
            if s > 0 {
                total += s;
                matched_cards += 1;
                if prim {
                    matched_primary += 1;
                }
            } else {
                total += s.clamp(-600, -350);
            }
        }
        if has_digital {
            let (s, prim) = best_link_for_card(
                drone,
                &digital_scores,
                digital_band,
                scene.digital_width_khz,
            );
            if s > 0 {
                total += s;
                matched_cards += 1;
                if prim {
                    matched_primary += 1;
                }
            } else {
                total += s.clamp(-600, -350);
            }
        }
        if has_control {
            let (s, prim) = best_link_for_card(
                drone,
                &control_scores,
                control_band,
                scene.control_bw_khz,
            );
            if s > 0 {
                total += s;
                matched_cards += 1;
                if prim {
                    matched_primary += 1;
                }
            } else {
                total += s.clamp(-600, -350);
            }
        }

        // Cross-link fusion synergy when multiple active RF cards agree on one platform
        if matched_cards >= 2 {
            total += 250 * i32::from(matched_cards - 1);
        }

        // Penalize candidates that only matched optional/secondary links (primary link missing)
        if drone.primary_count > 0 && matched_primary == 0 && matched_cards > 0 {
            total -= 250;
        }
        if rf_cards == 1 && drone.primary_count >= 2 {
            total -= 60;
        }

        // Identifier fusion (CTA-2063 manufacturer code, DJI product_type, OUI, SSID)
        if scene.dji_product_type != 0 {
            if drone.dji_product_type == scene.dji_product_type {
                total += 1400;
            } else if drone.dji_product_type != 0 {
                total -= 1000;
            }
        }
        if scene.has_cta2063 != 0 && scene.cta2063[0] != 0 {
            if drone.cta2063[0] != 0 {
                if drone.cta2063.eq_ignore_ascii_case(&scene.cta2063) {
                    total += 750;
                } else {
                    total -= 900;
                }
            } else {
                total -= 300;
            }
        }
        if let Some(m_idx) = oui_maker {
            if drone.maker_idx == m_idx {
                total += 700;
            } else {
                total -= 250;
            }
        }
        if let Some((hint_drone, hint_maker)) = ssid_hint {
            if hint_drone == idx as i16 {
                total += 950;
            } else if drone.maker_idx == hint_maker {
                total += 350;
            } else {
                total -= 200;
            }
        }

        // Mild Remote ID presence bonus for Remote-ID-capable aircraft when RID is active
        if scene.rid_active != 0 && scene.has_cta2063 == 0 && oui_maker.is_none() && ssid_hint.is_none() {
            let has_rid_link = drone.links.iter().any(|l| {
                l.proto_idx >= 0 && (PROTOCOLS[l.proto_idx as usize].role_mask & ROLE_ID) != 0
            });
            if has_rid_link {
                total += 60;
            }
        }

        drone_scores[idx] = total;
        if total > max_score {
            max_score = total;
        }
    }

    // Softmax weights & top-3 selection (zero heap)
    let mut weights = [0u32; DRONES.len()];
    let mut weight_sum = 0u32;
    let mut maker_weights = [0u32; MAKERS.len()];

    for (i, &sc) in drone_scores.iter().enumerate() {
        let w = exp_neg_scaled(max_score - sc);
        weights[i] = w;
        weight_sum = weight_sum.saturating_add(w);
        maker_weights[usize::from(DRONES[i].maker_idx)] =
            maker_weights[usize::from(DRONES[i].maker_idx)].saturating_add(w);
    }
    let denom = weight_sum.max(1);

    let mut top = [-1i16; 3];
    for slot in 0..3 {
        let mut best_i: i16 = -1;
        let mut best_s = i32::MIN;
        for (i, &sc) in drone_scores.iter().enumerate() {
            let i16_idx = i as i16;
            if top[0] == i16_idx || top[1] == i16_idx || top[2] == i16_idx {
                continue;
            }
            if sc > best_s {
                best_s = sc;
                best_i = i16_idx;
            }
        }
        top[slot] = best_i;
    }

    let mut out = ScoutDrfsrResult {
        top_drone: top,
        cards_fused,
        ..ScoutDrfsrResult::default()
    };

    for slot in 0..3 {
        let idx = top[slot];
        if idx >= 0 {
            let u = idx as usize;
            let pct = ((weights[u] * 100 + denom / 2) / denom).min(100) as u8;
            out.top_prob_pct[slot] = pct;
            out.top_score_x10[slot] = (drone_scores[u] / 10).clamp(i16::MIN as i32, i16::MAX as i32) as i16;
        }
    }

    // Best manufacturer roll-up
    let mut best_m = 0usize;
    for (m, &w) in maker_weights.iter().enumerate() {
        if w > maker_weights[best_m] {
            best_m = m;
        }
    }
    out.top_maker = best_m as i16;
    out.maker_prob_pct = ((maker_weights[best_m] * 100 + denom / 2) / denom).min(100) as u8;

    // Sibling-group ambiguity detection (honest reporting when RF cannot separate siblings)
    if top[0] >= 0 && top[1] >= 0 {
        let g0 = DRONES[top[0] as usize].sibling_idx;
        let g1 = DRONES[top[1] as usize].sibling_idx;
        if g0 >= 0 && g0 == g1 && out.top_prob_pct[0].abs_diff(out.top_prob_pct[1]) <= 15 {
            out.sibling_group = i16::from(g0);
            out.ambiguous_sibling = 1;
        }
    }

    Some(out)
}

#[no_mangle]
pub unsafe extern "C" fn scout_drfsr_classify(
    scene: *const ScoutDrfsrScene,
    out: *mut ScoutDrfsrResult,
) -> bool {
    let (Some(scene), Some(out)) = (scene.as_ref(), out.as_mut()) else {
        return false;
    };
    match classify(scene) {
        Some(res) => {
            *out = res;
            true
        }
        None => {
            *out = ScoutDrfsrResult::default();
            false
        }
    }
}

#[no_mangle]
pub extern "C" fn scout_drfsr_drone_name(index: i32) -> *const u8 {
    DRONES
        .get(usize::try_from(index).unwrap_or(usize::MAX))
        .map_or(b"\0".as_ptr(), |d| d.name.as_ptr())
}

#[no_mangle]
pub extern "C" fn scout_drfsr_maker_name(index: i32) -> *const u8 {
    MAKERS
        .get(usize::try_from(index).unwrap_or(usize::MAX))
        .map_or(b"\0".as_ptr(), |m| m.as_ptr())
}

#[no_mangle]
pub extern "C" fn scout_drfsr_sibling_name(index: i32) -> *const u8 {
    SIBLINGS
        .get(usize::try_from(index).unwrap_or(usize::MAX))
        .map_or(b"\0".as_ptr(), |s| s.as_ptr())
}

#[no_mangle]
pub extern "C" fn scout_drfsr_protocol_count() -> u32 {
    PROTOCOLS.len() as u32
}

#[no_mangle]
pub extern "C" fn scout_drfsr_drone_count() -> u32 {
    DRONES.len() as u32
}
