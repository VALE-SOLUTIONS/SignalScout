/* SPDX-License-Identifier: GPL-3.0-or-later
 * Real time for the Signal Log. The log stores a boot number and seconds since that boot; this keeps when
 * each boot began, so setting the clock also dates what the same boot logged before it. Kept free of IDF
 * calls so the host tests can run it. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define CLOCK_EARLIEST 1767225600u   /* 2026-01-01: anything before is not a real setting */
#define CLOCK_LATEST 4102444800u     /* 2100-01-01 */
#define CLOCK_RUNS 32
typedef struct { uint32_t run, began; } clock_run_t;   /* began: UTC seconds (Unix) at that boot */
typedef struct {
    uint32_t run;                    /* the current boot */
    int32_t zone_minutes;            /* local time = UTC + this */
    clock_run_t runs[CLOCK_RUNS];    /* newest first; began 0 = empty */
} wall_clock_t;
typedef struct { int year, month, day, hour, minute, second; } clock_date_t;

static inline bool clock_plausible(uint32_t utc) { return utc >= CLOCK_EARLIEST && utc < CLOCK_LATEST; }

static inline uint32_t clock_began(const wall_clock_t *c, uint32_t run) {
    for (unsigned i = 0; i < CLOCK_RUNS; i++) if (c->runs[i].began && c->runs[i].run == run) return c->runs[i].began;
    return 0;
}
/* UTC of a moment in a boot, 0 = not known. */
static inline uint32_t clock_at(const wall_clock_t *c, uint32_t run, uint32_t seconds) {
    const uint32_t began = run ? clock_began(c, run) : 0;
    return began ? began + seconds : 0;
}
static inline void clock_set(wall_clock_t *c, uint32_t utc, uint32_t uptime_seconds) {
    unsigned i = 0;
    while (i < CLOCK_RUNS - 1 && c->runs[i].began && c->runs[i].run != c->run) i++;
    memmove(c->runs + 1, c->runs, i * sizeof(c->runs[0]));
    c->runs[0] = (clock_run_t){c->run, utc - uptime_seconds};
}
/* A new boot. Its number may have been used before if nothing was logged then. */
static inline void clock_boot(wall_clock_t *c, uint32_t run) {
    c->run = run;
    unsigned kept = 0;
    for (unsigned i = 0; i < CLOCK_RUNS; i++)
        if (c->runs[i].began && c->runs[i].run < run) c->runs[kept++] = c->runs[i];
    memset(c->runs + kept, 0, (CLOCK_RUNS - kept) * sizeof(c->runs[0]));
}

