/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../main/families/c5_c6_c61/scout_indicator.h"
#include "../../main/common/button_gesture.h"
#undef SCOUT_RUST_CORE   /* the radio half needs ESP-IDF */
#include "../../main/families/c5_c6_c61/scout_zero.h"
#include "../../main/families/c5_c6_c61/scout_saver.h"
#include "cyd_turn.h"
#include "cyd_border_layout.h"

/* Runs a press pattern (down, up, down ... in ms) and returns the actions seen, one digit each. */
static unsigned presses(const unsigned *ms, unsigned n) {
    gesture_t g = {0};
    unsigned seen = 0;
    int64_t now = 1000;
    for (unsigned i = 0; i < n; i++)
        for (unsigned t = 0; t < ms[i]; t += 10, now += 10000) {
            const unsigned action = gesture_step(&g, !(i & 1), now);
            if (action) seen = seen * 10 + action;
        }
    return seen;
}
static void test_gesture(void) {
    const unsigned one[] = {100,600}, two[] = {100,200,100,600}, hold[] = {1200,600}, bounce[] = {10,600};
    const unsigned slow[] = {100,500,100,600}, then_hold[] = {100,200,1200,600}, triple[] = {100,200,100,200,100,600};
    assert(presses(one,2) == GESTURE_PRESS && presses(two,4) == GESTURE_DOUBLE);
    assert(presses(hold,2) == GESTURE_HOLD && presses(bounce,2) == GESTURE_NONE);
    assert(presses(slow,4) == GESTURE_PRESS * 10 + GESTURE_PRESS);
    assert(presses(then_hold,4) == GESTURE_HOLD && presses(triple,6) == GESTURE_TRIPLE);
    const unsigned four[] = {100,200,100,200,100,200,100,600};
    assert(presses(four,8) == GESTURE_TRIPLE * 10 + GESTURE_PRESS);
}

static void test_halo(void) {
    assert(cyd_turn_mask(0x1e010305u) == 15);
    assert(cyd_turn_mask(0x00010305u) == 7);   /* a lost signal drops out of the current pulse */
    assert(cyd_turn_mask(0) == 0);
    assert(cyd_border_slot(1, CYD_EDGE_RIGHT, 239, 240) == 0);
    assert(cyd_border_slot(2, CYD_EDGE_TOP, 119, 240) == 0);
    assert(cyd_border_slot(2, CYD_EDGE_TOP, 120, 240) == 1);
    assert(cyd_border_slot(2, CYD_EDGE_LEFT, 0, 240) == 0);
    assert(cyd_border_slot(2, CYD_EDGE_RIGHT, 239, 240) == 1);
    assert(cyd_border_slot(3, CYD_EDGE_TOP, 239, 240) == 0);
    assert(cyd_border_slot(3, CYD_EDGE_BOTTOM, 119, 240) == 1);
    assert(cyd_border_slot(3, CYD_EDGE_BOTTOM, 120, 240) == 2);
    for (unsigned edge = CYD_EDGE_TOP; edge <= CYD_EDGE_LEFT; edge++)
        assert(cyd_border_slot(4, edge, 0, 240) == edge);
}

static void test_turns(void) {
    cyd_turn_t turn = {0};
    const uint32_t analog = 10, digital = 1u << 8, rid = 30u << 24;
    assert(!cyd_turn_step(&turn,0,5) && !turn.kind);
    assert(cyd_turn_step(&turn,analog,1000) && turn.kind == 1);
    /* One signal keeps its colour and does not flash extra. */
    for (int64_t t = 1000; t < 5000000; t += 8333) assert(!cyd_turn_step(&turn,analog,t) && turn.kind == 1);
    /* Three signals: each gets the same time, in order, and starts with a flash. */
    unsigned order = 0, starts = 0, ticks[5] = {0};
    turn = (cyd_turn_t){0};
    for (int64_t t = 10000000; t < 10000000 + 9 * CYD_TURN_US; t += 1000) {
        if (cyd_turn_step(&turn,analog|digital|rid,t)) { order = order * 10 + turn.kind; starts++; }
        ticks[turn.kind]++;
    }
    assert(starts == 9 && order == 124124124 && ticks[1] == ticks[2] && ticks[2] == ticks[4] && !ticks[3] && !ticks[0]);
    /* The current signal ends: the next one takes over at once. */
    assert(turn.kind == 4 && cyd_turn_step(&turn,analog,turn.since + 1) && turn.kind == 1);
    assert(!cyd_turn_step(&turn,0,turn.since + 1) && !turn.kind);
}

