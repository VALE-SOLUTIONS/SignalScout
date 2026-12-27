/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../../main/families/c5_c6_c61/scout_digital.h"

static uint32_t samples[16380];
static int16_t sine[1024];

static uint32_t pack16(double i, double q) {
    return (uint16_t)(int16_t)lround(i) | ((uint32_t)(uint16_t)(int16_t)lround(q) << 16);
}

static uint32_t next_sample(void) {
    static uint32_t rng = 1873;
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng & 0xfffffu;
}

static void make_symbols(unsigned lag, unsigned period) {
    for (unsigned i = 0; i < 16380; i++) samples[i] = next_sample();
    for (unsigned index = 37; index + period <= 16380; index += period)
        for (unsigned i = 0; i < period - lag; i++) samples[index + i] = samples[index + i + lag];
}

/* Magnitude-only CP tests mistake these unrelated phase rotations for OFDM.
 * A consistent carrier offset has the same delayed-product phase each symbol. */
static void make_incoherent_symbols(unsigned lag, unsigned period) {
    make_symbols(lag,period);
    unsigned symbol = 0;
    for (unsigned start = 37; start + period <= 16380; start += period, symbol++) {
        for (unsigned n = 0; n < period-lag; ++n) {
            uint32_t word = samples[start+n];
            int i = (int32_t)(word<<22)>>22, q = (int32_t)(word<<12)>>22;
            const unsigned phase = symbol & 3;
            int a = phase == 0 ? i : phase == 1 ? -q : phase == 2 ? -i : q;
            int b = phase == 0 ? q : phase == 1 ? i : phase == 2 ? -q : -i;
            samples[start+n] = ((uint32_t)a & 1023) | (((uint32_t)b & 1023)<<10);
        }
    }
}

/* A digital link must hold a frequency for the dwell time; a wandering centre is the same link. */
static void test_dwell(void) {
    scout_rf_dwell_t d = {0};
    assert(!scout_rf_dwelt(&d, 5745, 1000000) && !scout_rf_dwelt(&d, 5752, 2500000));
    assert(scout_rf_dwelt(&d, 5748, 3000000));
    /* A jump to another frequency starts over; so does a gap. */
    assert(!scout_rf_dwelt(&d, 5800, 3100000) && !scout_rf_dwelt(&d, 5800, 5000000) && scout_rf_dwelt(&d, 5800, 5100000));
    assert(!scout_rf_dwelt(&d, 0, 5200000) && !scout_rf_dwelt(&d, 5800, 5300000));
}

/* A27: real DJI video windows from RFUAV (test/captures/digital, 40 MS/s cs8, two 16,380-sample
 * windows each). Every window must give exactly its own timing profile, with all profiles armed. */
static void test_real_timing(const char *name, uint32_t want) {
    char path[96];
    snprintf(path,sizeof(path),"test/captures/digital/%s.cs8",name);
    FILE *file = fopen(path,"rb");
    if (!file) { fprintf(stderr,"missing %s\n",path); assert(0); }
    int8_t iq[2*16380];
    unsigned windows = 0;
    while (fread(iq,sizeof(iq),1,file) == 1) {
        for (unsigned i = 0; i < 16380; i++)
            samples[i] = ((uint32_t)(iq[2*i]*4) & 0x3ffu) | (((uint32_t)(iq[2*i+1]*4) & 0x3ffu) << 10);
        const uint32_t got = scout_rf_timing(samples,16380,SCOUT_TIMING_O4 | SCOUT_TIMING_AVATAR | SCOUT_TIMING_DJI_15,NULL);
        if (got != want) { fprintf(stderr,"%s window %u: timing %u, want %u\n",name,windows,got,want); assert(0); }
        windows++;
    }
    fclose(file);
    assert(windows == 2);
}

