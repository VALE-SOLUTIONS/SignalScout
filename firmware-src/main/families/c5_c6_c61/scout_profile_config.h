/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
/* Bounded by the statically allocated firmware pools; no allocation in the RF path. */
enum { SCOUT_POLICY_WIPE_TIMELINES=1, SCOUT_POLICY_WIPE_NAMES=2,
       SCOUT_POLICY_ALARM=4, SCOUT_POLICY_WIPE_EVERYTHING=8 };
typedef struct {
    uint8_t version, profile_limit, timeline_limit, policy;
    uint16_t retention_days, min_mhz, max_mhz, detection_timeout_s;
    uint8_t enabled_types, bands, dim, colour_scheme;
    uint16_t colours[10];
} scout_profile_config_t;
static scout_profile_config_t scout_profile_config = {
    .version=1, .profile_limit=24, .timeline_limit=2, .min_mhz=5362,
    .max_mhz=5945, .detection_timeout_s=16, .enabled_types=15, .bands=3
};
static scout_profile_config_t scout_profile_config_defaults(unsigned free_heap, unsigned free_nvs_bytes) {
    scout_profile_config_t c = {.version=1, .profile_limit=24, .timeline_limit=2,
        .min_mhz=5362, .max_mhz=5945, .detection_timeout_s=16, .enabled_types=15, .bands=3};
    c.policy = 0; /* Every automatic destructive action, and the unauthorized alarm, defaults OFF. */
    if (free_heap < 65536 || free_nvs_bytes < 8192) { c.profile_limit=12; c.timeline_limit=2; }
    return c;
}
static bool scout_profile_config_valid(const scout_profile_config_t *c) {
    return c->version==1 && c->profile_limit>=1 && c->profile_limit<=24 &&
        c->timeline_limit>=1 && c->timeline_limit<=48 && !(c->policy & ~15u) &&
        c->retention_days<=3650 && c->min_mhz>=5362 && c->max_mhz<=5945 && c->min_mhz<=c->max_mhz &&
        c->detection_timeout_s>=3 && c->detection_timeout_s<=120 &&
        c->enabled_types<=15 && c->bands<=3 && c->dim<=1 && c->colour_scheme<=2;
}
/* Pure decision only: saving a policy cannot execute any action. A future authenticated
 * transport must call this only for an actual authentication rejection, never USB attachment. */
static unsigned scout_policy_actions(const scout_profile_config_t *c, bool authentication_rejected) {
    if (!authentication_rejected) return 0;
    return c->policy & SCOUT_POLICY_WIPE_EVERYTHING ?
        SCOUT_POLICY_WIPE_EVERYTHING | (c->policy & SCOUT_POLICY_ALARM) : c->policy;
}
static bool scout_authenticated_export_available(void) { return false; }