static void test_zero(void) {
    const int64_t now = 100;
    assert(!scout_friendly(CYD_SIGNAL_ANALOG,5800,SCOUT_LEVEL_LIKELY,now));
    scout_zero.until = 200;
    assert(scout_friendly(CYD_SIGNAL_ANALOG,5800,SCOUT_LEVEL_LIKELY,now));
    assert(scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_LIKELY,now) && scout_zero.count == 1);   /* same broadcast */
    assert(scout_friendly(CYD_SIGNAL_DIGITAL,5745,SCOUT_LEVEL_CLOSE,now));
    assert(scout_friendly(CYD_SIGNAL_CONTROL,1,SCOUT_LEVEL_LIKELY,now) && scout_zero.count == 3);
    scout_zero.until = 0;
    /* Friendly stays quiet, a different channel, type or link does not. */
    assert(scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_CLOSE,now) && !scout_friendly(CYD_SIGNAL_ANALOG,5843,SCOUT_LEVEL_LIKELY,now));
    assert(scout_friendly(CYD_SIGNAL_DIGITAL,5755,SCOUT_LEVEL_CLOSE,now) && !scout_friendly(CYD_SIGNAL_DIGITAL,5800,SCOUT_LEVEL_CLOSE,now));
    assert(scout_friendly(CYD_SIGNAL_CONTROL,1,SCOUT_LEVEL_LIKELY,now) && !scout_friendly(CYD_SIGNAL_CONTROL,2,SCOUT_LEVEL_LIKELY,now));
    assert(scout_friendly_analog_near(5820,now) && !scout_friendly_analog_near(5830,now));
    /* Right up close counts again, unless it was that close when zeroed. */
    assert(!scout_friendly(CYD_SIGNAL_DIGITAL,5745,SCOUT_LEVEL_IMMINENT,now));
    scout_zero_add(&scout_zero,CYD_SIGNAL_DIGITAL,5745,SCOUT_LEVEL_IMMINENT);
    assert(scout_zero.count == 3 && scout_friendly(CYD_SIGNAL_DIGITAL,5745,SCOUT_LEVEL_IMMINENT,now));
    /* Remote ID is per aircraft: a second drone is not covered by the first. */
    scout_rid_entry_t drones[SCOUT_RID_CAPACITY] = {{.packet={.rssi=-80,.report={.id="FRIEND"}},.seen=50},
                                                    {.packet={.rssi=-80,.report={.id="OTHER"}},.seen=50}};
    assert(scout_rid_wanted_count(drones,now) == 2);
    scout_zero_add(&scout_zero,CYD_SIGNAL_REMOTE_ID,scout_rid_key(&drones[0].packet),SCOUT_LEVEL_LIKELY);
    assert(scout_rid_wanted_count(drones,now) == 1 && !scout_rid_wanted(&drones[0],now));
    /* A full list stops learning and stays in bounds. */
    for (unsigned i = 0; i < 100; i++) scout_zero_add(&scout_zero,CYD_SIGNAL_ANALOG,1000 + i * 50,SCOUT_LEVEL_LIKELY);
    assert(scout_zero.count == SCOUT_ZERO_CAPACITY);
}
/* Signal mute: timed Zero entries that step 10 min > 1 h > until restart > off. */
static void test_hush(void) {
    scout_zero = (scout_zero_t){0};
    const int64_t t0 = 50 * 1000000LL;
    scout_zero_add(&scout_zero,CYD_SIGNAL_CONTROL,1,SCOUT_LEVEL_LIKELY);   /* a Zero friend */
    assert(scout_hush_add(&scout_zero,CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_LIKELY,t0));
    assert(!scout_hush_add(&scout_zero,CYD_SIGNAL_ANALOG,5800,SCOUT_LEVEL_LIKELY,t0));   /* same broadcast */
    assert(!scout_hush_add(&scout_zero,CYD_SIGNAL_CONTROL,1,SCOUT_LEVEL_LIKELY,t0));      /* already a friend */
    assert(scout_hush_count(&scout_zero,t0) == 1 && scout_zero.hush == SCOUT_HUSH_10_MIN);
    /* Quiet for 10 minutes, nearby channels too, and it comes back afterwards. */
    assert(scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_CLOSE,t0 + 599 * 1000000LL));
    assert(scout_friendly_analog_near(5820,t0) && !scout_friendly_analog_near(5820,t0 + 601 * 1000000LL));
    assert(!scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_CLOSE,t0 + 601 * 1000000LL));
    assert(!scout_friendly(CYD_SIGNAL_ANALOG,5880,SCOUT_LEVEL_LIKELY,t0));   /* other signals still alert */
    /* Like Zero, right up close alerts again. */
    assert(!scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_IMMINENT,t0));
    /* Stepping: one hour, then until restart, then off; the friend is untouched throughout. */
    assert(scout_hush_next(&scout_zero,t0) == SCOUT_HUSH_HOUR);
    assert(scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_LIKELY,t0 + 3599 * 1000000LL));
    assert(!scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_LIKELY,t0 + 3601 * 1000000LL));
    assert(scout_hush_next(&scout_zero,t0) == SCOUT_HUSH_RESTART);
    assert(scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_LIKELY,t0 + 1000000000LL * 1000));
    assert(scout_hush_next(&scout_zero,t0) == SCOUT_HUSH_OFF && scout_zero.count == 1);
    assert(!scout_friendly(CYD_SIGNAL_ANALOG,5806,SCOUT_LEVEL_LIKELY,t0) && scout_friendly(CYD_SIGNAL_CONTROL,1,SCOUT_LEVEL_LIKELY,t0));
    /* Expired mutes give their slots back. */
    scout_zero = (scout_zero_t){0};
    for (unsigned i = 0; i < SCOUT_ZERO_CAPACITY; i++) assert(scout_hush_add(&scout_zero,CYD_SIGNAL_ANALOG,1000 + i * 50,SCOUT_LEVEL_LIKELY,t0));
    assert(!scout_hush_add(&scout_zero,CYD_SIGNAL_ANALOG,9000,SCOUT_LEVEL_LIKELY,t0));
    assert(scout_hush_add(&scout_zero,CYD_SIGNAL_ANALOG,9000,SCOUT_LEVEL_LIKELY,t0 + 601 * 1000000LL) && scout_zero.count == 1);
    scout_zero = (scout_zero_t){0};
}

