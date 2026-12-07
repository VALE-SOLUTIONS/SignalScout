/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sdkconfig.h"
#include <stdbool.h>
#include <stdint.h>

#if CONFIG_SCOUT_SMARTAUDIO
void scout_smartaudio_init(void);
void scout_smartaudio_active(bool active);
void scout_smartaudio_analog(uint16_t mhz, unsigned confidence, int64_t now);
void scout_smartaudio_digital(uint16_t mhz, unsigned contrast, uint32_t pass, int64_t now);
void scout_smartaudio_poll(int64_t now);
#else
static inline void scout_smartaudio_init(void) {}
static inline void scout_smartaudio_active(bool active) {(void)active;}
static inline void scout_smartaudio_analog(uint16_t mhz, unsigned confidence, int64_t now) {(void)mhz;(void)confidence;(void)now;}
static inline void scout_smartaudio_digital(uint16_t mhz, unsigned contrast, uint32_t pass, int64_t now) {(void)mhz;(void)contrast;(void)pass;(void)now;}
static inline void scout_smartaudio_poll(int64_t now) {(void)now;}
#endif
