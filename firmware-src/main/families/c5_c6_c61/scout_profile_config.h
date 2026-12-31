/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
/* Hardware/scan limits for the exact-entry editors. The sweep and log only apply the range to
 * the 5.x GHz channel table (5362-5945 MHz); the 2.4 GHz receivers are switched on/off by Bands. */
#define SCOUT_PROFILE_MIN_MHZ 5362
#define SCOUT_PROFILE_MAX_MHZ 5945
#define SCOUT_DETECTION_TIMEOUT_DEFAULT_S 5
#define SCOUT_DETECTION_TIMEOUT_OLD_DEFAULT_S 16   /* version-1 default; migrated once */
#define SCOUT_DETECTION_TIMEOUT_MIN_S 3
#define SCOUT_DETECTION_TIMEOUT_MAX_S 120
#define SCOUT_PROFILE_CONFIG_VERSION 3
#define SCOUT_TIMELINE_LIMIT_DEFAULT 16       /* entries per profile */
#define SCOUT_TIMELINE_LIMIT_LOW_MEMORY 8
#define SCOUT_TIMELINE_LIMIT_OLD_DEFAULT 2    /* versions 1-2 default; migrated once */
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
    .version=SCOUT_PROFILE_CONFIG_VERSION, .profile_limit=24, .timeline_limit=SCOUT_TIMELINE_LIMIT_DEFAULT, .min_mhz=SCOUT_PROFILE_MIN_MHZ,
    .max_mhz=SCOUT_PROFILE_MAX_MHZ, .detection_timeout_s=SCOUT_DETECTION_TIMEOUT_DEFAULT_S, .enabled_types=15, .bands=3
};
static scout_profile_config_t scout_profile_config_defaults(unsigned free_heap, unsigned free_nvs_bytes) {
    scout_profile_config_t c = {.version=SCOUT_PROFILE_CONFIG_VERSION, .profile_limit=24, .timeline_limit=SCOUT_TIMELINE_LIMIT_DEFAULT,
        .min_mhz=SCOUT_PROFILE_MIN_MHZ, .max_mhz=SCOUT_PROFILE_MAX_MHZ, .detection_timeout_s=SCOUT_DETECTION_TIMEOUT_DEFAULT_S, .enabled_types=15, .bands=3};
    c.policy = 0; /* Every automatic destructive action, and the unauthorized alarm, defaults OFF. */
    if (free_heap < 65536 || free_nvs_bytes < 8192) { c.profile_limit=12; c.timeline_limit=SCOUT_TIMELINE_LIMIT_LOW_MEMORY; }
    return c;
}
/* Exact-entry validation shared by the editor and the stored-config check. */
static bool scout_profile_range_ok(unsigned min_mhz, unsigned max_mhz) {
    return min_mhz>=SCOUT_PROFILE_MIN_MHZ && max_mhz<=SCOUT_PROFILE_MAX_MHZ && min_mhz<max_mhz;
}
static bool scout_profile_timeout_ok(unsigned seconds) {
    return seconds>=SCOUT_DETECTION_TIMEOUT_MIN_S && seconds<=SCOUT_DETECTION_TIMEOUT_MAX_S;
}
/* Digits only, 1-5 of them: true and the value, otherwise false (empty or non-numeric). */
static bool scout_profile_parse_number(const char *text, unsigned *value) {
    size_t n=strlen(text); unsigned v=0;
    if(!n || n>5) return false;
    for(size_t i=0;i<n;i++){ if(text[i]<'0' || text[i]>'9') {return false;} v=v*10+(unsigned)(text[i]-'0'); }
    *value=v; return true;
}
/* Version 1 -> 2: the old 16 s default becomes the new 5 s default (an explicit 30/60 s choice
 * is kept). Returns true when the stored blob should be rewritten. */
static bool scout_profile_config_migrate(scout_profile_config_t *c) {
    if(c->version<1 || c->version>=SCOUT_PROFILE_CONFIG_VERSION) return false;
    if(c->version==1 && c->detection_timeout_s==SCOUT_DETECTION_TIMEOUT_OLD_DEFAULT_S) c->detection_timeout_s=SCOUT_DETECTION_TIMEOUT_DEFAULT_S;
    /* Version 3: the old 2-entry default evicted a profile's oldest entry from its 3rd detection on. */
    if(c->timeline_limit==SCOUT_TIMELINE_LIMIT_OLD_DEFAULT) c->timeline_limit=SCOUT_TIMELINE_LIMIT_DEFAULT;
    c->version=SCOUT_PROFILE_CONFIG_VERSION;
    return true;
}
static bool scout_profile_config_valid(const scout_profile_config_t *c) {
    return (c->version>=1 && c->version<=SCOUT_PROFILE_CONFIG_VERSION) && c->profile_limit>=1 && c->profile_limit<=24 &&
        c->timeline_limit>=1 && c->timeline_limit<=48 && !(c->policy & ~15u) &&
        c->retention_days<=3650 && c->min_mhz>=SCOUT_PROFILE_MIN_MHZ && c->max_mhz<=SCOUT_PROFILE_MAX_MHZ && c->min_mhz<=c->max_mhz &&
        scout_profile_timeout_ok(c->detection_timeout_s) &&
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