/* Remote ID from a randomized address, with no ID yet, cannot become a Zero friend. */
static void test_random_address(void) {
    scout_zero = (scout_zero_t){0};
    scout_rid_entry_t drone = {.packet={.source={0x02,1,2,3,4,5},.rssi=-80},.seen=50};
    scout_zero.until = 200;
    assert(!scout_rid_wanted(&drone,100) && scout_zero.count == 0);   /* quiet while listening, not learned */
    scout_zero.until = 0;
    assert(scout_rid_wanted(&drone,100));
    drone.packet.source[0] = 0x60;   /* a fixed (universally administered) address is remembered */
    scout_zero.until = 200;
    assert(!scout_rid_wanted(&drone,100) && scout_zero.count == 1);
    scout_zero.until = 0;
    assert(!scout_rid_wanted(&drone,100));
    scout_zero = (scout_zero_t){0};
}

/* Mute keeps what is seen; Stealth keeps only what is felt; neither turns on what is off. */
static void test_outputs(void) {
    const scout_outputs_t all = {true, true, true, true, true}, none = {0};
    scout_outputs_t o = scout_outputs(all, false, false);
    assert(o.voice && o.clicks && o.flash && o.led && o.vibrate);
    o = scout_outputs(all, true, false);
    assert(!o.voice && !o.clicks && o.flash && o.led && !o.vibrate);
    o = scout_outputs(all, false, true);
    assert(!o.voice && !o.clicks && !o.flash && !o.led && o.vibrate);
    o = scout_outputs(all, true, true);
    assert(!o.voice && !o.clicks && !o.flash && !o.led && !o.vibrate);
    o = scout_outputs(none, false, true);
    assert(!o.voice && !o.clicks && !o.flash && !o.led && !o.vibrate);
}

