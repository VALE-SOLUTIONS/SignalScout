/* SPDX-License-Identifier: GPL-3.0-or-later
 * Wide ELRS look: one 20 MHz capture, as long and at the same rate as the old single-channel look, then the
 * same down-converter and chirp detector on every busy 1 MHz hop channel in it, not just the centre one.
 * Scratch lives in the upper half of the dump bank, below .c5_spectrum, so the raw capture stays intact. */
#pragma once

enum {
    SCOUT_WIDE_N = 1600, SCOUT_WIDE_R = 10, SCOUT_WIDE_TAPS = 16 * SCOUT_WIDE_R + 1,
    SCOUT_WIDE_NEED = SCOUT_WIDE_N * SCOUT_WIDE_R + SCOUT_WIDE_TAPS,   /* 0.8 ms at 20 MS/s */
    SCOUT_WIDE_BLOCK = 200, SCOUT_WIDE_TOP = 3, SCOUT_WIDE_SEGMENTS = 24,
    SCOUT_WIDE_CENTRES = 7,   /* 2406, 2418 ... 2478 MHz: channels 0..79 */
};
#define SCOUT_WIDE_OUT (DUMP_BUF + HALF_WORDS)                  /* 1600 words */
#define SCOUT_WIDE_MIX (DUMP_BUF + HALF_WORDS + SCOUT_WIDE_N)   /* 2151 words */
#define SCOUT_WIDE_FFT ((int32_t *)(DUMP_BUF + HALF_WORDS + 4096))   /* 256 complex */

static unsigned scout_wide_centre(unsigned look) { return 2406 + 12 * (look % SCOUT_WIDE_CENTRES); }

/* Offset of hop channel 2400.4 + n MHz from the tuned frequency. */
static int32_t scout_wide_offset(unsigned tune, unsigned n) { return ((int)(2400 + n) - (int)tune) * 1000000 + 400000; }

/* Mix channel df to zero, low-pass and decimate to 2 MS/s: the arithmetic of ddc_snapshot(), block by block.
 * Device baseband -f is RF +f (see spec_compute), so the mixer turns by +df. */
static void __attribute__((optimize("O3"))) scout_wide_ddc(const uint32_t *raw, int32_t mi, int32_t mq, int32_t df) {
    int16_t *out = (int16_t *)SCOUT_WIDE_OUT, *mix = (int16_t *)SCOUT_WIDE_MIX;
    const uint32_t dph = (uint32_t)(int32_t)(((int64_t)df << 32) / 20000000);
    enum { centre = (SCOUT_WIDE_TAPS - 1) / 2 };
    int32_t h[centre + 1];   /* local: stores to out[] would otherwise force a reload of every coefficient */
    for (unsigned t = 0; t <= centre; ++t) h[t] = fir_h[t];
    for (unsigned first = 0; first < SCOUT_WIDE_N; first += SCOUT_WIDE_BLOCK) {
        const unsigned base = first * SCOUT_WIDE_R;
        const unsigned count = (SCOUT_WIDE_BLOCK - 1) * SCOUT_WIDE_R + SCOUT_WIDE_TAPS;
        uint32_t ph = base * dph;
        for (unsigned j = 0; j < count; j++, ph += dph) {
            const uint32_t x = raw[base + j];
            const int32_t I = ((((int32_t)(x << 22)) >> 22) * 64) - mi, Q = ((((int32_t)(x << 12)) >> 22) * 64) - mq;
            const int32_t c = sin_tab[((ph >> 22) + 256) & 1023], s = sin_tab[ph >> 22];
            int32_t I2 = (I * c - Q * s) >> 14, Q2 = (I * s + Q * c) >> 14;
            mix[2 * j] = I2 > 32767 ? 32767 : I2 < -32768 ? -32768 : (int16_t)I2;
            mix[2 * j + 1] = Q2 > 32767 ? 32767 : Q2 < -32768 ? -32768 : (int16_t)Q2;
        }
        for (unsigned j = 0; j < SCOUT_WIDE_BLOCK; j++) {
            const int16_t *p = mix + 2 * (j * SCOUT_WIDE_R);
            int32_t acc_i = p[2 * centre] * h[centre], acc_q = p[2 * centre + 1] * h[centre];
            for (unsigned t = 0, u = SCOUT_WIDE_TAPS - 1; t < centre; t++, u--) {
                acc_i += (p[2 * t] + p[2 * u]) * h[t]; acc_q += (p[2 * t + 1] + p[2 * u + 1]) * h[t];
            }
            out[2 * (first + j)] = (int16_t)(acc_i >> 15);
            out[2 * (first + j) + 1] = (int16_t)(acc_q >> 15);
        }
    }
}

