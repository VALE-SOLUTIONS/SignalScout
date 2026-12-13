/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "sdkconfig.h"
#include <stdbool.h>
#include <stdint.h>

#if CONFIG_SCOUT_SMARTAUDIO
void scout_smartaudio_init(void);
void scout_smartaudio_active(bool active);
void scout_smartaudio_analog(uint16_t mhz, unsigned confidence, int level, int64_t now);   /* level: dB above floor */
void scout_smartaudio_digital(uint16_t mhz, unsigned contrast, uint32_t pass, int64_t now);
void scout_smartaudio_poll(int64_t now);
/* Log mode: Auto sends every qualified detection, Manual only what LOG picked (scout_smartaudio_manual). */
void scout_smartaudio_set_auto(bool on);
bool scout_smartaudio_auto(void);
void scout_smartaudio_manual(uint16_t mhz, int64_t now);
void scout_smartaudio_forget(uint16_t mhz);
#define SCOUT_HAS_SMARTAUDIO 1
#else
static inline void scout_smartaudio_init(void) {}
static inline void scout_smartaudio_active(bool active) {(void)active;}
static inline void scout_smartaudio_analog(uint16_t mhz, unsigned confidence, int level, int64_t now) {(void)mhz;(void)confidence;(void)level;(void)now;}
static inline void scout_smartaudio_digital(uint16_t mhz, unsigned contrast, uint32_t pass, int64_t now) {(void)mhz;(void)contrast;(void)pass;(void)now;}
static inline void scout_smartaudio_poll(int64_t now) {(void)now;}
static inline void scout_smartaudio_set_auto(bool on) {(void)on;}
static inline bool scout_smartaudio_auto(void) {return true;}
static inline void scout_smartaudio_manual(uint16_t mhz, int64_t now) {(void)mhz;(void)now;}
static inline void scout_smartaudio_forget(uint16_t mhz) {(void)mhz;}
#define SCOUT_HAS_SMARTAUDIO 0
#endif
