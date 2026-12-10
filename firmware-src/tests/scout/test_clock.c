/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _CRT_SECURE_NO_WARNINGS
#include <assert.h>
#include "../../main/common/wall_clock.h"

int main(void) {
    char text[32], brief[24];
    /* 2026-12-10 22:28:37 UTC. */
    const uint32_t utc = 1796941717u;
    clock_date_t d = clock_date(utc);
    assert(d.year == 2026 && d.month == 12 && d.day == 10 && d.hour == 22 && d.minute == 28 && d.second == 37);
    assert(clock_seconds(&d) == utc);
    for (uint32_t day = CLOCK_EARLIEST / 86400; day < CLOCK_LATEST / 86400; day++) {   /* every date, leap years included */
        d = clock_date(day * 86400 + 86399);
        assert(clock_seconds(&d) == day * 86400 + 86399);
    }
    d = clock_date(1835395200u);
    assert(d.year == 2028 && d.month == 2 && d.day == 29);

    wall_clock_t c = {0};
    clock_boot(&c, 7);
    assert(!clock_at(&c, 7, 100) && !clock_at(&c, 0, 100));
    clock_set(&c, utc, 600);
    c.zone_minutes = -300;
    assert(clock_at(&c, 7, 600) == utc && clock_at(&c, 7, 100) == utc - 500);   /* logged before the clock was set */
    clock_text(&c, utc, text);
    assert(!strcmp(text, "2026-12-10 17:28:37"));
    clock_short_text(&c, utc, utc + 60, brief);
    assert(!strcmp(brief, "17:28:37"));
    clock_short_text(&c, utc, utc + 86400, brief);
    assert(!strcmp(brief, "Dec 10 17:28"));
    clock_short_text(&c, utc, utc + 7 * 3600, brief);   /* past local midnight, not UTC midnight */
    assert(!strcmp(brief, "Dec 10 17:28"));
    clock_iso(&c, utc, text);
    assert(!strcmp(text, "2026-12-10T17:28:37-05:00"));
    c.zone_minutes = 345;
    clock_iso(&c, utc, text);
    assert(!strcmp(text, "2026-12-11T04:13:37+05:45"));
    clock_iso(&c, 0, text);
    assert(!text[0]);

    /* Later boots keep the earlier one's times; one without a clock stays unknown. */
    clock_boot(&c, 8);
    assert(clock_at(&c, 7, 600) == utc && !clock_at(&c, 8, 5));
    clock_boot(&c, 9);
    clock_set(&c, utc + 9000, 10);
    clock_set(&c, utc + 9005, 10);   /* corrected: still one record per boot */
    assert(clock_at(&c, 9, 10) == utc + 9005 && clock_at(&c, 7, 600) == utc && !clock_at(&c, 8, 5) && !c.runs[2].began);
    /* A reused boot number must not inherit old times. */
    clock_boot(&c, 9);
    assert(!clock_at(&c, 9, 10) && clock_at(&c, 7, 600) == utc);
    /* The table keeps the newest boots. */
    for (uint32_t run = 10; run < 60; run++) { clock_boot(&c, run); clock_set(&c, utc + run, 0); }
    assert(clock_at(&c, 59, 0) == utc + 59 && clock_at(&c, 28, 0) == utc + 28 && !clock_at(&c, 27, 0));

    uint32_t seconds = 0;
    int32_t zone = 0;
    assert(clock_command("TIME 1796941717 -300", &seconds, &zone) && seconds == utc && zone == -300);
    assert(!clock_command("TIME", &seconds, &zone) && !clock_command("TIME 5 0", &seconds, &zone) &&
           !clock_command("TIME 1796941717", &seconds, &zone) && !clock_command("TIME 1796941717 900", &seconds, &zone) &&
           !clock_command("TIME 1796941717 0 x", &seconds, &zone) && !clock_command("TIME?", &seconds, &zone));

    uint8_t r[7];
    clock_to_rtc(utc, r);
    const uint8_t expected[7] = {0x37, 0x28, 0x22, 0x10, 4, 0x12, 0x26};   /* a Thursday */
    assert(!memcmp(r, expected, 7) && clock_from_rtc(r) == utc);
    r[0] |= 0x80;
    assert(!clock_from_rtc(r));   /* the chip lost power */
    const uint8_t fresh[7] = {0, 0, 0, 1, 6, 1, 0};
    assert(!clock_from_rtc(fresh));
    puts("PASS: dates, time zones, back-dated log times, boot history, USB command and clock chip registers");
}