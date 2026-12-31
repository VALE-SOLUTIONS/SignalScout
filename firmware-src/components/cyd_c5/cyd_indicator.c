/* SPDX-License-Identifier: GPL-3.0-or-later
 * Onboard WS2812 indicator (NM-CYD-C5 GPIO27, Waveshare ESP32-C5-LCD-1.47 GPIO8) and the
 * optional Geiger click output. No RF transmitter is controlled here.
 */
#include "cyd_c5.h"
#include "cyd_turn.h"
#include <stdatomic.h>
#include <stdlib.h>
#include "driver/ledc.h"
#include "driver/gpio.h"
#include "driver/rmt_tx.h"
#include "driver/rmt_encoder.h"
#include "esp_random.h"
#include "esp_timer.h"

#define TICK_HZ 120          /* timer rate: random flash decisions per second */
#define FLASH_TICKS 2        /* ~17 ms per flash; a flash in progress is the counter's dead time */
/* Each flash starts a tone burst on the buzzer pin for the flash's length (~17 ms): a single
 * 0.5 ms pulse was inaudible through the CYD's speaker amplifier. */
#define CLICK_HZ 2500
#define CLICK_TIMER LEDC_TIMER_0
#define CLICK_CHANNEL LEDC_CHANNEL_0
#define TEST_US 1000000LL    /* each colour of the test */

static esp_timer_handle_t timer;
static atomic_uint rates_now;   /* cyd_turn.h: flashes per second, 8 bits per kind */
static atomic_uint pending_hits, pulse_mask;
static atomic_bool receive_driven;
static atomic_bool led_on = true, sound_on, test_requested;
#if defined(CYD_PIN_LED_CLK)
static void apa102_word(uint32_t word) {
    for (uint32_t mask = UINT32_C(0x80000000); mask; mask >>= 1) {
        gpio_set_level(CYD_PIN_LED, (word & mask) != 0);
        gpio_set_level(CYD_PIN_LED_CLK, 1);
        gpio_set_level(CYD_PIN_LED_CLK, 0);
    }
}

static void apa102_colour(unsigned colour) {
    /* Start, brightness plus BGR, then clocks to latch the single pixel. */
    static const uint32_t bgr[] = {0x000000, 0x001820, 0x000820, 0x002000, 0x280000};
    apa102_word(0);
    apa102_word(UINT32_C(0xE8000000) | bgr[colour]);
    apa102_word(UINT32_MAX);
}
#elif CYD_PIN_LED >= 0
static rmt_channel_handle_t channel;
static rmt_encoder_handle_t encoder;
/* One immutable frame per colour (index = cyd_signal_t, 0 = off), GRB wire order. On the heap:
 * static data must end below the RF dump bank, and boards without PSRAM have bytes to spare there. */
#define FRAME_SYMBOLS 25
static rmt_symbol_word_t (*frames)[FRAME_SYMBOLS];
#endif

static int buzzer_pin = CONFIG_CYD_C5_BUZZER_GPIO, vibration_pin = CONFIG_CYD_C5_VIBRATION_GPIO;
static bool codec_speaker = CYD_HAS_CODEC;
void cyd_set_parts(int buzzer, int vibration, bool speaker) {
    buzzer_pin = buzzer;
    vibration_pin = vibration;
    codec_speaker = CYD_HAS_CODEC && speaker;
}
int cyd_buzzer_pin(void) { return buzzer_pin; }
int cyd_vibration_pin(void) { return vibration_pin; }
bool cyd_has_clicks(void) { return buzzer_pin >= 0 || codec_speaker; }
static bool click_ready;
static atomic_uint click_ticks = FLASH_TICKS;   /* burst length: the buzzer's volume setting */
static atomic_uint click_pack;                  /* CYD_CLICK_*: the sound of each click (the watch's packs) */
void cyd_click_pack(unsigned pack) { atomic_store(&click_pack, pack < CYD_CLICK_PACKS ? pack : CYD_CLICK_CLASSIC); }
unsigned cyd_click_pack_get(void) { return atomic_load(&click_pack); }
void cyd_indicator_sound(unsigned volume) {
    static const unsigned ticks[3] = {FLASH_TICKS, 5, 10};   /* ~17 / 42 / 83 ms */
    atomic_store(&click_ticks, ticks[volume < 3 ? volume : 1]);
}

/* Vibration motor (through a transistor / MOSFET driver): 20 kHz PWM (inaudible), in pulses. A coin
 * motor needs ~50 ms to spin up, so pulses are at least 7 ticks (58 ms) with a gap long enough to feel,
 * and each starts with a full-power kick so it also starts at a low strength. */
