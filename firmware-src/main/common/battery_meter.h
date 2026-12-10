/* SPDX-License-Identifier: GPL-3.0-or-later
 * How much is left in a single LiPo cell, and how long it lasts. The charge is counted from the measured
 * current and the cell's mAh, and pulled slowly towards what the voltage says, so neither the sag under
 * load nor the drift of the count builds up. Kept free of IDF calls so the host tests can run it. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define BATTERY_CELL_MOHM 150          /* cell, connector and wires: undoes the sag under load */
#define BATTERY_PULL_S 1800            /* time constant of the voltage correction */
#define BATTERY_AVERAGE_S 600          /* time constant of the recent draw behind "time left" */
#define BATTERY_GAP_US 60000000LL      /* a longer gap between samples is not counted */

/* What is kept across restarts. */
typedef struct {
    uint32_t version;
    int32_t charge_uah;                /* counted charge left; -1 = unknown */
    uint32_t capacity_mah;
    uint32_t run_s, run_uah;           /* on battery since the last charge */
    uint32_t total_s, total_mah, total_part_uah;   /* since the history was reset */
} battery_history_t;
#define BATTERY_HISTORY_VERSION 1

typedef struct {
    battery_history_t kept;
    int64_t last_at;
    int64_t part_us;                   /* less than a second not yet added to the times */
    int64_t flow_ua_us;                /* less than a uAh not yet added to the charge */
    int32_t average_ua;                /* recent draw; 0 = none measured yet */
    int mv, ma;                        /* the latest sample; ma < 0 = discharging */
    bool settled, charging;            /* settled: the charge has been checked against the voltage */
} battery_meter_t;

/* Open-circuit voltage to charge, 0.1 %, for a typical 4.2 V LiPo at rest. */
static inline int battery_voltage_permille(int mv) {
    static const int16_t curve[][2] = {{3270,0},{3610,50},{3690,100},{3710,150},{3730,200},{3750,250},{3770,300},
        {3790,350},{3800,400},{3820,450},{3840,500},{3850,550},{3870,600},{3910,650},{3950,700},{3980,750},
        {4020,800},{4080,850},{4110,900},{4150,950},{4200,1000}};
    const unsigned n = sizeof(curve) / sizeof(curve[0]);
    if (mv <= curve[0][0]) return 0;
    for (unsigned i = 1; i < n; i++)
        if (mv < curve[i][0])
            return curve[i-1][1] + (mv - curve[i-1][0]) * (curve[i][1] - curve[i-1][1]) / (curve[i][0] - curve[i-1][0]);
    return 1000;
}

static inline void battery_reset_history(battery_meter_t *b) {
    b->kept.run_s = b->kept.run_uah = b->kept.total_s = b->kept.total_mah = b->kept.total_part_uah = 0;
}

/* Adopts saved data for a cell of this capacity; another capacity means another cell. */
static inline void battery_begin(battery_meter_t *b, const battery_history_t *saved, unsigned capacity_mah) {
    *b = (battery_meter_t){.kept = {.version = BATTERY_HISTORY_VERSION, .charge_uah = -1, .capacity_mah = capacity_mah}};
    if (saved && saved->version == BATTERY_HISTORY_VERSION && saved->capacity_mah == capacity_mah) b->kept = *saved;
}

/* One sample: terminal voltage and signed current (negative = discharging). */
static inline void battery_sample(battery_meter_t *b, int mv, int ma, int64_t now) {
    battery_history_t *k = &b->kept;
    const int64_t gap = b->last_at ? now - b->last_at : 0;
    const bool counted = gap > 0 && gap <= BATTERY_GAP_US;
    b->last_at = now;
    b->mv = mv;
    b->ma = ma;
    if (ma > 0 && !b->charging) k->run_s = k->run_uah = 0;   /* plugged in: the next run starts fresh */
    b->charging = ma > 0;
    if (counted && ma < 0) {
        const int32_t draw_ua = -ma * 1000;
        b->part_us += gap;
        const uint32_t seconds = (uint32_t)(b->part_us / 1000000);
        b->part_us -= (int64_t)seconds * 1000000;
        k->run_s += seconds;
        k->total_s += seconds;
        const int64_t window = BATTERY_AVERAGE_S * 1000000LL;
        b->average_ua = b->average_ua ? b->average_ua + (int32_t)((draw_ua - b->average_ua) * gap / (window + gap)) : draw_ua;
    }
    int32_t flow = 0;
    if (counted) {
        b->flow_ua_us += (int64_t)ma * 1000 * gap;
        flow = (int32_t)(b->flow_ua_us / 3600000000LL);   /* uA us to uAh */
        b->flow_ua_us -= (int64_t)flow * 3600000000LL;
    }
    if (flow < 0) {
        k->run_uah += (uint32_t)-flow;
        k->total_part_uah += (uint32_t)-flow;
        k->total_mah += k->total_part_uah / 1000;
        k->total_part_uah %= 1000;
    }
    if (!k->capacity_mah) return;

    const int32_t full = (int32_t)k->capacity_mah * 1000;
    const int rest_mv = mv - ma * BATTERY_CELL_MOHM / 1000;
    const int32_t by_voltage = (int32_t)((int64_t)full * battery_voltage_permille(rest_mv) / 1000);
    if (!b->settled) {
        /* A restart keeps the count, unless the voltage clearly disagrees (charged or swapped while off). */
        const int32_t off = k->charge_uah - by_voltage;
        if (k->charge_uah < 0 || off > full / 5 || off < -full / 5) k->charge_uah = by_voltage;
        b->settled = true;
        return;
    }
    if (!counted) return;
    k->charge_uah += flow;
    /* A charger holds the voltage up, so it only counts then once the current has tapered: full. */
    if (ma > 0) {
        if (mv >= 4150 && ma * 20 <= (int)k->capacity_mah) k->charge_uah = full;
    } else {
        const int64_t pull = BATTERY_PULL_S * 1000000LL;
        k->charge_uah += (int32_t)((int64_t)(by_voltage - k->charge_uah) * gap / (pull + gap));
        if (rest_mv <= 3300) k->charge_uah = 0;
    }
    if (k->charge_uah > full) k->charge_uah = full;
    if (k->charge_uah < 0) k->charge_uah = 0;
}

static inline bool battery_known(const battery_meter_t *b) { return b->settled && b->kept.capacity_mah; }
static inline int battery_percent(const battery_meter_t *b) {
    return battery_known(b) ? (int)(((int64_t)b->kept.charge_uah * 100 / b->kept.capacity_mah + 500) / 1000) : -1;
}
/* Minutes left at the recent draw; -1 = not known (yet), or charging. */
static inline int battery_minutes_left(const battery_meter_t *b) {
    if (!battery_known(b) || b->charging || b->average_ua <= 0) return -1;
    return (int)((int64_t)b->kept.charge_uah * 60 / b->average_ua);
}
/* Over the whole history: average draw in mA, and what a full cell lasts at it, in minutes. */
static inline int battery_average_ma(const battery_meter_t *b) {
    const uint64_t uah = (uint64_t)b->kept.total_mah * 1000 + b->kept.total_part_uah;
    return b->kept.total_s >= 60 ? (int)(uah * 3600 / b->kept.total_s / 1000) : -1;
}
static inline int battery_life_minutes(const battery_meter_t *b) {
    const uint64_t uah = (uint64_t)b->kept.total_mah * 1000 + b->kept.total_part_uah;
    return b->kept.total_s >= 60 && uah && b->kept.capacity_mah ? (int)((uint64_t)b->kept.capacity_mah * 1000 * b->kept.total_s / uah / 60) : -1;
}