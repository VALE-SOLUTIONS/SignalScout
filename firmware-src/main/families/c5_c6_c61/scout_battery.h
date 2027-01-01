/* SPDX-License-Identifier: GPL-3.0-or-later
 * Applies the Configurator's choice of parts, and keeps the battery meter running and saved. */
#pragma once
#include "battery_meter.h"
#include "cyd_c5.h"
#include "device_options.h"
#include "esp_flash.h"
#include "nvs.h"

#if CONFIG_CYD_C5_BOARD_WAVESHARE_LCD147
#define SCOUT_DEVICE DEVICE_LCD147
#elif CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
#define SCOUT_DEVICE DEVICE_TOUCH169
#elif CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
#define SCOUT_DEVICE DEVICE_T_DISPLAY_C5
#elif CONFIG_CYD_C5_BOARD_LILYGO_T_DONGLE
#define SCOUT_DEVICE DEVICE_T_DONGLE_C5
#else
#define SCOUT_DEVICE DEVICE_CYD
#endif
#define SCOUT_BATTERY_SAMPLE_US 5000000LL
#define SCOUT_BATTERY_SAVE_US (10 * 60 * 1000000LL)

static device_options_t scout_options;
static battery_meter_t scout_meter;
static bool scout_battery_present;
static int scout_gauge_percent;   /* the gauge chip's own estimate, used until the mAh is known */

/* Before cyd_init: the 1.47's card slot shares a pin with its add-on. */
static void scout_load_options(void) {
    uint8_t raw[DEVICE_OPTIONS_BYTES];
    if (esp_flash_read(NULL, raw, DEVICE_OPTIONS_OFFSET, sizeof(raw)) == ESP_OK)
        scout_options = device_options_parse(raw, SCOUT_DEVICE);
    const device_options_t *o = &scout_options;
    if (o->themed) scout_theme_apply(o->theme);
    int buzzer = CONFIG_CYD_C5_BUZZER_GPIO, motor = CONFIG_CYD_C5_VIBRATION_GPIO;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_LCD147
    if (o->buzzer == PART_FITTED) { buzzer = 5; motor = -1; }   /* one part on IO5 */
#endif
    if (o->speaker == PART_NONE || o->buzzer == PART_NONE) buzzer = -1;
    if (o->motor == PART_NONE) motor = -1;
    cyd_set_parts(buzzer, motor, o->speaker != PART_NONE);
}

static void scout_battery_save(void) {
    nvs_handle_t nvs;
    if (!scout_battery_present || nvs_open("cyd", NVS_READWRITE, &nvs) != ESP_OK) return;
    if (nvs_set_blob(nvs, "batt_v1", &scout_meter.kept, sizeof(scout_meter.kept)) == ESP_OK &&
        nvs_set_u16(nvs, "batt_mah", (uint16_t)scout_meter.kept.capacity_mah) == ESP_OK &&
        nvs_set_u32(nvs, "batt_opt", scout_options.crc) == ESP_OK) (void)nvs_commit(nvs);
    nvs_close(nvs);
}

/* The size set on the board is kept until the Flasher writes a new record. */
static void scout_battery_load(void) {
    battery_history_t saved = {0};
    size_t size = sizeof(saved);
    uint16_t mah = 0;
    uint32_t record = 0;
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READONLY, &nvs) == ESP_OK) {
        if (nvs_get_blob(nvs, "batt_v1", &saved, &size) != ESP_OK || size != sizeof(saved)) saved = (battery_history_t){0};
        (void)nvs_get_u16(nvs, "batt_mah", &mah);
        (void)nvs_get_u32(nvs, "batt_opt", &record);
        nvs_close(nvs);
    }
    if (scout_options.crc && scout_options.crc != record && scout_options.battery_mah) mah = scout_options.battery_mah;
    battery_begin(&scout_meter, &saved, mah);
}

static void scout_battery_step(int64_t now) {
    static int64_t next, save_at;
    if (now < next) return;
    next = now + SCOUT_BATTERY_SAMPLE_US;
    int mv, ma;
    const bool was_charging = scout_meter.charging;
    scout_battery_present = cyd_battery_read(&mv, &ma, &scout_gauge_percent);
    if (!scout_battery_present) return;
    battery_sample(&scout_meter, mv, ma, now);
    if (!save_at || now >= save_at || was_charging != scout_meter.charging) {
        if (save_at) scout_battery_save();
        save_at = now + SCOUT_BATTERY_SAVE_US;
    }
}

static bool scout_battery(int *percent, bool *charging) {
    const int counted = battery_percent(&scout_meter);
    *percent = counted >= 0 ? counted : scout_gauge_percent;
    *charging = scout_meter.charging;
    return scout_battery_present;
}

/* Common cell sizes for the Battery page; the Configurator takes any. */
static void scout_battery_next_size(void) {
    static const uint16_t sizes[] = {100,150,200,250,300,350,400,450,500,600,700,800,1000,1200,1500,2000,2500,3000};
    unsigned next = sizes[0];
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
        if (sizes[i] > scout_meter.kept.capacity_mah) { next = sizes[i]; break; }
    battery_begin(&scout_meter, NULL, next);
    scout_battery_save();
}