#define VIB_GAP_TICKS 12     /* ~100 ms between pulses */
#define VIB_GEIGER_TICKS 7   /* one Geiger flash */
#define VIB_KICK_TICKS 3     /* ~25 ms at 100 % before the chosen strength */
#define VIB_TIMER LEDC_TIMER_1
#define VIB_CHANNEL LEDC_CHANNEL_1
static atomic_uint vib_request;   /* pulses << 8 | on ticks; 0 = nothing new */
static atomic_bool vib_geiger;
static atomic_uint vib_duty = 1024;   /* of 1024 (10 bits): the strength setting */
void cyd_vibrate_level(unsigned level) {
    static const unsigned duty[3] = {420, 700, 1024};   /* Low 41 %, Medium 68 %, High 100 % */
    atomic_store(&vib_duty, duty[level < 3 ? level : 2]);
}
static volatile bool vib_ready;
static void vib_out(unsigned duty) {
    if (!vib_ready) return;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, VIB_CHANNEL, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, VIB_CHANNEL);
}
static void vib_attach(void) {
    const ledc_channel_config_t vib_channel = {.gpio_num = vibration_pin, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = VIB_CHANNEL, .timer_sel = VIB_TIMER, .duty = 0};
    vib_ready = ledc_channel_config(&vib_channel) == ESP_OK;
    if (vib_ready) gpio_set_drive_capability(vibration_pin, GPIO_DRIVE_CAP_3);
}
void cyd_vibrate_pause(bool pause) {
    if (vibration_pin < 0) return;
    if (!pause) { vib_attach(); return; }
    vib_ready = false;
    gpio_set_direction(vibration_pin, GPIO_MODE_INPUT);   /* also unroutes the PWM signal */
    gpio_set_pull_mode(vibration_pin, GPIO_PULLUP_ONLY);
}
void cyd_vibrate(unsigned pulses, unsigned on_ms) {
    unsigned ticks = on_ms * TICK_HZ / 1000;
    ticks = ticks < VIB_GEIGER_TICKS ? VIB_GEIGER_TICKS : ticks > 255 ? 255 : ticks;
    if (pulses) atomic_store(&vib_request, (pulses > 255 ? 255 : pulses) << 8 | ticks);
}
void cyd_vibrate_geiger(bool on) { atomic_store(&vib_geiger, on); }
static void vib_step(bool geiger_flash) {
    if (vibration_pin < 0) return;
    static unsigned pulses, on_ticks, count;
    static bool high;
    if (high && count == on_ticks - VIB_KICK_TICKS) vib_out(atomic_load(&vib_duty));   /* kick over */
    const unsigned request = atomic_exchange(&vib_request, 0);
    if (request) {   /* an alert pattern replaces whatever is buzzing */
        pulses = request >> 8; on_ticks = request & 0xFF;
        if (high) { high = false; vib_out(0); }
        count = 0;
    } else if (geiger_flash && !pulses && !high && atomic_load(&vib_geiger)) {
        pulses = 1; on_ticks = VIB_GEIGER_TICKS;
    }
    if (count) --count;
    else if (high) {
        high = false; vib_out(0);
        --pulses; count = VIB_GAP_TICKS;
    } else if (pulses) {
        high = true; vib_out(1024);
        count = on_ticks;
    }
}
/* Click pitch per signal kind (cyd_signal_t), the base the sound packs vary around. */
static const uint16_t click_base[CYD_SIGNAL_REMOTE_ID + 1] = {CLICK_HZ, 2500, 3300, 2000, 4000};
/* A click on the buzzer pin, one 8.3 ms tick at a time: its length in ticks, then the pitch of each
 * tick (0 = silent). Coarser than the codec's copy in cyd_audio.c, the same five characters. */
static unsigned pack_ticks(unsigned pack, unsigned volume_ticks) {
    switch (pack) {
    case CYD_CLICK_CRICKET: return 5;                                         /* three chirps */
    case CYD_CLICK_SCRITCH: return volume_ticks < 3 ? 3 : volume_ticks;
    case CYD_CLICK_WARBLE: return volume_ticks < 6 ? 6 : volume_ticks;
    case CYD_CLICK_TICKING: return 1;
    default: return volume_ticks;
    }
}
static unsigned pack_hz(unsigned pack, unsigned base, unsigned age) {
    switch (pack) {
    case CYD_CLICK_CRICKET: return age & 1 ? 0 : base + 400 - age / 2 * 150;
    case CYD_CLICK_SCRITCH: { unsigned h = (age + 1) * 2654435761u; h ^= h >> 13; return base - 400 + h % 801; }
    case CYD_CLICK_WARBLE: { const unsigned p = age % 8, tri = p < 4 ? p : 7 - p; return base - 300 + tri * 200; }
    case CYD_CLICK_TICKING: return base + 200;
    default: return base;
    }
}
/* The buzzer pin: a square wave at hz (half duty), or silent at 0. */
static void tone(unsigned hz) {
    if (!click_ready) return;
    if (hz) ledc_set_freq(LEDC_LOW_SPEED_MODE, CLICK_TIMER, hz);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, CLICK_CHANNEL, hz ? 512 : 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, CLICK_CHANNEL);
}

