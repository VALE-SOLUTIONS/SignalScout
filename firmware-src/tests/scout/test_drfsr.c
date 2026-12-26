/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host gate test for DRF-SR multi-signal Bayesian fusion in rust-scout
 * (drfsr_tables.rs + drfsr_fuse.rs + scout_drfsr.h + scout_drone_names.h).
 *
 * Replays real RFUAV digital (.cs8) and control-link (.lt) captures through
 * SignalScout's existing Rust detectors (scout_rf_timing, scout_bursts_*)
 * and fuses them across cards with scout_drfsr_classify.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../main/families/c5_c6_c61/scout_digital.h"
#include "../../main/families/c5_c6_c61/scout_link_timing.h"
#include "../../main/families/c5_c6_c61/scout_drfsr.h"
#include "../../main/families/c5_c6_c61/scout_drone_names.h"

#define NFFT SCOUT_LINK_NFFT
static uint32_t iq_samples[16380];
static uint64_t burst_state[16384];
static uint8_t fft_line[NFFT];
static uint32_t rng = 1u;

static double uniform(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (rng + 0.5) / 4294967296.0;
}

static uint8_t noise_bin(uint8_t floor) {
    const double v = floor + 10.8 + 20.0 * log10(-log(uniform()));
    return v < 0 ? 0 : v > 255 ? 255 : (uint8_t)lround(v);
}

static uint32_t replay_digital_cs8(const char *name) {
    char path[128];
    snprintf(path, sizeof(path), "test/captures/digital/%s.cs8", name);
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "missing %s\n", path); assert(0); }
    int8_t iq[2 * 16380];
    assert(fread(iq, sizeof(iq), 1, f) == 1);
    fclose(f);
    for (unsigned i = 0; i < 16380; i++)
        iq_samples[i] = ((uint32_t)(iq[2 * i] * 4) & 0x3ffu) | (((uint32_t)(iq[2 * i + 1] * 4) & 0x3ffu) << 10);
    return scout_rf_timing(iq_samples, 16380, SCOUT_TIMING_O4 | SCOUT_TIMING_AVATAR | SCOUT_TIMING_DJI_15, NULL);
}

static bool replay_control_lt(const char *name, scout_link_timing_t *out) {
    char path[128];
    snprintf(path, sizeof(path), "test/captures/control/%s.lt", name);
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "missing %s\n", path); return false; }
    char magic[4]; uint32_t lines, records; uint16_t nfft, zero; uint8_t floor[NFFT];
    assert(fread(magic, 4, 1, f) == 1 && !memcmp(magic, "SSLT", 4));
    assert(fread(&lines, 4, 1, f) == 1 && fread(&nfft, 2, 1, f) == 1 &&
           fread(&zero, 2, 1, f) == 1 && fread(&records, 4, 1, f) == 1);
    assert(nfft == NFFT && fread(floor, NFFT, 1, f) == 1);
    assert(scout_bursts_size() <= sizeof(burst_state));
    assert(scout_bursts_init(burst_state, NFFT, SCOUT_LINK_BIN_HZ, SCOUT_LINK_LINE_US));
    rng = 1u;
    uint32_t at = 0; uint8_t bin = 0, value = 0; unsigned left = records;
    bool have = left && fread(&at, 4, 1, f) == 1 && fread(&bin, 1, 1, f) == 1 && fread(&value, 1, 1, f) == 1;
    for (uint32_t i = 0; i < lines; i++) {
        for (unsigned b = 0; b < NFFT; b++) {
            const uint8_t n = noise_bin(floor[b]);
            fft_line[b] = n >= floor[b] + 26 ? floor[b] + 25 : n;
        }
        while (have && at == i) {
            fft_line[bin] = value;
            have = --left && fread(&at, 4, 1, f) == 1 && fread(&bin, 1, 1, f) == 1 && fread(&value, 1, 1, f) == 1;
        }
        scout_bursts_line(burst_state, fft_line, i * SCOUT_LINK_STEP / 10u);
    }
    fclose(f);
    return scout_bursts_result(burst_state, out);
}

static void apply_control(scout_drfsr_scene_t *s, const scout_link_timing_t *lt) {
    s->control_active = 1;
    s->control_mhz = 2440;
    s->control_family = lt->family;
    s->control_period_us = lt->period_us;
    s->control_bw_khz = lt->bw_khz;
}