static void test_saver(void) {
    assert(saver_wake_on_detection(true, true, false, true));
    assert(!saver_wake_on_detection(false, true, false, true));
    assert(!saver_wake_on_detection(true, false, false, true));
    assert(!saver_wake_on_detection(true, true, true, true));
    assert(!saver_wake_on_detection(true, true, false, false));
    assert(saver_screen(SAVER_OFF, 10 * SAVER_DARK_US) == SCREEN_FULL);
    assert(saver_screen(SAVER_SCREEN, SAVER_DIM_US - 1) == SCREEN_FULL);
    assert(saver_screen(SAVER_SCREEN, SAVER_DIM_US) == SCREEN_DIM);
    assert(saver_screen(SAVER_MAX, SAVER_DARK_US - 1) == SCREEN_DIM);
    assert(saver_screen(SAVER_MAX, SAVER_DARK_US) == SCREEN_OFF);
    /* Touch-board timeout is independent of the radio saver. */
    assert(saver_touch_screen(SAVER_OFF, 30, SAVER_DIM_US - 1) == SCREEN_FULL);
    assert(saver_touch_screen(SAVER_OFF, 30, SAVER_DIM_US) == SCREEN_OFF);
    assert(saver_touch_screen(SAVER_SCREEN, 60, SAVER_DIM_US) == SCREEN_DIM);
    assert(saver_touch_screen(SAVER_SCREEN, 60, 60000000) == SCREEN_OFF);
    assert(saver_touch_screen(SAVER_MAX, 0, 300000000) == SCREEN_FULL);
    const int64_t now = 100000000;
    assert(saver_may_rest(SAVER_MAX, now, 0, false));
    assert(!saver_may_rest(SAVER_SCREEN, now, 0, false) && !saver_may_rest(SAVER_OFF, now, 0, false));
    assert(!saver_may_rest(SAVER_MAX, now, 0, true));                        /* Zero is learning */
    assert(!saver_may_rest(SAVER_MAX, now, now - SAVER_TRACK_US + 1, false)); /* a signal is being followed */
    assert(saver_may_rest(SAVER_MAX, now, now - SAVER_TRACK_US, false));
}

static void test_touch_lift(void) {
    touch_lift_t t = {0};
    /* The CYD capture: a swipe whose contact drops for 20 ms twice stays one touch. */
    assert(touch_lift_step(&t, true, 1000000));
    assert(touch_lift_step(&t, false, 1010000));
    assert(touch_lift_step(&t, false, 1030000));
    assert(touch_lift_step(&t, true, 1040000));
    assert(touch_lift_step(&t, false, 1050000));
    assert(touch_lift_step(&t, true, 1070000));
    /* A real lift ends it once contact has been gone TOUCH_LIFT_US. */
    assert(touch_lift_step(&t, false, 1100000));
    assert(touch_lift_step(&t, false, 1100000 + TOUCH_LIFT_US - 1));
    assert(!touch_lift_step(&t, false, 1100000 + TOUCH_LIFT_US));
    assert(!touch_lift_step(&t, false, 2000000));
    /* A lift at time 0 still counts. */
    touch_lift_t z = {0};
    assert(touch_lift_step(&z, true, 0) && touch_lift_step(&z, false, 0) && !touch_lift_step(&z, false, TOUCH_LIFT_US));
}

static void test_friend(void) {
    scout_zero_t z = {0};
    /* A hold on a warning card: the signal becomes a friend, a second hold on the same signal adds nothing. */
    assert(scout_friend_add(&z, CYD_SIGNAL_ANALOG, 5809, SCOUT_LEVEL_LIKELY));
    assert(!scout_friend_add(&z, CYD_SIGNAL_ANALOG, 5805, SCOUT_LEVEL_LIKELY));   /* same transmitter, next channel */
    assert(z.count == 1 && !z.entry[0].until);
    /* A signal mute on a signal turns into a friend instead of a second entry. */
    assert(scout_hush_add(&z, CYD_SIGNAL_DIGITAL, 5740, SCOUT_LEVEL_LIKELY, 1000000));
    assert(z.entry[1].until);
    assert(scout_friend_add(&z, CYD_SIGNAL_DIGITAL, 5745, SCOUT_LEVEL_LIKELY));
    assert(z.count == 2 && !z.entry[1].until);
    assert(scout_friend_add(&z, CYD_SIGNAL_CONTROL, 1, SCOUT_LEVEL_LIKELY));
    /* A hold on an empty card forgets only that kind. */
    assert(scout_zero_forget(&z, CYD_SIGNAL_ANALOG) == 1);
    assert(z.count == 2 && z.entry[0].kind == CYD_SIGNAL_DIGITAL && z.entry[1].kind == CYD_SIGNAL_CONTROL);
    assert(scout_zero_forget(&z, CYD_SIGNAL_ANALOG) == 0);
}

