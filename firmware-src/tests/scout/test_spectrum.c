/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../../main/families/c5_c6_c61/scout_spectrum.h"
/* Peak hold keeps the strongest bin seen, ignores empty sweeps, and moves only for a stronger one. */
static void test_peak(void) {
    int16_t plot[8];
    scout_peak_t ever = {0};
    for (unsigned i = 0; i < 8; i++) plot[i] = INT16_MIN;
    scout_peak_update(&ever, plot, 8);
    assert(!ever.valid);
    plot[3] = -200; plot[5] = -500;
    scout_peak_update(&ever, plot, 8);
    assert(ever.valid && ever.bin == 3 && ever.level == -200);
    plot[3] = -900; plot[6] = -300;   /* weaker everywhere: the old peak stays */
    scout_peak_update(&ever, plot, 8);
    assert(ever.bin == 3);
    plot[6] = 400;
    scout_peak_update(&ever, plot, 8);
    assert(ever.bin == 6 && ever.level == 400);
}

static void test_peak_next(void) {
    int16_t plot[60];
    for (unsigned i = 0; i < 60; i++) plot[i] = (int16_t)(i % 3 * 20);   /* noise, under 3 dB */
    plot[10] = 900; plot[11] = 700;                 /* signal A at 10 */
    plot[30] = 500; plot[31] = 500;                 /* flat-topped B: its first bin, 30 */
    plot[50] = 1200;                                /* C, the strongest */
    plot[52] = 1000;                                /* a shoulder of C within the span: not a peak */
    assert(scout_peak_next(plot, 60, 50, -1) == 30);
    assert(scout_peak_next(plot, 60, 30, -1) == 10);
    assert(scout_peak_next(plot, 60, 10, -1) == -1);   /* nothing below A */
    assert(scout_peak_next(plot, 60, 10, 1) == 30);
    assert(scout_peak_next(plot, 60, 30, 1) == 50);
    assert(scout_peak_next(plot, 60, 50, 1) == -1);
    assert(scout_peak_next(plot, 60, -1, 1) == 10);    /* from the left edge */
    for (unsigned i = 0; i < 60; i++) plot[i] = INT16_MIN;
    assert(scout_peak_next(plot, 60, 0, 1) == -1);     /* no sweep yet */
}

int main(void) {
    test_peak_next();
    test_peak();
    assert(scout_frequency_x(SCOUT_BAND_LOW*1000)==0);
    assert(scout_frequency_x(SCOUT_BAND_MIDDLE*1000)==SCOUT_SPEC_W/2);
    assert(scout_frequency_x(SCOUT_BAND_HIGH*1000)==SCOUT_SPEC_W-1);
    int previous=-1;
    for(int f=5300000;f<=6000000;f+=1000) {
        int x=scout_frequency_x(f);assert(x>=previous && x>=0 && x<SCOUT_SPEC_W);previous=x;
    }
    struct { int16_t before,plot[SCOUT_SPEC_W],after; } data;
    data.before=1234;data.after=2345;
    for(unsigned x=0;x<SCOUT_SPEC_W;x++)data.plot[x]=INT16_MIN;
    for(unsigned step=0;step<SCOUT_SWEEP_STEPS;step++) {
        unsigned centre=SCOUT_BAND_LOW+SCOUT_SWEEP_KEEP/2+step*SCOUT_SWEEP_KEEP;
        int16_t bins[256];
        for(int j=0;j<256;j++) {
            int khz=(int)centre*1000+(j-128)*40000/256;
            bins[j]=(khz>5799900 && khz<5800100)?-100:-3000;
        }
        scout_spectrum_add(data.plot,centre,bins);
    }
    unsigned filled=0;
    for(unsigned x=0;x<SCOUT_SPEC_W;x++)filled+=data.plot[x]!=INT16_MIN;
    printf("Full-band sweep: %u/%u columns, %u chunks\n",filled,SCOUT_SPEC_W,SCOUT_SWEEP_STEPS);
    assert(filled==SCOUT_SPEC_W);
    assert(data.plot[SCOUT_SPEC_W/2]==-100);
    assert(data.before==1234 && data.after==2345);
    int16_t direct[256], alias[256];
    for (int i=0;i<256;i++) direct[i]=alias[i]=INT16_MIN;
    assert(scout_signal_score(direct)==INT32_MIN);
    direct[128]=INT16_MAX; /* Ignore the DC spike. */
    direct[131]=-1000;
    alias[166]=-900;
    assert(scout_signal_score(direct)==-1048);
    assert(scout_signal_score(direct)>scout_signal_score(alias));
    alias[130]=-600;
    assert(scout_signal_score(alias)>scout_signal_score(direct));
    puts("PASS: spectrum mapping, full coverage, bounds and center-weighted signal ranking");
}
