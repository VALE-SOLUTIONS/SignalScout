/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "scout_profile_config.h"
#include "scout_auth_devices.h"
#include "nvs_flash.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
static bool scout_profile_config_fault;
static bool scout_retention_clock_approved;
static bool scout_profile_config_save(void) {
    nvs_handle_t nvs;
    esp_err_t err=nvs_open("cyd",NVS_READWRITE,&nvs);
    if(err==ESP_OK) {
        err=nvs_set_blob(nvs,"profiles_cfg_v1",&scout_profile_config,sizeof(scout_profile_config));
        if(err==ESP_OK) err=nvs_commit(nvs);
        nvs_close(nvs);
    }
    scout_profile_config_fault=err!=ESP_OK;
    return !scout_profile_config_fault;
}
static void scout_profile_storage_load(void) {
    scout_profile_config_t saved={0};
    nvs_handle_t nvs; size_t size=sizeof(saved);
    bool valid=false,may_store=false;
    esp_err_t err=nvs_open("cyd",NVS_READONLY,&nvs);
    if(err==ESP_OK) {
        err=nvs_get_blob(nvs,"profiles_cfg_v1",&saved,&size);
        valid=err==ESP_OK && size==sizeof(saved) && scout_profile_config_valid(&saved);
        may_store=err==ESP_OK || err==ESP_ERR_NVS_NOT_FOUND || err==ESP_ERR_NVS_INVALID_LENGTH;
        nvs_close(nvs);
    } else may_store=err==ESP_ERR_NVS_NOT_FOUND;
    if(valid) {
        const bool migrated=scout_profile_config_migrate(&saved);
        scout_profile_config=saved;
        if(migrated)scout_profile_config_save();
        return;
    }
    nvs_stats_t stats={0};
    const unsigned available=nvs_get_stats(NULL,&stats)==ESP_OK ? stats.free_entries*32 : 0;
    scout_profile_config=scout_profile_config_defaults(heap_caps_get_free_size(MALLOC_CAP_8BIT),available);
    if(may_store)scout_profile_config_save(); /* Never overwrite unreadable existing configuration after an I/O failure. */
    else scout_profile_config_fault=true;
}
/* Authorized-device registry: one small NVS blob, read into / written from a caller-owned scout_auth_t
 * (stack), so it costs no static RAM. A missing key is empty; an unreadable, wrong-version or corrupt
 * blob also reads as empty (LOAD_BAD) and is only replaced when the user changes the list. */
static scout_auth_load_t scout_auth_load(scout_auth_t *r) {
    nvs_handle_t nvs; size_t size=sizeof(*r);
    scout_auth_init(r);
    if(nvs_open("cyd",NVS_READONLY,&nvs)!=ESP_OK) return SCOUT_AUTH_LOAD_EMPTY;
    scout_auth_t saved;
    const esp_err_t err=nvs_get_blob(nvs,"auth_dev_v1",&saved,&size);
    nvs_close(nvs);
    if(err==ESP_ERR_NVS_NOT_FOUND) return SCOUT_AUTH_LOAD_EMPTY;
    if(err!=ESP_OK || size!=sizeof(saved) || !scout_auth_valid(&saved)) return SCOUT_AUTH_LOAD_BAD;
    *r=saved;
    return SCOUT_AUTH_LOAD_OK;
}
static bool scout_auth_save(const scout_auth_t *r) {
    nvs_handle_t nvs;
    esp_err_t err=nvs_open("cyd",NVS_READWRITE,&nvs);
    if(err==ESP_OK) {
        err=nvs_set_blob(nvs,"auth_dev_v1",r,sizeof(*r));
        if(err==ESP_OK) err=nvs_commit(nvs);
        nvs_close(nvs);
    }
    return err==ESP_OK;
}
/* Factory reset means all onboard NVS settings, profiles, RID history and calibration.
 * Firmware and removable SD archives are intentionally not erased. */
static bool scout_profile_factory_reset(void) {
    if(nvs_flash_erase()!=ESP_OK) return false;
    memset(&scout_log,0,sizeof(scout_log));
    scout_log_live_clear();
    esp_restart();
    return true;
}
static void scout_profile_retention(int64_t now) {
    static int64_t next;
    if(now<next) return;
    next=now+60000000;
    if(!scout_profile_config.retention_days || !scout_retention_clock_approved) return;
    const uint32_t utc=clock_at(&scout_clock,scout_log.run,(uint32_t)(now/1000000));
    if(!utc) return; /* Unknown dates are never guessed or erased. */
    for(unsigned i=scout_log.profile_count;i>0;i--) {
        const scout_log_profile_t *p=&scout_log.profiles[i-1];
        if(scout_log_live && scout_log_live[i-1].active) continue;
        const scout_log_stamp_t stamp=scout_log_stamp_key(p->last_end)>scout_log_stamp_key(p->last_start)?p->last_end:p->last_start;
        const uint32_t last=clock_at(&scout_clock,stamp.run,stamp.seconds);
        if(last && utc>last && utc-last>(uint32_t)scout_profile_config.retention_days*86400u) scout_log_forget(i-1);
    }
}