/* Days since 1970-01-01 and back, proleptic Gregorian (Howard Hinnant's algorithms, public domain). */
static inline int32_t clock_days(int year, int month, int day) {
    year -= month <= 2;
    const int era = year / 400, yoe = year - era * 400;
    const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
static inline clock_date_t clock_date(uint32_t seconds) {
    const int32_t z = (int32_t)(seconds / 86400) + 719468, era = z / 146097, doe = z - era * 146097;
    const int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int32_t mp = (5 * doy + 2) / 153, month = mp + (mp < 10 ? 3 : -9);
    const uint32_t rest = seconds % 86400;
    return (clock_date_t){yoe + era * 400 + (month <= 2), month, doy - (153 * mp + 2) / 5 + 1,
                          (int)(rest / 3600), (int)(rest / 60 % 60), (int)(rest % 60)};
}
static inline uint32_t clock_seconds(const clock_date_t *d) {
    return (uint32_t)clock_days(d->year, d->month, d->day) * 86400u + (uint32_t)(d->hour * 3600 + d->minute * 60 + d->second);
}
static inline uint32_t clock_local(const wall_clock_t *c, uint32_t utc) { return utc + (uint32_t)(c->zone_minutes * 60); }

/* "2026-12-10 14:32:05", local. */
static inline void clock_text(const wall_clock_t *c, uint32_t utc, char out[32]) {
    const clock_date_t d = clock_date(clock_local(c, utc));
    snprintf(out, 32, "%04u-%02u-%02u %02u:%02u:%02u", (unsigned)d.year % 10000, (unsigned)d.month % 100, (unsigned)d.day % 100,
             (unsigned)d.hour % 100, (unsigned)d.minute % 100, (unsigned)d.second % 100);
}
/* For a list: the time today, the date and time otherwise. */
static inline void clock_short_text(const wall_clock_t *c, uint32_t utc, uint32_t utc_now, char out[24]) {
    static const char *const months[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    const clock_date_t d = clock_date(clock_local(c, utc));
    if (utc_now && clock_local(c, utc) / 86400 == clock_local(c, utc_now) / 86400)
        snprintf(out, 24, "%02u:%02u:%02u", (unsigned)d.hour % 100, (unsigned)d.minute % 100, (unsigned)d.second % 100);
    else snprintf(out, 24, "%s %u %02u:%02u", months[(unsigned)(d.month - 1) % 12], (unsigned)d.day % 100, (unsigned)d.hour % 100, (unsigned)d.minute % 100);
}
/* ISO 8601 with the offset, for the CSV; empty when the time is not known. */
static inline void clock_iso(const wall_clock_t *c, uint32_t utc, char out[32]) {
    out[0] = '\0';
    if (!utc) return;
    const clock_date_t d = clock_date(clock_local(c, utc));
    const unsigned zone = (unsigned)(c->zone_minutes < 0 ? -c->zone_minutes : c->zone_minutes);
    snprintf(out, 32, "%04u-%02u-%02uT%02u:%02u:%02u%c%02u:%02u", (unsigned)d.year % 10000, (unsigned)d.month % 100, (unsigned)d.day % 100,
             (unsigned)d.hour % 100, (unsigned)d.minute % 100, (unsigned)d.second % 100, c->zone_minutes < 0 ? '-' : '+',
             zone / 60 % 100, zone % 60);
}

/* "TIME <UTC seconds> <zone minutes>" from the web page's Set clock button. */
static inline bool clock_command(const char *line, uint32_t *utc, int32_t *zone) {
    unsigned long seconds;
    int minutes;
    char extra;
    if (sscanf(line, "TIME %lu %d %c", &seconds, &minutes, &extra) != 2) return false;
    if (seconds > UINT32_MAX || !clock_plausible((uint32_t)seconds) || minutes < -14 * 60 || minutes > 14 * 60) return false;
    *utc = (uint32_t)seconds;
    *zone = minutes;
    return true;
}

/* PCF85063 time registers 0x04..0x0A: BCD seconds (bit 7: the clock stopped), minutes, hours, day, weekday,
 * month, year. Kept in UTC. */
static inline uint32_t clock_from_rtc(const uint8_t r[7]) {
    #define CLOCK_BCD(v) (((v) >> 4) * 10 + ((v) & 15))
    const clock_date_t d = {2000 + CLOCK_BCD(r[6]), CLOCK_BCD(r[5] & 0x1f), CLOCK_BCD(r[3] & 0x3f),
                            CLOCK_BCD(r[2] & 0x3f), CLOCK_BCD(r[1] & 0x7f), CLOCK_BCD(r[0] & 0x7f)};
    #undef CLOCK_BCD
    if (r[0] & 0x80 || d.month < 1 || d.month > 12 || d.day < 1 || d.day > 31 || d.hour > 23 || d.minute > 59 || d.second > 59) return 0;
    const uint32_t utc = clock_seconds(&d);
    return clock_plausible(utc) ? utc : 0;
}
static inline void clock_to_rtc(uint32_t utc, uint8_t r[7]) {
    const clock_date_t d = clock_date(utc);
    const int values[7] = {d.second, d.minute, d.hour, d.day, (int)((utc / 86400 + 4) % 7), d.month, d.year % 100};
    for (unsigned i = 0; i < 7; i++) r[i] = (uint8_t)(values[i] / 10 << 4 | values[i] % 10);
}