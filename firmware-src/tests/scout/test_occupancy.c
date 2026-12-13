/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../main/common/occupancy.h"

typedef struct { uint16_t mhz[128]; unsigned count; bool busy; int64_t expires; } listener_t;
static bool capture(uint16_t mhz, int64_t expires, void *context) {
    listener_t *listener = context;
    if (listener->busy) return false;
    assert(listener->count < 128);
    listener->mhz[listener->count++] = mhz;
    listener->expires = expires;
    return true;
}
int main(void) {
    const uint8_t settings[] = {0xaa,0x55,0x03,0x00};
    const uint8_t frequency5865[] = {0xaa,0x55,0x09,0x02,0x16,0xe9};
    const uint8_t r5[] = {0xaa,0x55,0x09,0x02,0x16,0xae,0x15};
    uint8_t frame[7];
    assert(scout_smartaudio_crc((const uint8_t *)"123456789",9) == 0xbc);
    assert(scout_smartaudio_crc(settings,sizeof(settings)) == 0x9f); /* TBS revision 09 */
    assert(scout_smartaudio_crc(frequency5865,sizeof(frequency5865)) == 0xdc);
    assert(scout_smartaudio_frame(5806,frame) && !memcmp(frame,r5,sizeof(r5)));
    assert(!scout_smartaudio_frame(0,frame) && !scout_smartaudio_frame(2446,frame));
    assert(!scout_smartaudio_frame(0x8000 | 5806,frame)); /* no pit-mode flag bits */

    /* Filtering, digital confirmation and alias collapse. */
    scout_occupancy_t table = {0};
    listener_t listener = {0};
    assert(!scout_occupancy_poll(&table,0,capture,&listener));
    scout_occupancy_observe(&table,2446,SCOUT_OCCUPANCY_ANALOG,0,30,0);   /* out of band */
    scout_occupancy_observe(&table,5806,99,0,30,0);                       /* unknown kind */
    scout_occupancy_observe(&table,5760,SCOUT_OCCUPANCY_DIGITAL,10,40,0);
    scout_occupancy_observe(&table,5761,SCOUT_OCCUPANCY_DIGITAL,10,40,100); /* same sweep: not confirmed */
    assert(!scout_occupancy_poll(&table,0,capture,&listener));
    scout_occupancy_observe(&table,5761,SCOUT_OCCUPANCY_DIGITAL,11,40,200); /* next sweep: confirmed */
    assert(scout_occupancy_poll(&table,200,capture,&listener) && listener.mhz[0] == 5761);
    assert(listener.expires == 200 + SCOUT_OCCUPANCY_TTL_US);
    assert(!scout_occupancy_poll(&table,200 + SCOUT_OCCUPANCY_GAP_US - 1,capture,&listener));   /* pacing */
    listener.busy = true;
    assert(!scout_occupancy_poll(&table,200 + SCOUT_OCCUPANCY_GAP_US,capture,&listener));       /* backpressure */
    listener.busy = false;

    /* Exact frequencies: an analog entry follows the measured carrier, not the first channel. */
    memset(&table,0,sizeof(table));
    listener = (listener_t){0};
    scout_occupancy_observe(&table,5806,SCOUT_OCCUPANCY_ANALOG,0,20,0);
    scout_occupancy_observe(&table,5803,SCOUT_OCCUPANCY_ANALOG,0,20,10);   /* same transmitter, measured */
    assert(scout_occupancy_poll(&table,10,capture,&listener) && listener.mhz[0] == 5803);
    assert(scout_occupancy_poll(&table,10+SCOUT_OCCUPANCY_GAP_US,capture,&listener) && listener.mhz[1] == 5803);
    scout_occupancy_observe(&table,5803,SCOUT_OCCUPANCY_DIGITAL,0,20,20);  /* same MHz from both detectors */
    scout_occupancy_observe(&table,5803,SCOUT_OCCUPANCY_DIGITAL,1,20,30);
    uint16_t top[SCOUT_OCCUPANCY_TOP];
    assert(scout_occupancy_top(&table,30,top) == 1 && top[0] == 5803);       /* one frequency, sent once per turn */

    /* Top 3 by level, cycling rapidly: weaker ones wait until a stronger one goes. */
    memset(&table,0,sizeof(table));
    listener = (listener_t){0};
    const uint16_t mhz5[] = {5658, 5695, 5732, 5769, 5806};
    const int level5[] = {12, 30, 5, 22, 18};
    for (unsigned i = 0; i < 5; ++i) scout_occupancy_observe(&table,mhz5[i],SCOUT_OCCUPANCY_ANALOG,0,level5[i],0);
    assert(scout_occupancy_top(&table,0,top) == 3 && top[0] == 5695 && top[1] == 5769 && top[2] == 5806);
    for (unsigned i = 0; i < 6; ++i) assert(scout_occupancy_poll(&table,i*SCOUT_OCCUPANCY_GAP_US,capture,&listener));
    for (unsigned i = 0; i < 6; ++i) assert(listener.mhz[i] == top[i % 3]);
    scout_occupancy_forget(&table,5695);
    assert(scout_occupancy_top(&table,0,top) == 3 && top[0] == 5769 && top[1] == 5806 && top[2] == 5658);

    /* A full table keeps its fresh entries; expiry frees space. */
    memset(&table,0,sizeof(table));
    for (unsigned i = 0; i < SCOUT_OCCUPANCY_CAPACITY; ++i)
        scout_occupancy_observe(&table,(uint16_t)(5370+17*i),SCOUT_OCCUPANCY_ANALOG,0,(int)i,0);
    scout_occupancy_observe(&table,5940,SCOUT_OCCUPANCY_ANALOG,0,99,0);
    assert(scout_occupancy_top(&table,0,top) == 3 && top[0] == 5370+17*31);  /* 5940 found no room */
    scout_occupancy_observe(&table,5940,SCOUT_OCCUPANCY_ANALOG,0,99,SCOUT_OCCUPANCY_TTL_US);
    assert(scout_occupancy_top(&table,SCOUT_OCCUPANCY_TTL_US,top) == 1 && top[0] == 5940);

    /* Logger contract: with three live signals each repeats well inside 3 s, and a lost one goes
     * quiet within the TTL, so "no frame for 3 s" means gone. Evidence every 500 ms until 5 s. */
    memset(&table,0,sizeof(table));
    listener = (listener_t){0};
    int64_t last = -1, widest = 0;
    for (int64_t now = 0; now < 12000000; now += 10000) {
        if (now <= 5000000 && now % 500000 == 0) {
            scout_occupancy_observe(&table,5880,SCOUT_OCCUPANCY_ANALOG,0,10,now);
            scout_occupancy_observe(&table,5740,SCOUT_OCCUPANCY_ANALOG,0,20,now);
            scout_occupancy_observe(&table,5660,SCOUT_OCCUPANCY_ANALOG,0,30,now);
        }
        const unsigned before = listener.count;
        (void)scout_occupancy_poll(&table,now,capture,&listener);
        if (listener.count != before && listener.mhz[listener.count-1] == 5880) {
            if (last >= 0 && now - last > widest) widest = now - last;
            last = now;
        }
        if (listener.count == 100) listener.count = 0;
    }
    assert(widest <= 3 * SCOUT_OCCUPANCY_GAP_US + 30000 && widest < 1000000);
    assert(last > 5000000 && last < 5000000 + SCOUT_OCCUPANCY_TTL_US);

    /* Manual log: LOG starts on a lock only; a short sync drop keeps it; LOG, another channel or 3 s off stop it. */
    scout_manual_log_t manual = {0};
    assert(!scout_manual_log_press(&manual,0,0) && !manual.mhz && !manual.forget);
    assert(!scout_manual_log_step(&manual,5806,0));                        /* locked but not pressed: nothing */
    assert(scout_manual_log_press(&manual,5806,1000000) && manual.mhz == 5806);
    assert(scout_manual_log_step(&manual,5806,1500000) == 5806);
    assert(scout_manual_log_step(&manual,5808,1600000) == 5808);           /* same signal, newer measurement */
    assert(!scout_manual_log_step(&manual,0,1600000+SCOUT_MANUAL_LOG_GRACE_US-1) && manual.mhz == 5808);
    assert(scout_manual_log_step(&manual,5806,4500000) == 5806);           /* sync came back in time */
    assert(!scout_manual_log_step(&manual,0,4500000+SCOUT_MANUAL_LOG_GRACE_US) && !manual.mhz && manual.forget == 5806);
    manual = (scout_manual_log_t){0};
    assert(scout_manual_log_press(&manual,5843,0));
    assert(!scout_manual_log_step(&manual,5880,10) && !manual.mhz && manual.forget == 5843);   /* another channel */
    manual = (scout_manual_log_t){0};
    assert(scout_manual_log_press(&manual,5760,0));
    assert(!scout_manual_log_press(&manual,5760,10) && !manual.mhz && manual.forget == 5760); /* LOG again = stop */

    /* STOP is immediate: a forgotten frequency is not announced again. */
    memset(&table,0,sizeof(table));
    listener = (listener_t){0};
    scout_occupancy_observe(&table,5806,SCOUT_OCCUPANCY_ANALOG,0,0,0);
    scout_occupancy_observe(&table,5880,SCOUT_OCCUPANCY_ANALOG,0,0,0);
    scout_occupancy_forget(&table,5805);
    assert(scout_occupancy_poll(&table,0,capture,&listener) && listener.mhz[0] == 5880);
    assert(scout_occupancy_poll(&table,SCOUT_OCCUPANCY_GAP_US,capture,&listener) && listener.mhz[1] == 5880);

    puts("PASS: SmartAudio spec vectors, R5 framing, digital confirmation, freshness, alias dedup, pacing, backpressure, exact frequencies, top-3 cycling, bounded occupancy, 3 s logger contract and Manual LOG");
    return 0;
}
