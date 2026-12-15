/* SPDX-License-Identifier: GPL-3.0-or-later
 * A26 gate test: control-link family from burst timing (rust-scout/src/bursts.rs).
 * Synthetic hoppers built from the profile numbers, negatives, and three real RFUAV dwells
 * (test/captures/control, burst cells from the recordings over regenerated noise). */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../main/families/c5_c6_c61/scout_link_timing.h"

#define NFFT SCOUT_LINK_NFFT
static uint64_t state[16384];
static uint8_t line[NFFT];
static uint32_t rng = 2463534242u;

static double uniform(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (rng + 0.5) / 4294967296.0;
}

/* One unaveraged FFT bin of noise: exponential power, in CSPEC's 0.5 dB steps. The 25th
 * percentile of that is `floor`, the mean 10.8 steps (5.4 dB) over it. */
static uint8_t noise(uint8_t floor) {
    const double v = floor + 10.8 + 20.0 * log10(-log(uniform()));
    return v < 0 ? 0 : v > 255 ? 255 : (uint8_t)lround(v);
}

static void reset(void) {
    assert(scout_bursts_size() <= sizeof(state));
    assert(scout_bursts_init(state, NFFT, SCOUT_LINK_BIN_HZ, SCOUT_LINK_LINE_US));
}

static uint32_t line_us(unsigned i) { return i * SCOUT_LINK_STEP / 10u; }

/* A hopper: every `period_us` one burst of `burst_us` and `bw_khz`, on a channel drawn from
 * `channels` spread over 80 MHz; only those inside the 10 MHz slice are seen. Wall-clock times. */
typedef struct { unsigned period_us, burst_us, bw_khz, channels; } hopper_t;

static void run(const hopper_t *h, unsigned lines, unsigned seed, bool aperiodic) {
    reset();
    rng = seed;
    unsigned next = 3000, frame = 0;
    int on_until = -1, lo = 0, hi = 0;
    const unsigned width = h ? (h->bw_khz * 1000u + SCOUT_LINK_BIN_HZ / 2) / SCOUT_LINK_BIN_HZ : 0;
    for (unsigned i = 0; i < lines; i++) {
        const unsigned t = line_us(i);
        for (unsigned b = 0; b < NFFT; b++) line[b] = noise(80);
        if (h && t >= next) {
            const unsigned channel = (frame * 7u + 3u) % h->channels;   /* a fixed hop sequence */
            const int centre = (int)(channel * 80000u / h->channels) / 78 - 512 + NFFT / 2;
            frame++;
            next += aperiodic ? h->period_us / 2 + (unsigned)(uniform() * h->period_us * 2) : h->period_us;
            if (centre >= 4 && centre < NFFT - 4) {
                on_until = (int)(t + h->burst_us);
                lo = centre - (int)width / 2; hi = lo + (int)(width ? width : 1) - 1;
            }
        }
        if ((int)t < on_until)
            for (int b = lo; b <= hi; b++) if (b >= 0 && b < NFFT) line[b] = (uint8_t)(180 + (b == (lo + hi) / 2));
        scout_bursts_line(state, line, t);
    }
}

static const char *family(const scout_link_timing_t *r) { return r->family >= 0 ? scout_link_family_name(r->family) : ""; }
static const char *device(const scout_link_timing_t *r) { return r->device >= 0 ? scout_link_device_name(r->device) : ""; }

static void expect(const char *what, const hopper_t *h, unsigned seed, const char *fam, const char *dev) {
    scout_link_timing_t r;
    run(h, 19531, seed, false);
    assert(scout_bursts_result(state, &r));
    if (strcmp(family(&r), fam) || strcmp(device(&r), dev) || labs((long)r.period_us - (long)h->period_us) > (long)h->period_us / 200) {
        fprintf(stderr, "%s: period %u family '%s' device '%s', want %u '%s' '%s'\n", what, r.period_us, family(&r), device(&r),
                h->period_us, fam, dev);
        assert(0);
    }
}

/* Real dwell: per-bin floor and the recorded cells 13 dB or more over it (make_fixture.py). */
static bool replay(const char *path, scout_link_timing_t *r) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "missing %s\n", path); return false; }
    char magic[4]; uint32_t lines, records; uint16_t nfft, zero; uint8_t floor[NFFT];
    assert(fread(magic, 4, 1, f) == 1 && !memcmp(magic, "SSLT", 4));
    assert(fread(&lines, 4, 1, f) == 1 && fread(&nfft, 2, 1, f) == 1 && fread(&zero, 2, 1, f) == 1 && fread(&records, 4, 1, f) == 1);
    assert(nfft == NFFT && fread(floor, NFFT, 1, f) == 1);
    reset();
    rng = 1;
    uint32_t at = 0; uint8_t bin = 0, value = 0; unsigned left = records;
    bool have = left && fread(&at, 4, 1, f) == 1 && fread(&bin, 1, 1, f) == 1 && fread(&value, 1, 1, f) == 1;
    for (uint32_t i = 0; i < lines; i++) {
        for (unsigned b = 0; b < NFFT; b++) {
            const uint8_t n = noise(floor[b]);
            line[b] = n >= floor[b] + 26 ? floor[b] + 25 : n;   /* stored cells stand in for loud noise */
        }
        while (have && at == i) {
            line[bin] = value;
            have = --left && fread(&at, 4, 1, f) == 1 && fread(&bin, 1, 1, f) == 1 && fread(&value, 1, 1, f) == 1;
        }
        scout_bursts_line(state, line, line_us(i));
    }
    fclose(f);
    return scout_bursts_result(state, r);
}

