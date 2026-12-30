/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "smartaudio.h"
#if CONFIG_SCOUT_SMARTAUDIO
#include "occupancy.h"
#include "cyd_c5.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "hal/uart_ll.h"
#include "esp_rom_gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "soc/gpio_sig_map.h"
#include <stdio.h>
#include <stdlib.h>

#define TX_GPIO CONFIG_SCOUT_SMARTAUDIO_TX_GPIO
#define PIN_IS(pin) ((pin) >= 0 && TX_GPIO == (pin))
_Static_assert(TX_GPIO >= 0 && TX_GPIO <= 28 && !(TX_GPIO >= 13 && TX_GPIO <= 22), "SmartAudio pin overlaps USB or flash/PSRAM");
_Static_assert(!PIN_IS(CYD_PIN_SCK) && !PIN_IS(CYD_PIN_MOSI) && !PIN_IS(CYD_PIN_SD_MISO) &&
    !PIN_IS(CYD_PIN_LCD_CS) && !PIN_IS(CYD_PIN_LCD_DC) && !PIN_IS(CYD_PIN_LCD_RST) &&
    !PIN_IS(CYD_PIN_BL) && !PIN_IS(CYD_PIN_TP_CS) && !PIN_IS(CYD_PIN_TP_IRQ) &&
    !PIN_IS(CYD_PIN_SD_CS) && !PIN_IS(CYD_PIN_LED) && !PIN_IS(CYD_PIN_BOOT), "SmartAudio pin overlaps display, SD, touch or LED");
_Static_assert(!PIN_IS(CONFIG_CYD_C5_BUZZER_GPIO) && !PIN_IS(CONFIG_CYD_C5_VIBRATION_GPIO), "SmartAudio pin overlaps alert output");
_Static_assert(!PIN_IS(CONFIG_CYD_C5_ALERT_BUTTON_GPIO) && !PIN_IS(CONFIG_CYD_C5_ALERT_BUTTON_RETURN) &&
    !PIN_IS(CONFIG_CYD_C5_BACK_BUTTON_GPIO) && !PIN_IS(CONFIG_CYD_C5_BACK_BUTTON_RETURN), "SmartAudio pin overlaps an added button");
#if CONFIG_CYD_C5_ENCODER
_Static_assert(!PIN_IS(CONFIG_CYD_C5_ENCODER_A) && !PIN_IS(CONFIG_CYD_C5_ENCODER_B) && !PIN_IS(CONFIG_CYD_C5_ENCODER_SW), "SmartAudio pin overlaps encoder");
#endif
#if CONFIG_ESP_SDR_UART_ENABLED
_Static_assert(!PIN_IS(CONFIG_ESP_SDR_UART_TX_PIN) && !PIN_IS(CONFIG_ESP_SDR_UART_RX_PIN), "SmartAudio pin overlaps burst UART0");
#endif
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
_Static_assert(TX_GPIO != 0 && TX_GPIO != 1 && TX_GPIO != 2 && TX_GPIO != 3 && TX_GPIO != 6 && TX_GPIO != 8 && TX_GPIO != 9 && TX_GPIO != 10, "SmartAudio pin overlaps codec, I2C or RTC");
#endif
#if CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY
_Static_assert(TX_GPIO != 2 && TX_GPIO != 3 && TX_GPIO != 10, "SmartAudio pin overlaps the T-Display battery gauge");
#endif
#ifdef CYD_PIN_LED_CLK
_Static_assert(!PIN_IS(CYD_PIN_LED_CLK), "SmartAudio pin overlaps the APA102 clock");
#endif

typedef struct { int64_t expires; uint16_t mhz; } pending_frequency_t;
static scout_occupancy_t *occupancy;
static QueueHandle_t pending;
static SemaphoreHandle_t wire;
static bool active;