static atomic_uint test_kind;
static _Atomic int64_t last_at;
unsigned cyd_indicator_halo(int64_t *at_us) {
    const unsigned test = atomic_load(&test_kind);
    *at_us = atomic_load(&last_at);
    /* Test alerts adds one halo colour each stage. Receive mode exposes the last actual
     * pulse's colours and timestamp; the UI fades it without restarting from a cached track. */
    return test ? (1u << test) - 1u : atomic_load(&receive_driven) ?
        atomic_load(&pulse_mask) : cyd_turn_mask(atomic_load(&rates_now));
}

static void tick(void *unused) {
    (void)unused;
#if CYD_PIN_LED >= 0
    static int previous = -1;
#endif
    static int64_t test_start;
    static unsigned flash, beep, beep_age, beep_base, beep_pack;
    static cyd_turn_t turn;
    static bool turn_flash;
    static unsigned pulse_kind;
    const int64_t now = esp_timer_get_time();
    if (atomic_exchange(&test_requested, false)) test_start = now;
    const uint32_t rates = atomic_load(&rates_now);
    if (cyd_turn_step(&turn, rates, now)) turn_flash = true;
    unsigned kind = turn.kind, hz = cyd_turn_rate(rates, kind);
    const bool live = atomic_load(&receive_driven);
    const unsigned hits = atomic_exchange(&pending_hits, 0);
    if (live) {
        kind = pulse_kind;
        if (hits && !flash) {
            /* Rotate priority when several kinds arrive together. No backlog after RF stops. */
            for (unsigned n = 1; n <= CYD_SIGNAL_REMOTE_ID; ++n) {
                const unsigned k = (pulse_kind + n - 1) % CYD_SIGNAL_REMOTE_ID + 1;
                if (hits & (1u << (k - 1))) { kind = k; break; }
            }
        }
        hz = hits ? 1 : 0;
    }
    bool led = atomic_load(&led_on);
    if (test_start) {
        const int64_t elapsed = now - test_start;
        if (elapsed < 4 * TEST_US) { kind = CYD_SIGNAL_ANALOG + (unsigned)(elapsed / TEST_US); hz = 10; led = true; }
        else test_start = 0;
    }
    atomic_store(&test_kind, test_start ? kind : 0);
    bool new_flash = false;
    if (flash) --flash;
    else if (kind && hz && ((live && !test_start) ? hits != 0 : (turn_flash || esp_random() % TICK_HZ < hz))) {
        turn_flash = false;
        flash = FLASH_TICKS;
        new_flash = true;
        pulse_kind = kind;
        atomic_store(&pulse_mask, live && !test_start ? hits : 1u << (kind - 1));
        atomic_store(&last_at, now);
        if (atomic_load(&sound_on) && buzzer_pin >= 0) {
            beep_pack = atomic_load(&click_pack);
            beep = pack_ticks(beep_pack, atomic_load(&click_ticks));
            beep_age = 0;
            beep_base = click_base[kind <= CYD_SIGNAL_REMOTE_ID ? kind : 0];
        } else if (atomic_load(&sound_on)) cyd_audio_click(kind);   /* the codec plays the whole click itself, in the chosen pack */
    }
    if (beep) {   /* the click can outlast the LED flash (volume, pack) */
        if (beep_age < beep) tone(pack_hz(beep_pack, beep_base, beep_age++));
        else { tone(0); beep = 0; }
    }
    vib_step(new_flash);
#if CYD_PIN_LED >= 0
    const int colour = led && flash ? (int)kind : 0;
#ifdef CYD_PIN_LED_CLK
    if (colour != previous) {
        apa102_colour(colour);
        previous = colour;
    }
#else
    if (!channel || colour == previous) return;
    const rmt_transmit_config_t cfg = {.flags.queue_nonblocking = 1};
    if (rmt_transmit(channel, encoder, frames[colour], sizeof(*frames), &cfg) == ESP_OK) previous = colour;
#endif
#else
    (void)led;
#endif
}