int main(int argc, char **argv) {
    test_dwell();
    for (unsigned i = 0; i < 1024; i++) sine[i] = (int16_t)lround(16383 * sin(i * 6.283185307179586 / 1024));
    if (argc == 3 && !strcmp(argv[2],"elrs")) {
        FILE *file = fopen(argv[1],"rb");
        if (!file) return 2;
        unsigned counts[9] = {0}, total = 0;
        while (fread(samples,1600*sizeof(samples[0]),1,file) == 1) {
            unsigned sf = scout_elrs_chirps(samples,1600,sine,NULL);
            assert(sf <= 8);
            counts[sf]++;
            total++;
        }
        fclose(file);
        printf("%u windows, SF5=%u SF6=%u SF7=%u SF8=%u\n",total,counts[5],counts[6],counts[7],counts[8]);
        return 0;
    }
    if (argc == 2) {
        FILE *file = fopen(argv[1],"rb");
        if (!file) return 2;
        unsigned total = 0, o4 = 0, avatar = 0;
        while (fread(samples,sizeof(samples),1,file) == 1) {
            uint32_t match = scout_rf_timing(samples,16380,SCOUT_TIMING_O4 | SCOUT_TIMING_AVATAR,NULL);
            total++;
            if (match & SCOUT_TIMING_O4) o4++;
            if (match & SCOUT_TIMING_AVATAR) avatar++;
        }
        fclose(file);
        printf("%u snapshots, O4 timing %u, Avatar timing %u\n",total,o4,avatar);
        return 0;
    }

    int16_t bins[256] = {0};
    scout_rf_shape_t shape;
    bins[128] = 5000;
    scout_rf_shape(bins,&shape);
    assert(shape.width_khz == 0);
    for (unsigned i = 64; i < 192; i++) bins[i] = 2000;
    scout_rf_shape(bins,&shape);
    assert(shape.width_khz == 20000 && shape.offset_khz == 0 && shape.contrast == 2000);
    for (unsigned i = 0; i < 16380; i++) samples[i] = next_sample();
    scout_rf_quality_t quality;
    assert(scout_rf_timing(samples,16380,3,&quality) == 0 && !quality.power && !quality.coherence);
    make_symbols(1333,1427);
    assert(scout_rf_timing(samples,16380,3,&quality) == SCOUT_TIMING_O4);
    assert(quality.power > 0 && quality.coherence >= 68 && quality.coherence <= 100);
    make_symbols(3657,4114);
    assert(scout_rf_timing(samples,16380,3,NULL) == SCOUT_TIMING_AVATAR);
    /* Every profile together, as on 5.8 GHz: each waveform matches only its own. */
    assert(scout_rf_timing(samples,16380,7,NULL) == SCOUT_TIMING_AVATAR);
    make_symbols(1333,1427);
    assert(scout_rf_timing(samples,16380,7,NULL) == SCOUT_TIMING_O4);
    make_symbols(2667,2854);
    assert(scout_rf_timing(samples,16380,7,NULL) == SCOUT_TIMING_DJI_15);
    make_incoherent_symbols(1333,1427);
    assert(scout_rf_timing(samples,16380,5,NULL) == 0);
    make_incoherent_symbols(2667,2854);
    assert(scout_rf_timing(samples,16380,5,NULL) == 0);
    assert(scout_rf_timing(samples,4000,3,NULL) == 0);
    for (unsigned i = 0; i < 16380; i++) samples[i] = 123;
    assert(scout_rf_timing(samples,16380,3,NULL) == 0);
    for (unsigned sf = 5; sf <= 8; sf++) {
        const double period = (1u << sf)*2000000.0/812500.0;
        for (unsigned i = 0; i < 1600; i++) {
            const double t = fmod(i+28,period);
            const double angle = 6.283185307179586*(0.203125*(t*t/period-t)+0.025*i);
            samples[i] = pack16(14000*cos(angle) + (int)(next_sample()%801)-400,
                                14000*sin(angle) + (int)(next_sample()%801)-400);
        }
        assert(scout_elrs_chirps(samples,1600,sine,&quality) == sf);
        assert(quality.power > 0 && quality.coherence >= 76 && quality.coherence <= 100);
    }
    for (unsigned i = 0; i < 1600; i++)
        samples[i] = pack16(15000*cos(0.32*i),15000*sin(0.32*i));
    assert(scout_elrs_chirps(samples,1600,sine,&quality) == 0 && !quality.power && !quality.coherence);
    for (unsigned i = 0; i < 1600; i++) samples[i] = next_sample()<<6;
    assert(scout_elrs_chirps(samples,1600,sine,NULL) == 0);

    scout_rf_track_t track = {0};
    const scout_rf_hit_t o4 = {5795, 20000, 1900, SCOUT_RF_O4};
    track.best = o4;
    assert(!scout_rf_finish_sweep(&track) && !track.shown.kind);
    track.best = o4;
    assert(scout_rf_finish_sweep(&track) && track.shown.kind == SCOUT_RF_UNKNOWN);
    track.best = o4;
    assert(scout_rf_finish_sweep(&track) && track.shown.kind == SCOUT_RF_O4);
    track.best = (scout_rf_hit_t){5794, 20000, 1800, SCOUT_RF_UNKNOWN};
    assert(!scout_rf_finish_sweep(&track) && track.shown.kind == SCOUT_RF_O4);
    track.best = (scout_rf_hit_t){5794, 20000, 1800, SCOUT_RF_UNKNOWN};
    assert(scout_rf_finish_sweep(&track) && track.shown.kind == SCOUT_RF_UNKNOWN);
    assert(!scout_rf_finish_sweep(&track));
    assert(scout_rf_finish_sweep(&track) && track.shown.kind == SCOUT_RF_NONE);
    /* A11: the LTE 46 preset mutes 5150-5925 MHz only, switches off again, and is not added twice. */
    assert(!scout_mute_lte_on() && !scout_mute_covers(5800));
    assert(scout_mute_lte_preset(true) && scout_mute_lte_on() && !scout_mute_lte_preset(true));
    assert(scout_mute_covers(5150) && scout_mute_covers(5800) && scout_mute_covers(5925));
    assert(!scout_mute_covers(5149) && !scout_mute_covers(5926) && !scout_mute_covers(0));
    assert(scout_mute_lte_preset(false) && !scout_mute_lte_on() && !scout_mute_covers(5800));
    static const char *const o4_files[] = {"o4_avata2_bw10","o4_avata2_bw20","o4_avata2_bw40","o4_avata2_bw60","o4_mini4_pro_bw10","o4_mini4_pro_bw20"};
    for (unsigned i = 0; i < sizeof(o4_files)/sizeof(o4_files[0]); i++) test_real_timing(o4_files[i],SCOUT_TIMING_O4);
    test_real_timing("o3_mini3_bw10",SCOUT_TIMING_DJI_15);

    /* Moderate-SNR (7.5 dB) 10 MHz signal must still trigger scout_rf_shape. */
    memset(bins, 0, sizeof(bins));
    for (unsigned i = 96; i < 160; i++) bins[i] = 750;
    scout_rf_shape(bins, &shape);
    assert(shape.width_khz == 10000 && shape.contrast == 750);

    /* Real Mini 3 O2 capture degraded with wideband white noise (~10 dB in-band SNR at 40 MS/s)
     * must still lock onto SCOUT_TIMING_DJI_15 via the LP+DC path, while CW+DC is still rejected. */
    {
        FILE *f = fopen("test/captures/digital/o3_mini3_bw10.cs8", "rb");
        assert(f != NULL);
        int8_t iq[2 * 16380];
        assert(fread(iq, sizeof(iq), 1, f) == 1);
        fclose(f);
        for (unsigned i = 0; i < 16380; i++) {
            int ni = (int)(next_sample() % 161) - 80;
            int nq = (int)(next_sample() % 161) - 80;
            int si = iq[2 * i] * 2 + ni;
            int sq = iq[2 * i + 1] * 2 + nq;
            if (si > 511) si = 511; else if (si < -512) si = -512;
            if (sq > 511) sq = 511; else if (sq < -512) sq = -512;
            samples[i] = ((uint32_t)si & 0x3ffu) | (((uint32_t)sq & 0x3ffu) << 10);
        }
        assert(scout_rf_timing(samples, 16380, SCOUT_TIMING_O4 | SCOUT_TIMING_AVATAR | SCOUT_TIMING_DJI_15, NULL) == SCOUT_TIMING_DJI_15);

        /* Pure CW tone + large DC offset must still be rejected by off-prefix guard. */
        for (unsigned i = 0; i < 16380; i++) {
            int si = (int)lround(120.0 * cos(0.44 * i)) + 140;
            int sq = (int)lround(120.0 * sin(0.44 * i)) - 90;
            samples[i] = ((uint32_t)si & 0x3ffu) | (((uint32_t)sq & 0x3ffu) << 10);
        }
        assert(scout_rf_timing(samples, 16380, SCOUT_TIMING_O4 | SCOUT_TIMING_AVATAR | SCOUT_TIMING_DJI_15, NULL) == 0);
    }

    puts("PASS: real O4 (Avata 2, Mini 4 Pro) and DJI_15 (Mini 3 O2, incl. noisy) windows from RFUAV");
    puts("PASS: RF shape, synthetic O4 and Avatar timing, noise/CW rejection, repeat evidence and alert expiry");
}