static void check_contains(const char *label, const char *got, const char *needle) {
    if (!got || !strstr(got, needle)) {
        fprintf(stderr, "FAIL %s: got '%s', expected substring '%s'\n", label, got ? got : "(null)", needle);
        assert(0);
    }
}

static void test_tables_and_names(void) {
    assert(scout_drfsr_protocol_count() >= 40);
    assert(scout_drfsr_drone_count() >= 65);

    scout_drfsr_scene_t empty;
    scout_drfsr_scene_init(&empty);
    scout_drfsr_result_t res;
    assert(!scout_drfsr_classify(&empty, &res));
    assert(res.cards_fused == 0);

    /* Updated DRF-SR OUI + SSID table in scout_drone_names.h */
    const uint8_t dji_mac[6] = {0x60, 0x60, 0x1f, 0x11, 0x22, 0x33};
    const uint8_t skydio_mac[6] = {0x38, 0x1d, 0x14, 0xaa, 0xbb, 0xcc};
    const uint8_t hover_mac[6] = {0x84, 0x83, 0x19, 0x01, 0x02, 0x03};
    const uint8_t random_mac[6] = {0x62, 0x60, 0x1f, 0x11, 0x22, 0x33}; /* locally administered bit 0x02 */
    assert(scout_oui_is_drone(dji_mac));
    assert(scout_oui_is_drone(skydio_mac));
    assert(scout_oui_is_drone(hover_mac));
    assert(!scout_oui_is_drone(random_mac));
    assert(scout_ssid_is_drone("ANAFI-Ai-1234"));
    assert(scout_ssid_is_drone("Spark-A1B2"));
    assert(!scout_ssid_is_drone("SparkleHomeWiFi"));
    assert(!scout_ssid_is_drone("FPV_Camera"));
}

static void test_real_digital_captures(void) {
    /* 1) Real DJI O4 60 MHz capture (Avata 2) */
    uint32_t timing = replay_digital_cs8("o4_avata2_bw60");
    assert(timing == SCOUT_TIMING_O4);
    scout_drfsr_scene_t s;
    scout_drfsr_result_t r;
    scout_drfsr_scene_init(&s);
    s.digital_active = 1;
    s.digital_mhz = 5765;
    s.digital_width_khz = 60000;
    s.digital_timing_flags = (uint8_t)timing;
    assert(scout_drfsr_classify(&s, &r));
    assert(r.cards_fused == 1);
    check_contains("o4_60mhz_maker", scout_drfsr_maker_name(r.top_maker), "DJI");
    assert(r.maker_prob_pct >= 80);
    const char *o4_name = scout_drfsr_primary_name(&r);
    assert(strstr(o4_name, "Avata 2") || strstr(o4_name, "O4"));

    /* 2) Real DJI O3 10 MHz capture + 2.4 GHz DJI control + CTA-2063 1581F serial */
    uint32_t o3_timing = replay_digital_cs8("o3_mini3_bw10");
    assert(o3_timing == SCOUT_TIMING_DJI_15);
    scout_drfsr_scene_init(&s);
    s.digital_active = 1;
    s.digital_mhz = 5785;
    s.digital_width_khz = 10000;
    s.digital_timing_flags = (uint8_t)o3_timing;
    s.control_active = 1;
    s.control_mhz = 2440;
    s.control_dji_2g4 = 1;
    s.rid_active = 1;
    scout_drfsr_set_cta2063(&s, "1581F5FKD234");
    assert(scout_drfsr_classify(&s, &r));
    assert(r.cards_fused == 3);
    check_contains("o3_fused_maker", scout_drfsr_maker_name(r.top_maker), "DJI");
    assert(r.maker_prob_pct >= 90);
    /* Must NOT pick DJI O3 Air Unit because DJI 2.4 GHz control is active (Air Unit is 5.8 GHz / rx_only) */
    assert(!strstr(scout_drfsr_drone_name(r.top_drone[0]), "Air Unit"));

    /* 3) 2.4 GHz-only DJI Mini 3 O2 (15 kHz OFDM, 10 MHz BW, no 5.8 GHz or RID) */
    scout_drfsr_scene_init(&s);
    s.control_active = 1;
    s.control_mhz = 2437;
    s.control_dji_2g4 = 1;
    s.control_bw_khz = 10000;
    s.digital_timing_flags = (uint8_t)o3_timing;
    assert(scout_drfsr_classify(&s, &r));
    assert(r.cards_fused == 1);
    check_contains("mini3_2g4_maker", scout_drfsr_maker_name(r.top_maker), "DJI");
    assert(r.maker_prob_pct >= 80);
    assert(!strstr(scout_drfsr_primary_name(&r), "O4"));
}