#define WIRE(r,g,b) ((uint16_t)(((((r)&0xF8)<<8|((g)&0xFC)<<3|(b)>>3)>>8) | (((((r)&0xF8)<<8|((g)&0xFC)<<3|(b)>>3)&0xFF)<<8)))
static void test_tint(void) {
    const uint16_t bg = WIRE(10,14,20), yellow = WIRE(255,210,0);
    assert(scout_tint(bg, yellow, 0) == bg);
    assert(scout_tint(bg, yellow, 255) == yellow);
    /* Half way lands half way per channel, in the panel's byte order (the bug: a raw shift of the
     * swapped value turned yellow into a dark muddy colour). */
    const uint16_t half = scout_tint(WIRE(0,0,0), WIRE(248,252,248), 128), v = (uint16_t)(half >> 8 | half << 8);
    assert((v >> 11) == 15 && ((v >> 5) & 63) == 31 && (v & 31) == 15);
}
static void test_threat_text(void) {
    char t[32];
    scout_threat_text(t, sizeof(t), 1, 5806, 2); assert(!strcmp(t, "VIDEO 5806  LIKELY"));
    scout_threat_text(t, sizeof(t), 3, 2, 3);    assert(!strcmp(t, "DJI LINK  CLOSE"));
    scout_threat_text(t, sizeof(t), 4, 2, 4);    assert(!strcmp(t, "REMOTE ID x2  IMMINENT"));
    scout_threat_text(t, sizeof(t), 1, 5806, 0); assert(!t[0]);
}

static void test_presets(void) {
    const scout_alert_setup_t all = {true, true, true, true, true, 1, 1, 1, 1};
    for (unsigned p = 0; p < SCOUT_PRESETS; p++) assert(scout_preset_match(scout_preset(p), all) == p);
    scout_alert_setup_t s = scout_preset(SCOUT_PRESET_NORMAL);
    assert(s.voice && s.clicks && s.flash && s.led && !s.stealth && s.vibe == 1);
    s = scout_preset(SCOUT_PRESET_QUIET);
    assert(!s.voice && !s.clicks && s.flash && s.led && s.vibe == 1);
    s = scout_preset(SCOUT_PRESET_LOUD);
    assert(s.repeat == 1 && s.volume == 2 && s.sensitivity == 2);
    s.volume = 0;                                   /* changed in Advanced */
    assert(scout_preset_match(s, all) == SCOUT_PRESET_CUSTOM);
    s.stealth = true;                               /* Stealth wins over what is under it */
    assert(scout_preset_match(s, all) == SCOUT_PRESET_STEALTH);
    /* A board without speaker, buzzer or motor: Normal and Quiet look the same there, Normal is shown. */
    const scout_alert_setup_t bare = {.flash = true, .led = true};
    assert(scout_preset_match(scout_preset(SCOUT_PRESET_QUIET), bare) == SCOUT_PRESET_NORMAL);
    s = scout_preset(SCOUT_PRESET_NORMAL); s.voice = false;   /* the speaker failed: voice was stored off */
    assert(scout_preset_match(s, bare) == SCOUT_PRESET_NORMAL);
}

static void test_analog_loss(void) {
    const int64_t at = 10000000;
    assert(!scout_analog_live(0, at));
    assert(!scout_analog_live(at, at - 1));
    assert(scout_analog_live(at, at));
    assert(scout_analog_live(at, at + SCOUT_ANALOG_LIVE_US - 1));
    assert(!scout_analog_live(at, at + SCOUT_ANALOG_LIVE_US));
    assert(!scout_analog_live(at, at + 5000000));   /* a held channel cannot keep the warning alive */
    assert(scout_analog_live(at + 5000000, at + 5000000));   /* fresh sync resumes it */
}

int main(void) {
    test_analog_loss();
    test_presets();
    test_touch_lift();
    test_tint();
    test_threat_text();
    test_friend();
    test_saver();
    assert(!scout_indicator_rate(false,3000,0));
    assert(!scout_indicator_rate(true,3000,5000001));
    assert(!scout_indicator_rate(true,3000,-1));
    assert(scout_indicator_rate(true,-9000,0)==1);
    assert(scout_indicator_rate(true,300,0)==1);
    assert(scout_indicator_rate(true,3000,0)==30);
    assert(scout_indicator_rate(true,90000,0)==30);
    unsigned last=0;
    for(int db=-100;db<=4000;db++) {
        unsigned hz=scout_indicator_rate(true,db,5000000);
        assert(hz>=last && hz>=1 && hz<=30);last=hz;
    }
    test_gesture();
    test_turns();
    test_halo();
    test_zero();
    test_hush();
    test_outputs();
    test_random_address();
    puts("PASS: relative LED scale, bounds and stale gating; button gestures; colour turns; Zero; battery saver");
}
