/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#undef SCOUT_RUST_CORE
#include "../../main/families/c5_c6_c61/scout_remote_id.h"
typedef int nvs_handle_t;
typedef int esp_err_t;
enum { ESP_OK, NVS_READONLY, NVS_READWRITE };
static unsigned char blob[1024];
static size_t blob_size;
static bool fail_commit;
static unsigned writes;
static esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *h) { (void)name;(void)mode;*h=1;return ESP_OK; }
static esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *p,size_t n) {
    (void)h;(void)key;assert(n<=sizeof(blob));memcpy(blob,p,n);blob_size=n;writes++;return ESP_OK;
}
static esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *p,size_t *n) {
    (void)h;(void)key;if (*n<blob_size) return 99;memcpy(p,blob,blob_size);*n=blob_size;return ESP_OK;
}
static esp_err_t nvs_commit(nvs_handle_t h) { (void)h;return fail_commit ? 99 : ESP_OK; }
static void nvs_close(nvs_handle_t h) { (void)h; }
#define ESP_PLATFORM
#define SCOUT_ALERT_RAM
#include "../../main/families/c5_c6_c61/scout_fleet.h"
int main(void) {
    scout_rid_report_t r = {.operator_id="OP-A",.id="AIR-A",.meta=SCOUT_RID_DECODED};
    scout_fleet_dirty = scout_fleet_observe(&scout_fleet,&r);
    scout_fleet.entry[0].friendly=1;
    fail_commit=true; assert(!scout_fleet_save() && scout_fleet_dirty);
    fail_commit=false; assert(scout_fleet_save() && !scout_fleet_dirty);
    scout_fleet=(scout_fleet_t){0};scout_fleet_load();
    assert(scout_fleet.count==1 && scout_fleet.entry[0].friendly && !strcmp(scout_fleet.entry[0].operator_id,"OP-A"));
    /* Flash writes are bounded even if IDs change every packet. */
    writes=0;scout_fleet_dirty=true;scout_fleet_checkpoint(1000000);
    scout_fleet_dirty=true;scout_fleet_checkpoint(2000000);assert(writes==1 && scout_fleet_dirty);
    scout_fleet_checkpoint(61000000);assert(writes==2 && !scout_fleet_dirty);
    scout_fleet_t corrupt=scout_fleet;
    corrupt.count=255;memcpy(blob,&corrupt,sizeof(corrupt));scout_fleet_load();assert(!scout_fleet.count);
    corrupt.count=1;memset(corrupt.entry[0].operator_id,'X',21);
    memcpy(blob,&corrupt,sizeof(corrupt));scout_fleet_load();assert(!scout_fleet.count);
    blob_size--;scout_fleet_load();assert(!scout_fleet.count);
    puts("PASS: fleet NVS round trip, commit failure, write throttle and corrupt record rejection");
}