static void test_real_control_and_analog_fusion(void) {
    struct {
        const char *capture;
        const char *want_substr;
    } cases[] = {
        {"elrs_jumper_t14_p00", "ELRS"},
        {"flysky_fs_i6x_p30",   "FlySky"},
        {"frsky_x9d_p00",       "FrSky"},
        {"futaba_t18sz_m20",    "Futaba"},
        {"radiolink_at9s_p30",  "RadioLink"},
        {"wfly_et16s_p00",      "WFLY"},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        scout_link_timing_t lt;
        assert(replay_control_lt(cases[i].capture, &lt));
        scout_drfsr_scene_t s;
        scout_drfsr_result_t r;
        scout_drfsr_scene_init(&s);
        s.analog_active = 1;
        s.analog_mhz = 5806;
        apply_control(&s, &lt);
        assert(scout_drfsr_classify(&s, &r));
        assert(r.cards_fused == 2);
        const char *top = scout_drfsr_drone_name(r.top_drone[0]);
        check_contains(cases[i].capture, top, cases[i].want_substr);
        assert(r.top_prob_pct[0] >= 40);
        char fmt[48];
        scout_drfsr_format_label(&r, fmt, sizeof(fmt));
        assert(fmt[0] != '\0');
    }
}

static void test_cross_card_fpv_and_wifi_fusion(void) {
    /* Real DJI O4 40 MHz video + real ELRS control capture -> DJI O4 FPV + ELRS */
    uint32_t o4_timing = replay_digital_cs8("o4_avata2_bw40");
    assert(o4_timing == SCOUT_TIMING_O4);
    scout_link_timing_t elrs_lt;
    assert(replay_control_lt("elrs_jumper_t14_p00", &elrs_lt));

    scout_drfsr_scene_t s;
    scout_drfsr_result_t r;
    scout_drfsr_scene_init(&s);
    s.digital_active = 1;
    s.digital_mhz = 5765;
    s.digital_width_khz = 40000;
    s.digital_timing_flags = (uint8_t)o4_timing;
    apply_control(&s, &elrs_lt);
    s.control_elrs_sf = 7;
    assert(scout_drfsr_classify(&s, &r));
    assert(r.cards_fused == 2);
    check_contains("o4_elrs", scout_drfsr_drone_name(r.top_drone[0]), "O4");
    check_contains("o4_elrs_link", scout_drfsr_drone_name(r.top_drone[0]), "ELRS");

    /* Walksnail Avatar 10.94 kHz OFDM + ELRS 2.4 GHz -> Walksnail Avatar + ELRS */
    scout_drfsr_scene_init(&s);
    s.digital_active = 1;
    s.digital_mhz = 5800;
    s.digital_width_khz = 20000;
    s.digital_timing_flags = SCOUT_TIMING_AVATAR;
    s.control_active = 1;
    s.control_mhz = 2440;
    s.control_elrs_sf = 7;
    assert(scout_drfsr_classify(&s, &r));
    assert(r.cards_fused == 2);
    check_contains("avatar_elrs", scout_drfsr_drone_name(r.top_drone[0]), "Avatar");

    /* Parrot OUI + ANAFI-Ai SSID + 10 MHz Wi-Fi -> Parrot ANAFI Ai */
    const uint8_t parrot_mac[6] = {0x90, 0x3a, 0xe6, 0x10, 0x20, 0x30};
    scout_drfsr_scene_init(&s);
    s.digital_active = 1;
    s.digital_mhz = 5745;
    s.digital_width_khz = 10000;
    s.rid_active = 1;
    scout_drfsr_set_mac(&s, parrot_mac);
    scout_drfsr_set_ssid(&s, "ANAFI-Ai-009911");
    assert(scout_drfsr_classify(&s, &r));
    assert(r.cards_fused == 2);
    check_contains("parrot_anafi_ai", scout_drfsr_drone_name(r.top_drone[0]), "ANAFI Ai");
    assert(r.top_prob_pct[0] >= 60);
}

int main(void) {
    test_tables_and_names();
    test_real_digital_captures();
    test_real_control_and_analog_fusion();
    test_cross_card_fpv_and_wifi_fusion();
    printf("drfsr ok: %u protocols, %u drones\n",
           scout_drfsr_protocol_count(), scout_drfsr_drone_count());
    return 0;
}
