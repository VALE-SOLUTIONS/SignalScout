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

    scout_occupancy_t table = {0};
    listener_t listener = {0};
    assert(!scout_occupancy_poll(&table,0,capture,&listener));
    scout_occupancy_observe(&table,2446,SCOUT_OCCUPANCY_ANALOG,0,0);
    scout_occupancy_observe(&table,5806,99,0,0);
    assert(!scout_occupancy_poll(&table,0,capture,&listener));
    scout_occupancy_observe(&table,5806,SCOUT_OCCUPANCY_ANALOG,0,0);
    scout_occupancy_observe(&table,5805,SCOUT_OCCUPANCY_ANALOG,0,0); /* adjacent response */
    scout_occupancy_observe(&table,5843,SCOUT_OCCUPANCY_ANALOG,0,0);
    scout_occupancy_observe(&table,5760,SCOUT_OCCUPANCY_DIGITAL,10,0);
    scout_occupancy_observe(&table,5761,SCOUT_OCCUPANCY_DIGITAL,10,100); /* same sweep */
    assert(scout_occupancy_poll(&table,0,capture,&listener));
    assert(listener.count == 1 && listener.mhz[0] == 5806);
    assert(!scout_occupancy_poll(&table,SCOUT_OCCUPANCY_GAP_US-1,capture,&listener));
    listener.busy = true;
    assert(!scout_occupancy_poll(&table,SCOUT_OCCUPANCY_GAP_US,capture,&listener));
    listener.busy = false;
    assert(scout_occupancy_poll(&table,SCOUT_OCCUPANCY_GAP_US,capture,&listener));
    assert(listener.count == 2 && listener.mhz[1] == 5843);
    assert(!scout_occupancy_poll(&table,2*SCOUT_OCCUPANCY_GAP_US,capture,&listener));
    scout_occupancy_observe(&table,5760,SCOUT_OCCUPANCY_DIGITAL,11,200000);
    assert(scout_occupancy_poll(&table,200000,capture,&listener));
    assert(listener.mhz[2] == 5760 && listener.expires == 200000+SCOUT_OCCUPANCY_TTL_US);
    assert(!scout_occupancy_poll(&table,SCOUT_OCCUPANCY_REFRESH_US-1,capture,&listener));
    assert(scout_occupancy_poll(&table,SCOUT_OCCUPANCY_REFRESH_US,capture,&listener));
    assert(listener.mhz[3] == 5806);
    assert(!scout_occupancy_poll(&table,SCOUT_OCCUPANCY_TTL_US+200000,capture,&listener));

    memset(&table,0,sizeof(table));
    listener = (listener_t){0};
    scout_occupancy_observe(&table,5806,SCOUT_OCCUPANCY_ANALOG,0,0);
    scout_occupancy_observe(&table,5806,SCOUT_OCCUPANCY_DIGITAL,0,0);
    scout_occupancy_observe(&table,5806,SCOUT_OCCUPANCY_DIGITAL,1,1);
    assert(scout_occupancy_poll(&table,1,capture,&listener));
    assert(!scout_occupancy_poll(&table,SCOUT_OCCUPANCY_GAP_US+1,capture,&listener));
    assert(listener.count == 1); /* exact-frequency dedup across detector types */

    memset(&table,0,sizeof(table));
    listener = (listener_t){0};
    scout_occupancy_observe(&table,5800,SCOUT_OCCUPANCY_DIGITAL,1,0);
    scout_occupancy_observe(&table,5800,SCOUT_OCCUPANCY_DIGITAL,3,1);
    assert(!scout_occupancy_poll(&table,1,capture,&listener));
    scout_occupancy_observe(&table,5800,SCOUT_OCCUPANCY_DIGITAL,4,2);
    assert(scout_occupancy_poll(&table,2,capture,&listener));
    scout_occupancy_observe(&table,5800,SCOUT_OCCUPANCY_DIGITAL,5,SCOUT_OCCUPANCY_TTL_US+2);
    assert(!scout_occupancy_poll(&table,SCOUT_OCCUPANCY_TTL_US+2,capture,&listener));
    /* An expired frequency needs two fresh confirmations, even after slot reuse. */

    memset(&table,0,sizeof(table));
    listener = (listener_t){0};
    for (unsigned i = 0; i < SCOUT_OCCUPANCY_CAPACITY; ++i)
        scout_occupancy_observe(&table,(uint16_t)(5370+17*i),SCOUT_OCCUPANCY_ANALOG,0,0);
    scout_occupancy_observe(&table,5940,SCOUT_OCCUPANCY_ANALOG,0,0); /* full: retain existing set */
    for (unsigned i = 0; i < SCOUT_OCCUPANCY_CAPACITY; ++i) {
        assert(scout_occupancy_poll(&table,i*SCOUT_OCCUPANCY_GAP_US,capture,&listener));
        assert(listener.mhz[i] == 5370+17*i);
    }
    assert(listener.count == SCOUT_OCCUPANCY_CAPACITY);
    scout_occupancy_observe(&table,5940,SCOUT_OCCUPANCY_ANALOG,0,SCOUT_OCCUPANCY_TTL_US);
    assert(scout_occupancy_poll(&table,SCOUT_OCCUPANCY_TTL_US,capture,&listener));
    assert(listener.mhz[listener.count-1] == 5940);
    /* Logger contract: a live frequency repeats well inside 3 s, and a lost one goes quiet
     * within the TTL, so "no frame for 3 s" means gone. Evidence every 500 ms until 5 s. */
    memset(&table,0,sizeof(table));
    listener = (listener_t){0};
    int64_t last = -1, widest = 0;
    for (int64_t now = 0; now < 12000000; now += 10000) {
        if (now <= 5000000 && now % 500000 == 0) scout_occupancy_observe(&table,5880,SCOUT_OCCUPANCY_ANALOG,0,now);
        const unsigned before = listener.count;
        (void)scout_occupancy_poll(&table,now,capture,&listener);
        if (listener.count != before) { if (last >= 0 && now - last > widest) widest = now - last; last = now; }
        if (listener.count == 15) listener.count = 0;   /* reuse the capture buffer */
    }
    assert(widest <= SCOUT_OCCUPANCY_REFRESH_US + SCOUT_OCCUPANCY_GAP_US && widest < 3000000);
    assert(last > 5000000 && last < 5000000 + SCOUT_OCCUPANCY_TTL_US);
    assert(SCOUT_OCCUPANCY_TTL_US <= 2000000 && SCOUT_OCCUPANCY_REFRESH_US <= 1000000);
    /* Manual log: LOG starts on a lock only; a short sync drop keeps it; LOG, another channel or 3 s off stop it. */
    scout_manual_log_t manual = {0};
    assert(!scout_manual_log_press(&manual,0,0) && !manual.mhz && !manual.forget);
    assert(!scout_manual_log_step(&manual,5806,0));                        /* locked but not pressed: nothing */
    assert(scout_manual_log_press(&manual,5806,1000000) && manual.mhz == 5806);
    assert(scout_manual_log_step(&manual,5806,1500000) == 5806);
    assert(scout_manual_log_step(&manual,5808,1600000) == 5806);           /* same channel, nearby reading */
    assert(!scout_manual_log_step(&manual,0,1600000+SCOUT_MANUAL_LOG_GRACE_US-1) && manual.mhz == 5806);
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
    scout_occupancy_observe(&table,5806,SCOUT_OCCUPANCY_ANALOG,0,0);
    scout_occupancy_observe(&table,5880,SCOUT_OCCUPANCY_ANALOG,0,0);
    scout_occupancy_forget(&table,5805);
    assert(scout_occupancy_poll(&table,0,capture,&listener) && listener.mhz[0] == 5880);
    assert(!scout_occupancy_poll(&table,SCOUT_OCCUPANCY_GAP_US,capture,&listener));
    puts("PASS: SmartAudio spec vectors, R5 framing, digital confirmation, freshness, alias dedup, pacing, backpressure, bounded occupancy, 3 s logger contract and Manual LOG");
    return 0;
}