static void release_wire(void) {
    gpio_set_direction(TX_GPIO, GPIO_MODE_INPUT);
    gpio_set_pull_mode(TX_GPIO, GPIO_PULLDOWN_ONLY);   /* defined low between frames, no external resistor */
    esp_rom_gpio_connect_out_signal(TX_GPIO, SIG_GPIO_OUT_IDX, false, false);
}
static bool smartaudio_send_frequency(uint16_t mhz) {
    uint8_t bytes[8] = {0}; /* SmartAudio's leading low/dummy byte is outside the frame CRC. */
    if (!scout_smartaudio_frame(mhz, bytes + 1)) return false;
    esp_err_t error = uart_set_pin(UART_NUM_1, TX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (error != ESP_OK) {release_wire();return false;}
    /* Only TX is needed. The pinned C5 HAL avoids installing the RX/interrupt
     * driver, whose static footprint crowds the no-PSRAM board's RF dump bank. */
    uart_dev_t *hw = UART_LL_GET_HW(UART_NUM_1);
    uart_ll_write_txfifo(hw, bytes, sizeof(bytes));
    const int64_t deadline = esp_timer_get_time() + 80000;
    while (!uart_ll_is_tx_idle(hw)) {
        if (esp_timer_get_time() >= deadline) {
            uart_ll_txfifo_rst(hw);release_wire();return false;
        }
        vTaskDelay(1);
    }
    release_wire();
    return true;
}
static void transmit_task(void *unused) {
    (void)unused;
    pending_frequency_t item;
    for (;;) {
        if (xQueueReceive(pending, &item, portMAX_DELAY) != pdTRUE) continue;
        xSemaphoreTake(wire, portMAX_DELAY);
        if (active && esp_timer_get_time() < item.expires) (void)smartaudio_send_frequency(item.mhz);
        xSemaphoreGive(wire);
    }
}
void scout_smartaudio_init(void) {
    const uart_config_t config = {.baud_rate=4800,.data_bits=UART_DATA_8_BITS,.parity=UART_PARITY_DISABLE,
        .stop_bits=UART_STOP_BITS_2,.flow_ctrl=UART_HW_FLOWCTRL_DISABLE,.source_clk=UART_SCLK_DEFAULT};
    esp_err_t error = uart_param_config(UART_NUM_1, &config);
    if (error != ESP_OK) {printf("SCOUT occupancy UART init failed: %d\n",(int)error);return;}
    uart_dev_t *hw = UART_LL_GET_HW(UART_NUM_1);
    uart_ll_disable_intr_mask(hw, UINT32_MAX);
    uart_ll_clr_intsts_mask(hw, UINT32_MAX);
    uart_ll_set_tx_idle_num(hw, 0);
    release_wire();
    occupancy = calloc(1, sizeof(*occupancy));
    pending = xQueueCreate(1, sizeof(pending_frequency_t));
    wire = xSemaphoreCreateMutex();
    if (!occupancy || !pending || !wire || xTaskCreate(transmit_task,"scout_sa",3072,NULL,1,NULL) != pdPASS) {
        if (pending) vQueueDelete(pending);
        if (wire) vSemaphoreDelete(wire);
        free(occupancy);
        occupancy = NULL; pending = NULL; wire = NULL;
        printf("SCOUT occupancy task init failed\n");
    }
}
void scout_smartaudio_active(bool enabled) {
    /* Called only by the receiver task. Ordinary video steps must not wait on
     * the wire mutex while the separate UART task is sending a frame. */
    if (!wire || active == enabled) return;
    xSemaphoreTake(wire, portMAX_DELAY);
    if (enabled && !active) release_wire();
    active = enabled;
    if (!enabled) {xQueueReset(pending);release_wire();}
    xSemaphoreGive(wire);
}
static bool auto_mode;   /* Manual by default; the UI loads the saved mode */
void scout_smartaudio_set_auto(bool on) {auto_mode = on;}
bool scout_smartaudio_auto(void) {return auto_mode;}
void scout_smartaudio_manual(uint16_t mhz, int64_t now) {
    /* The user confirmed it: no second digital sweep needed, so it goes in as a qualified entry. */
    if (pending) scout_occupancy_observe(occupancy,mhz,SCOUT_OCCUPANCY_ANALOG,0,0,now);
}
void scout_smartaudio_forget(uint16_t mhz) {
    if (pending) scout_occupancy_forget(occupancy,mhz);
}
void scout_smartaudio_analog(uint16_t mhz, unsigned confidence, int level, int64_t now) {
    if (pending && auto_mode && confidence >= CONFIG_SCOUT_SMARTAUDIO_ANALOG_CONFIDENCE)
        scout_occupancy_observe(occupancy,mhz,SCOUT_OCCUPANCY_ANALOG,0,level,now);
}
void scout_smartaudio_digital(uint16_t mhz, unsigned contrast, uint32_t pass, int64_t now) {
    if (pending && auto_mode && contrast >= CONFIG_SCOUT_SMARTAUDIO_DIGITAL_CONTRAST_DB * 100u)
        scout_occupancy_observe(occupancy,mhz,SCOUT_OCCUPANCY_DIGITAL,pass,(int)(contrast / 100),now);
}
static bool enqueue(uint16_t mhz, int64_t expires, void *unused) {
    (void)unused;
    pending_frequency_t item = {.mhz=mhz,.expires=expires};
    return xQueueSend(pending, &item, 0) == pdTRUE;
}
void scout_smartaudio_poll(int64_t now) {
    if (pending) (void)scout_occupancy_poll(occupancy,now,enqueue,NULL);
}
#endif
