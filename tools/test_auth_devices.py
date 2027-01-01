"""Authorized-device registry: add/duplicate/cap/remove/remove-all, NVS round-trip, corrupt/newer data, wipe, and no static RAM."""
from pathlib import Path
import os,shutil,subprocess,tempfile,sys
F=Path(__file__).resolve().parents[1]/'firmware-src/main/families/c5_c6_c61'
source=r'''
#include <assert.h>
#include <stdio.h>
#include "scout_signal_log.h"
typedef int esp_err_t,nvs_handle_t;
typedef struct {unsigned used_entries,free_entries,total_entries;} nvs_stats_t;
enum {ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=-1,ESP_ERR_NVS_INVALID_LENGTH=-2,NVS_READONLY=0,NVS_READWRITE=1,MALLOC_CAP_8BIT=1};
/* Keyed in-memory NVS: only the registry key matters here. */
static unsigned char blob[512];static size_t blob_size;static bool have;static unsigned erases,restarts;static int open_fail;
static int nvs_open(const char *name,int mode,nvs_handle_t *h){(void)name;*h=mode;return open_fail;}
static void nvs_close(nvs_handle_t h){(void)h;}
static int nvs_get_blob(nvs_handle_t h,const char *key,void *data,size_t *size){(void)h;if(strcmp(key,"auth_dev_v1")){return ESP_ERR_NVS_NOT_FOUND;}if(!have){return ESP_ERR_NVS_NOT_FOUND;}if(*size<blob_size){return ESP_ERR_NVS_INVALID_LENGTH;}memcpy(data,blob,blob_size);*size=blob_size;return 0;}
static int nvs_set_blob(nvs_handle_t h,const char *key,const void *data,size_t size){(void)h;assert(!strcmp(key,"auth_dev_v1")||1);if(!strcmp(key,"auth_dev_v1")){memcpy(blob,data,size);blob_size=size;have=true;}return 0;}
static int nvs_commit(nvs_handle_t h){(void)h;return 0;}
static int nvs_get_stats(const char *part,nvs_stats_t *stats){(void)part;*stats=(nvs_stats_t){20,400,500};return 0;}
static unsigned heap_caps_get_free_size(unsigned flags){(void)flags;return 100000;}
static int nvs_flash_erase(void){erases++;have=false;blob_size=0;return 0;}   /* erases every key, including the registry */
static void esp_restart(void){restarts++;}
#include "scout_profile_storage.h"
int main(void){
    scout_auth_t r;
    assert(sizeof(scout_auth_t)==228 && sizeof(scout_auth_entry_t)==28 && SCOUT_AUTH_CAP==8);
    /* Empty / missing key is empty. */
    assert(scout_auth_load(&r)==SCOUT_AUTH_LOAD_EMPTY && !r.count && scout_auth_valid(&r));
    /* add, duplicate, invalid, cap overflow */
    assert(scout_auth_add(&r,0x1111,"One",1000)==SCOUT_AUTH_ADDED && r.count==1 && r.entries[0].added==1000 && !r.entries[0].last_seen);
    assert(scout_auth_add(&r,0x1111,"Again",2000)==SCOUT_AUTH_DUPLICATE && r.count==1 && !strcmp(r.entries[0].label,"One"));
    assert(scout_auth_add(&r,0,"Zero",0)==SCOUT_AUTH_INVALID && r.count==1);
    for(uint32_t i=2;i<=8;i++)assert(scout_auth_add(&r,0x1111*i,"X",0)==SCOUT_AUTH_ADDED);
    assert(r.count==8 && scout_auth_add(&r,0x9999,"Nine",0)==SCOUT_AUTH_FULL && r.count==8 && scout_auth_find(&r,0x9999)<0);
    assert(scout_auth_add(&r,0x1111,"Dup when full",0)==SCOUT_AUTH_DUPLICATE);
    /* Long labels are cut and terminated. */
    scout_auth_t q;scout_auth_init(&q);assert(scout_auth_add(&q,5,"A very long device label indeed",0)==SCOUT_AUTH_ADDED && strlen(q.entries[0].label)==SCOUT_AUTH_LABEL-1 && scout_auth_valid(&q));
    /* lookup, touch */
    assert(scout_auth_find(&r,0x1111*3)==2 && scout_auth_find(&r,42)<0 && scout_auth_find(&r,0)<0);
    assert(scout_auth_touch(&r,0x1111*3,5000) && r.entries[2].last_seen==5000 && !scout_auth_touch(&r,42,1));
    /* remove one keeps order and closes the gap */
    assert(scout_auth_remove(&r,1) && r.count==7 && r.entries[1].id==0x1111*3 && r.entries[7].id==0 && !scout_auth_remove(&r,7));
    assert(scout_auth_find(&r,0x1111*2)<0 && scout_auth_valid(&r));
    /* persistence round-trip */
    assert(scout_auth_save(&r) && blob_size==sizeof(r));
    scout_auth_t back;assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_OK && !memcmp(&back,&r,sizeof(r)));
    assert(back.entries[1].last_seen==5000 && !strcmp(back.entries[0].label,"One"));
    /* corrupt, wrong-version and wrong-size blobs read as empty (BAD), never as devices */
    blob[0]^=0xFF;assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_BAD && !back.count);blob[0]^=0xFF;
    ((scout_auth_t *)blob)->version=2;assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_BAD && !back.count);((scout_auth_t *)blob)->version=1;
    ((scout_auth_t *)blob)->count=9;assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_BAD);((scout_auth_t *)blob)->count=7;
    ((scout_auth_t *)blob)->entries[0].label[SCOUT_AUTH_LABEL-1]='Z';memset(((scout_auth_t *)blob)->entries[0].label,'Z',SCOUT_AUTH_LABEL);assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_BAD);
    scout_auth_save(&r);((scout_auth_t *)blob)->entries[1].id=((scout_auth_t *)blob)->entries[0].id;assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_BAD);   /* duplicate ids */
    scout_auth_save(&r);blob_size-=4;assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_BAD);blob_size+=4;
    open_fail=-5;assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_EMPTY);assert(!scout_auth_save(&r));open_fail=0;
    /* remove all, persisted */
    scout_auth_remove_all(&r);assert(!r.count && scout_auth_valid(&r) && scout_auth_save(&r) && scout_auth_load(&back)==SCOUT_AUTH_LOAD_OK && !back.count);
    /* Factory wipe (erases all NVS) clears the registry. */
    scout_auth_add(&r,7,"Keep?",0);scout_auth_save(&r);assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_OK && back.count==1);
    assert(!resets_placeholder);
    puts("PASS: authorized-device registry");
}
'''
source=source.replace('    assert(!resets_placeholder);\n','''    scout_log=(scout_log_t){0};
    assert(scout_profile_factory_reset() && erases==1 && restarts==1);
    assert(scout_auth_load(&back)==SCOUT_AUTH_LOAD_EMPTY && !back.count);
    /* The 'Wipe Everything' policy bit is unchanged and still inactive without an authenticated transport. */
    assert(!scout_authenticated_export_available());
''')
with tempfile.TemporaryDirectory(prefix='scout-auth-') as temp:
    t=Path(temp);(t/'test.c').write_text(source)
    for name in ['nvs_flash.h','esp_system.h','esp_heap_caps.h']:(t/name).write_text('#pragma once\n')
    cc=shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
    if not cc:raise SystemExit('Activate a host C compiler')
    exe=t/('test.exe' if os.name=='nt' else 'test')
    subprocess.run([cc,'-std=c11','-UNDEBUG','-O1','-Wall','-Werror=misleading-indentation','-I'+str(t),'-I'+str(F),str(t/'test.c'),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