static void expect_real(const char *path, const char *fam, unsigned period_us) {
    scout_link_timing_t r;
    assert(replay(path, &r));
    if (strcmp(family(&r), fam) || labs((long)r.period_us - (long)period_us) > (long)period_us / 500) {
        fprintf(stderr, "%s: period %u family '%s', want %u '%s'\n", path, r.period_us, family(&r), period_us, fam);
        assert(0);
    }
    printf("%s: %s %u us, burst %u us, %u kHz, %u bursts, %u channels, score %u\n", path, fam, r.period_us, r.burst_us,
           r.bw_khz, r.bursts, r.hops, r.score);
}

int main(int argc, char **argv) {
    if (argc == 2) {   /* tools: replay one fixture and print the result */
        scout_link_timing_t r;
        bool ok = replay(argv[1], &r);
        printf("%s ok=%d family=%s device=%s period_us=%u burst_us=%u bw_khz=%u bursts=%u hops=%u score=%u\n", argv[1], ok,
               family(&r), device(&r), r.period_us, r.burst_us, r.bw_khz, r.bursts, r.hops, r.score);
        return 0;
    }
    char text[32];
    scout_link_timing_t t = {.period_us = 9036, .family = 0};
    scout_link_text(&t, text, sizeof(text));
    assert(!strcmp(text + strlen(text) - 7, "9.04 ms"));
    t.period_us = 9996; scout_link_text(&t, text, sizeof(text));
    assert(!strcmp(text + strlen(text) - 8, "10.00 ms"));
    t.family = -1; scout_link_text(&t, text, sizeof(text));
    assert(!text[0]);
    assert(!strcmp(scout_link_family_name(99), "") && !strcmp(scout_link_device_name(-1), ""));
    assert(!scout_bursts_init(state, 0, 1, 1) && !scout_bursts_init(state, 512, 1, 1));

    /* Profile numbers (xng's RFUAV measurements), hopping over the band. */
    const hopper_t flysky = {3850, 1352, 811, 16}, frsky = {9033, 4301, 138, 47}, futaba = {15000, 1475, 1509, 19};
    const hopper_t radiolink = {6003, 2171, 2614, 16}, elrs = {20000, 10854, 801, 13};
    expect("flysky", &flysky, 11, "FlySky", "");
    expect("frsky", &frsky, 12, "FrSky", "");
    expect("futaba", &futaba, 13, "Futaba", "");
    expect("radiolink", &radiolink, 14, "RadioLink", "");
    expect("elrs", &elrs, 15, "ExpressLRS", "Jumper T14");

    /* Negatives: noise, a periodic burst that matches nothing, bursts at random times. */
    scout_link_timing_t r;
    run(NULL, 19531, 21, false);
    assert(!scout_bursts_result(state, &r) && r.family == -1 && r.device == -1);
    const hopper_t odd = {4700, 700, 3000, 40};
    run(&odd, 19531, 22, false);
    assert(scout_bursts_result(state, &r) && r.family == -1 && labs((long)r.period_us - 4700) <= 25);
    run(&frsky, 19531, 23, true);
    assert(!scout_bursts_result(state, &r) || r.family == -1);

    /* A capture gap drops open bursts instead of stretching them. */
    reset();
    for (unsigned i = 0; i < 200; i++) {
        for (unsigned b = 0; b < NFFT; b++) line[b] = noise(80);
        if (i >= 100) memset(line + 60, 180, 4);
        scout_bursts_line(state, line, i < 150 ? line_us(i) : line_us(i) + 50000);
    }

    expect_real("test/captures/control/flysky_fs_i6x_p30.lt", "FlySky", 3850);
    expect_real("test/captures/control/frsky_x9d_p00.lt", "FrSky", 9036);
    expect_real("test/captures/control/futaba_t18sz_m20.lt", "Futaba", 15000);
    expect_real("test/captures/control/elrs_jumper_t14_p00.lt", "ExpressLRS", 20000);
    expect_real("test/captures/control/radiolink_at9s_p30.lt", "RadioLink", 6003);
    expect_real("test/captures/control/wfly_et16s_p00.lt", "WFLY", 3601);
    puts("ok link_timing");
    return 0;
}
