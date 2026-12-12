/* SPDX-License-Identifier: GPL-3.0-or-later
 * Serial prefix → model name. Cost is collecting real serials, not code.
 * Prefixes are the leading characters that uniquely identify a model family.
 */
#pragma once
#include <string.h>

typedef struct { const char *prefix; const char *model; } scout_model_t;

static const scout_model_t scout_models[] = {
    {"1581F4", "DJI Mini 3"},
    {"1581F5", "DJI Mini 3 Pro"},
    {"1581F6", "DJI Mini 4 Pro"},
    {"1581F7", "DJI Air 3"},
    {"1581F8", "DJI Mavic 3"},
    {"1581F9", "DJI Mavic 3 Classic"},
    {"1ZNBH",  "DJI Mini 2"},
    {"1ZNBJ",  "DJI Mini SE"},
    {"08Q",    "DJI Phantom 4"},
    {"0AQ",    "DJI Mavic Air"},
    {NULL, NULL}
};

static inline const char *scout_model_from_serial(const char *serial) {
    if (!serial || !serial[0]) return NULL;
    for (const scout_model_t *m = scout_models; m->prefix; m++)
        if (!strncmp(serial, m->prefix, strlen(m->prefix))) return m->model;
    return NULL;
}