/* Look through one capture tuned to `tune` MHz. Returns the spreading factor of the clearest ELRS chirp (0: none)
 * and its hop frequency. Only the SCOUT_WIDE_TOP busiest channels are decoded: a chirp strong enough to pass the
 * detector stands above the quiet channels. */
/* `plot`, if given, receives this window's 2.4 GHz levels (one column per 90 MHz / SCOUT_SPEC_W) from the same FFTs. */
static unsigned scout_elrs_wide_look(const uint32_t *raw, unsigned tune, unsigned *mhz, scout_rf_quality_t *quality, int16_t *plot) {
    dsp_init_tables();
    fir_design(SCOUT_WIDE_TAPS, 0.5f / SCOUT_WIDE_R, 7.0f);   /* cached by its key */
    int64_t si = 0, sq = 0;
    for (unsigned j = 0; j < SCOUT_WIDE_NEED; j++) {
        const uint32_t x = raw[j];
        si += ((int32_t)(x << 22)) >> 22; sq += ((int32_t)(x << 12)) >> 22;
    }
    const int32_t mi = (int32_t)(si * 64 / SCOUT_WIDE_NEED), mq = (int32_t)(sq * 64 / SCOUT_WIDE_NEED);

    unsigned channel[13], count = 0;
    uint64_t energy[13] = {0};
    for (unsigned n = 0; n < 80; ++n) {
        const int32_t df = scout_wide_offset(tune, n);
        if (df >= -6000000 && df <= 6400000 && count < 13) channel[count++] = n;
    }
    int32_t *x = SCOUT_WIDE_FFT;
    uint64_t *peak = (uint64_t *)SCOUT_WIDE_MIX;   /* free until the down-converter runs */
    if (plot) memset(peak, 0, 256 * sizeof(*peak));
    for (unsigned seg = 0; seg < SCOUT_WIDE_SEGMENTS; ++seg) {
        const uint32_t *w = raw + seg * (SCOUT_WIDE_NEED - 256) / (SCOUT_WIDE_SEGMENTS - 1);
        for (unsigned j = 0; j < 256; j++) {
            const int32_t win = 16384 - sin_tab[((j * 4) + 256) & 1023];   /* Hann */
            const int32_t I = (((int32_t)(w[j] << 22)) >> 22) * 16 - mi / 4, Q = (((int32_t)(w[j] << 12)) >> 22) * 16 - mq / 4;
            x[2 * j] = (I * win) >> 15; x[2 * j + 1] = (Q * win) >> 15;
        }
        fft_i32(x, 256);
        if (plot)
            for (unsigned b = 0; b < 256; b++) {
                const int64_t re = x[2 * b], im = x[2 * b + 1];
                const uint64_t power = (uint64_t)(re * re + im * im);
                if (power > peak[b]) peak[b] = power;
            }
        for (unsigned i = 0; i < count; ++i) {
            const int32_t f = -scout_wide_offset(tune, channel[i]);   /* device frequency */
            const int k = (f + (f < 0 ? -39062 : 39062)) / 78125;
            uint64_t power = 0;
            for (int b = k - 5; b <= k + 5; ++b) {
                const int64_t re = x[2 * (b & 255)], im = x[2 * (b & 255) + 1];
                power += (uint64_t)(re * re + im * im);
            }
            if (power > energy[i]) energy[i] = power;
        }
    }
    if (plot) {
        const int high = tune >= 2478 ? 10000000 : 6400000;   /* the last window reaches the band edge */
        int column = -1, value = INT16_MIN;
        for (int rf = -6400000; rf <= high; rf += 78125) {
            const int khz = (int)tune * 1000 + rf / 1000 - 2400000;
            if (khz < 0 || khz > 90000) continue;
            const int at = (khz * (SCOUT_SPEC_W - 1) + 45000) / 90000;
            const int db = db100_u64(peak[(-rf / 78125) & 255]) - 6000;
            if (at != column) {
                if (column >= 0) plot[column] = (int16_t)value;
                column = at; value = db;
            } else if (db > value) value = db;
        }
        if (column >= 0) plot[column] = (int16_t)value;
    }
    /* Only channels well above the quiet ones can hold a chirp the detector would accept (it needs about
     * 5 dB signal to noise), so empty air costs no decoding. */
    uint64_t sorted[13];
    memcpy(sorted, energy, sizeof(sorted));
    for (unsigned i = 1; i < count; ++i)
        for (unsigned k = i; k && sorted[k] < sorted[k - 1]; --k) {
            const uint64_t swap = sorted[k]; sorted[k] = sorted[k - 1]; sorted[k - 1] = swap;
        }
    const uint64_t floor = sorted[count / 2];
    *mhz = 0;
    memset(quality, 0, sizeof(*quality));
    for (unsigned pick = 0; pick < SCOUT_WIDE_TOP && pick < count; ++pick) {
        unsigned top = 0;
        for (unsigned i = 1; i < count; ++i) if (energy[i] > energy[top]) top = i;
        if (energy[top] < 2 * floor) break;
        energy[top] = 0;
        scout_wide_ddc(raw, mi, mq, scout_wide_offset(tune, channel[top]));
        const unsigned sf = scout_elrs_chirps(SCOUT_WIDE_OUT, SCOUT_WIDE_N, sin_tab, quality);
        /* Strongest channel first: a neighbour also passes part of the chirp, so stop at the first match. */
        if (sf) { *mhz = 2400 + channel[top]; return sf; }
    }
    return 0;
}

