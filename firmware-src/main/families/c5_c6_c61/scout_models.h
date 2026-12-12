/* SPDX-License-Identifier: GPL-3.0-or-later
 * Serial prefix → model name. Cost is collecting real serials, not code.
 * Unknown prefixes return NULL; caller falls back to maker name.
 */
#pragma once
#include <string.h>

typedef struct { const char *prefix; const char *model; } scout_model_t;

static const scout_model_t scout_models[] = {
    {"1Z", "DJI Mini"},          /* example prefixes — replace with captured ones */
    {"1581F", "DJI Mavic"},
    {"1581E", "DJI Phantom"},
    {"FIMI", "FIMI"},
    {NULL, NULL}
};

static inline const char *scout_model_from_serial(const char *serial) {
    if (!serial || !serial[0]) return NULL;
    for (unsigned i = 0; scout_models[i].prefix; i++)
        if (!strncmp(serial, scout_models[i].prefix, strlen(scout_models[i].prefix)))
            return scout_models[i].model;
    return NULL;
}