esp_err_t cyd_indicator_init(void) {
    if (timer) return ESP_OK;
    esp_err_t err = ESP_OK;
#ifdef CYD_PIN_LED_CLK
    const gpio_config_t pins = {.pin_bit_mask = (UINT64_C(1) << CYD_PIN_LED) | (UINT64_C(1) << CYD_PIN_LED_CLK),
                                .mode = GPIO_MODE_OUTPUT};
    if ((err = gpio_config(&pins)) != ESP_OK) return err;
    gpio_set_level(CYD_PIN_LED_CLK, 0);
    apa102_colour(0);
#elif CYD_PIN_LED >= 0
    /* Moderate brightness: off, yellow (analog), orange (digital), green (control), blue (Remote ID). */
    static const uint32_t grb[CYD_SIGNAL_REMOTE_ID + 1] = {0, 0x182000, 0x082000, 0x200000, 0x000028};
    if (!frames && !(frames = malloc(sizeof(grb) / sizeof(grb[0]) * sizeof(*frames)))) return ESP_ERR_NO_MEM;
    for (unsigned c = 0; c < sizeof(grb) / sizeof(grb[0]); c++) {
        for (unsigned j = 0; j < 24; j++) {
            bool bit = (grb[c] >> (23 - j)) & 1;
            frames[c][j] = (rmt_symbol_word_t){.level0 = 1, .duration0 = bit ? 8 : 4, .level1 = 0, .duration1 = bit ? 4 : 8};
        }
        frames[c][FRAME_SYMBOLS - 1] = (rmt_symbol_word_t){.duration0 = 1500, .duration1 = 1500};
    }
    const rmt_tx_channel_config_t cfg = {.gpio_num = CYD_PIN_LED, .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10000000, .mem_block_symbols = 48, .trans_queue_depth = 1};
    if ((err = rmt_new_tx_channel(&cfg, &channel)) != ESP_OK) return err;
    const rmt_copy_encoder_config_t copy = {};
    if ((err = rmt_new_copy_encoder(&copy, &encoder)) != ESP_OK) goto fail;
    if ((err = rmt_enable(channel)) != ESP_OK) goto fail;
#endif
    if (buzzer_pin >= 0) {
    const ledc_timer_config_t click_timer = {.speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = CLICK_TIMER, .freq_hz = CLICK_HZ, .clk_cfg = LEDC_AUTO_CLK};
    const ledc_channel_config_t click_channel = {.gpio_num = buzzer_pin, .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = CLICK_CHANNEL, .timer_sel = CLICK_TIMER, .duty = 0};
    click_ready = ledc_timer_config(&click_timer) == ESP_OK && ledc_channel_config(&click_channel) == ESP_OK;
    if (click_ready) gpio_set_drive_capability(buzzer_pin, GPIO_DRIVE_CAP_3);   /* full drive: louder */
    }
    if (vibration_pin >= 0) {
    const ledc_timer_config_t vib_timer = {.speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = VIB_TIMER, .freq_hz = 20000, .clk_cfg = LEDC_AUTO_CLK};
    if (ledc_timer_config(&vib_timer) == ESP_OK) vib_attach();
    }
    const esp_timer_create_args_t args = {.callback = tick, .name = "scout_led", .skip_unhandled_events = true};
    if ((err = esp_timer_create(&args, &timer)) != ESP_OK) goto disable;
    if ((err = esp_timer_start_periodic(timer, 1000000 / TICK_HZ)) == ESP_OK) return ESP_OK;
    esp_timer_delete(timer); timer = NULL;
disable:
#if CYD_PIN_LED >= 0 && !defined(CYD_PIN_LED_CLK)
    rmt_disable(channel);
fail:
    if (encoder) { rmt_del_encoder(encoder); encoder = NULL; }
    rmt_del_channel(channel); channel = NULL;
#endif
    return err;
}

void cyd_indicator_signals(const unsigned *rate_hz) {
    atomic_store(&receive_driven, false);
    atomic_store(&pending_hits, 0);
    atomic_store(&pulse_mask, 0);
    uint32_t rates = 0;
    for (unsigned k = CYD_SIGNAL_ANALOG; rate_hz && k <= CYD_SIGNAL_REMOTE_ID; k++)
        rates |= (uint32_t)(rate_hz[k] > 30 ? 30 : rate_hz[k]) << (8 * (k - 1));
    atomic_store(&rates_now, rates);
}
void cyd_indicator_hits(unsigned mask) {
    atomic_store(&receive_driven, true);
    atomic_fetch_or(&pending_hits, mask & 15u);
}
void cyd_indicator_enable(bool led, bool sound) {
    atomic_store(&led_on, led);
    atomic_store(&sound_on, sound && cyd_has_clicks());
}
void cyd_indicator_test(void) { if (timer) atomic_store(&test_requested, true); }
