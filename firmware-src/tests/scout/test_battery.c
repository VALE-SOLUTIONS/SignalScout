/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../../main/common/battery_meter.h"
#include "../../main/common/device_options.h"

static void test_options(void) {
    uint8_t raw[DEVICE_OPTIONS_BYTES] = {'S','S','O','P',1,DEVICE_LCD147,PART_DEFAULT,PART_FITTED,PART_NONE,0,0xf4,0x01};
    const uint32_t crc = device_options_crc(raw, 28);
    for (unsigned i = 0; i < 4; i++) raw[28 + i] = (uint8_t)(crc >> (8 * i));
    device_options_t o = device_options_parse(raw, DEVICE_LCD147);
    assert(o.crc == crc && o.buzzer == PART_FITTED && o.motor == PART_NONE && !o.speaker && o.battery_mah == 500);
    assert(!device_options_parse(raw, DEVICE_CYD).crc);         /* another board's record */
    assert(!o.themed);
    uint8_t themed[DEVICE_OPTIONS_BYTES];
    memcpy(themed, raw, sizeof(themed));
    themed[9] = 1; themed[12] = 0x41; themed[13] = 0x08; themed[24] = 0xc5; themed[25] = 0xfd;
    const uint32_t themed_crc = device_options_crc(themed, 28);
    for (unsigned i = 0; i < 4; i++) themed[28 + i] = (uint8_t)(themed_crc >> (8 * i));
    const device_options_t t = device_options_parse(themed, DEVICE_LCD147);
    assert(t.themed && t.theme[0] == 0x0841 && t.theme[6] == 0xfdc5 && t.buzzer == PART_FITTED);
    for (unsigned i = 0; i < DEVICE_OPTIONS_BYTES; i++) {        /* any damage falls back to the defaults */
        raw[i] ^= 1;
        assert(!device_options_parse(raw, DEVICE_LCD147).crc);
        raw[i] ^= 1;
    }
    uint8_t blank[DEVICE_OPTIONS_BYTES];
    memset(blank, 0xff, sizeof(blank));
    assert(!device_options_parse(blank, DEVICE_CYD).crc);
    assert(device_options_crc((const uint8_t *)"123456789", 9) == 0xcbf43926u);   /* the standard CRC-32, as in JS */
}

/* The voltage of the modelled cell at a charge (0.1 %), from the same curve. */
static int cell_mv(int permille) {
    int mv = 3270;
    while (mv < 4200 && battery_voltage_permille(mv) < permille) mv++;
    return mv;
}

static void test_voltage(void) {
    assert(battery_voltage_permille(3000) == 0 && battery_voltage_permille(4200) == 1000 && battery_voltage_permille(4300) == 1000);
    assert(battery_voltage_permille(3840) == 500);
    for (int mv = 3200; mv < 4250; mv++) assert(battery_voltage_permille(mv + 1) >= battery_voltage_permille(mv));
}

static void test_discharge(void) {
    /* 500 mAh at a varying 100..180 mA draw, 5 s samples, 12 mV of noise, the gauge reading 4 % high. */
    battery_meter_t b;
    battery_begin(&b, NULL, 500);
    assert(battery_percent(&b) == -1 && battery_minutes_left(&b) == -1 && battery_average_ma(&b) == -1);
    double left = 500;
    int64_t now = 1000000;
    int worst = 0, steps = 0;
    while (left > 25) {
        const int ma = 100 + steps * 37 % 81;
        const int noise = steps * 7 % 25 - 12;
        battery_sample(&b, cell_mv((int)(left * 2)) - ma * BATTERY_CELL_MOHM / 1000 + noise, -(ma * 104 / 100), now);
        const int error = abs(battery_percent(&b) - (int)(left / 5 + .5));
        if (steps > 12 && error > worst) worst = error;
        left -= ma * 5 / 3600.0;
        now += 5000000;
        steps++;
    }
    assert(worst <= 5);
    const double hours = steps * 5 / 3600.0;
    assert(abs((int)b.kept.run_s - steps * 5) <= 5 && b.kept.total_s == b.kept.run_s);
    assert(abs(battery_average_ma(&b) - 145) <= 3);
    assert(abs((int)b.kept.total_mah - (int)(145 * hours)) <= 6);
    assert(abs(battery_life_minutes(&b) - 500 * 60 / 145) <= 6);
    assert(abs(battery_minutes_left(&b) - 25 * 60 / 140) <= 12);

    /* A restart keeps the count and the history. */
    const battery_history_t saved = b.kept;
    battery_meter_t again;
    battery_begin(&again, &saved, 500);
    battery_sample(&again, cell_mv(50) - 20, -140, 1000);
    assert(again.kept.charge_uah == saved.charge_uah && again.kept.total_s == saved.total_s);
    /* Charged while it was off: the voltage wins. A different cell starts over. */
    battery_begin(&again, &saved, 500);
    battery_sample(&again, 4180, -140, 1000);
    assert(battery_percent(&again) >= 98);
    battery_begin(&again, &saved, 800);
    assert(!again.kept.total_s && again.kept.charge_uah == -1);

    /* Charging: the raised voltage is not trusted until the current tapers; a new run starts. */
    const int before = battery_percent(&b);
    for (int i = 0; i < 60; i++) { battery_sample(&b, 4190, 250, now); now += 5000000; }
    assert(b.charging && b.kept.run_s == 0 && battery_minutes_left(&b) == -1);
    assert(battery_percent(&b) >= before && battery_percent(&b) <= before + 6);
    battery_sample(&b, 4195, 20, now);
    assert(battery_percent(&b) == 100);
    /* A long gap (asleep, host mode) is not counted as use. */
    const uint32_t total = b.kept.total_s;
    battery_sample(&b, 4150, -140, now += 5000000);
    battery_sample(&b, 4150, -140, now += 3600000000LL);
    assert(b.kept.total_s <= total + 5 && battery_percent(&b) >= 98);
    battery_reset_history(&b);
    assert(!b.kept.total_s && battery_average_ma(&b) == -1 && battery_percent(&b) >= 98);
}

static void test_no_capacity(void) {
    /* Without the mAh the draw and time still count, the charge does not. */
    battery_meter_t b;
    battery_begin(&b, NULL, 0);
    for (int i = 0; i < 100; i++) battery_sample(&b, 3900, -120, 1000000 + i * 5000000LL);
    assert(battery_percent(&b) == -1 && battery_minutes_left(&b) == -1);
    assert(b.kept.run_s == 495 && b.average_ua == 120000 && battery_average_ma(&b) == 120 && battery_life_minutes(&b) == -1);
}

int main(void) {
    test_options();
    test_voltage();
    test_discharge();
    test_no_capacity();
    puts("PASS: installer options record; battery voltage curve, charge count, restart, charging, history and life");
}