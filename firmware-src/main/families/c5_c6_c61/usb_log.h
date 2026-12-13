/* SPDX-License-Identifier: GPL-3.0-or-later
 * USB serial log switch (Settings > Display > USB serial). Off points stdout, which carries printf and
 * ESP_LOG, at /dev/null; On points it back at the console. freopen keeps the same FILE, so every task's
 * stdout follows. Panic dumps go through the ROM and still print; serial input is untouched.
 * Off by default: it is a debugging aid, and writes nobody reads only cost time.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define USB_LOG_DEFAULT false
/* The setting at boot: the saved value, or the default when nothing was saved. */
static bool usb_log_wanted(bool saved, uint8_t value) { return saved ? value != 0 : USB_LOG_DEFAULT; }

static bool usb_log_set(bool on, const char *console) {
    fflush(stdout);
    if (freopen(on ? console : "/dev/null", "w", stdout)) return true;
    return freopen(console, "w", stdout) != NULL;   /* never leave stdout closed */
}