/* Bench self-test: a synthetic LoRa up-chirp on hop channel n in device samples, then the look above. */
static void scout_wide_synth(unsigned tune, unsigned n, unsigned sf, int amplitude, int noise, uint32_t *seed) {
    uint32_t *raw = DUMP_BUF, ph = 0;
    const int32_t df = scout_wide_offset(tune, n);
    const uint32_t symbol = (uint32_t)(((uint64_t)(1u << sf) * 20000000u) / 812500u);
    for (unsigned j = 0; j < SCOUT_WIDE_NEED; j++) {
        const int32_t sweep = -406250 + (int32_t)((uint64_t)(j % symbol) * 812500u / symbol);
        ph += (uint32_t)(int32_t)(((int64_t)-(df + sweep) << 32) / 20000000);
        int32_t I = amplitude * sin_tab[((ph >> 22) + 256) & 1023] / 16384, Q = amplitude * sin_tab[ph >> 22] / 16384;
        if (noise) {
            *seed ^= *seed << 13; *seed ^= *seed >> 17; *seed ^= *seed << 5;
            I += (int)(*seed & 0xffff) % (2 * noise + 1) - noise;
            Q += (int)(*seed >> 16) % (2 * noise + 1) - noise;
        }
        I = I > 511 ? 511 : I < -512 ? -512 : I; Q = Q > 511 ? 511 : Q < -512 ? -512 : Q;
        raw[j] = ((uint32_t)I & 0x3ffu) | (((uint32_t)Q & 0x3ffu) << 10);
    }
}
