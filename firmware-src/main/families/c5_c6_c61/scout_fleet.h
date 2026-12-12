/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "scout_remote_id.h"
#define SCOUT_FLEET_CAPACITY 12
/* Exact operator type + ID, not a hash and never a MAC. Broadcast IDs are unauthenticated. */
typedef struct {
    char operator_id[21], aircraft_id[21];
    uint8_t operator_type, ua_type, friendly;
} scout_fleet_entry_t;
typedef struct { uint8_t version, count; scout_fleet_entry_t entry[SCOUT_FLEET_CAPACITY]; } scout_fleet_t;
static SCOUT_ALERT_RAM scout_fleet_t scout_fleet;
static bool scout_fleet_dirty;

static inline int scout_fleet_find(const scout_fleet_t *fleet, const scout_rid_report_t *r) {
    if (!r->operator_id[0]) return -1;
    for (unsigned i = 0; i < fleet->count; i++)
        if (fleet->entry[i].operator_type == r->operator_type &&
            !strcmp(fleet->entry[i].operator_id, r->operator_id)) return (int)i;
    return -1;
}
static inline bool scout_fleet_observe(scout_fleet_t *fleet, const scout_rid_report_t *r) {
    if (!r->operator_id[0]) return false;
    int slot = scout_fleet_find(fleet, r);
    const bool created = slot < 0;
    if (slot < 0) {
        /* Full means full: never silently discard a saved friend. */
        if (fleet->count >= SCOUT_FLEET_CAPACITY) return false;
        slot = (int)fleet->count++;
        fleet->entry[slot] = (scout_fleet_entry_t){.operator_type=r->operator_type};
        memcpy(fleet->entry[slot].operator_id,r->operator_id,sizeof(r->operator_id));
    }
    scout_fleet_entry_t *e = &fleet->entry[slot];
    bool changed = created || !fleet->version;
    fleet->version = 1;
    if (r->id[0] && strcmp(e->aircraft_id,r->id)) {
        memcpy(e->aircraft_id,r->id,sizeof(r->id)); changed = true;
    }
    if ((r->meta & SCOUT_RID_BASIC) && e->ua_type != r->ua_type) { e->ua_type = r->ua_type; changed = true; }
    return changed;
}
static inline bool scout_fleet_friend(const scout_rid_packet_t *p) {
    if (p->title || !(p->report.meta & SCOUT_RID_DECODED)) return false;
    const int i = scout_fleet_find(&scout_fleet,&p->report);
    return i >= 0 && scout_fleet.entry[i].friendly;
}

#ifdef ESP_PLATFORM
static bool scout_fleet_save(void) {
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("cyd",NVS_READWRITE,&nvs);
    if (err != ESP_OK) return false;
    scout_fleet.version = 1;
    err = nvs_set_blob(nvs,"fleet_v1",&scout_fleet,sizeof(scout_fleet));
    if (err == ESP_OK) err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err == ESP_OK) scout_fleet_dirty = false;
    return err == ESP_OK;
}
static void scout_fleet_load(void) {
    nvs_handle_t nvs;
    size_t size = sizeof(scout_fleet);
    if (nvs_open("cyd",NVS_READONLY,&nvs) != ESP_OK) return;
    esp_err_t err = nvs_get_blob(nvs,"fleet_v1",&scout_fleet,&size);
    nvs_close(nvs);
    bool valid = err == ESP_OK && size == sizeof(scout_fleet) && scout_fleet.version == 1 &&
                 scout_fleet.count <= SCOUT_FLEET_CAPACITY;
    for (unsigned i = 0; valid && i < scout_fleet.count; i++) {
        const scout_fleet_entry_t *e = &scout_fleet.entry[i];
        valid = e->operator_id[0] && e->operator_id[20] == 0 && e->aircraft_id[20] == 0 && e->friendly <= 1;
    }
    if (!valid) scout_fleet = (scout_fleet_t){0};
}
static void scout_fleet_checkpoint(int64_t now) {
    static int64_t saved;
    if (scout_fleet_dirty && (!saved || now - saved >= 60000000)) {
        saved = now; (void)scout_fleet_save();
    }
}
#endif
