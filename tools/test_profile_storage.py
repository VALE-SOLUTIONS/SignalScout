"""Run actual capability-config/retention persistence against failing NVS stubs."""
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
static int read_error=ESP_ERR_NVS_NOT_FOUND;
static unsigned writes,erases,restarts;
static scout_profile_config_t stored;
static int nvs_open(const char *name,int mode,nvs_handle_t *h){(void)name;*h=mode;return 0;}
static void nvs_close(nvs_handle_t h){(void)h;}
static int nvs_get_blob(nvs_handle_t h,const char *key,void *data,size_t *size){(void)h;(void)key;if(read_error){return read_error;}memcpy(data,&stored,sizeof(stored));*size=sizeof(stored);return 0;}
static int nvs_set_blob(nvs_handle_t h,const char *key,const void *data,size_t size){(void)h;(void)key;assert(size==sizeof(stored));memcpy(&stored,data,size);writes++;return 0;}
static int nvs_commit(nvs_handle_t h){(void)h;return 0;}
static int nvs_get_stats(const char *part,nvs_stats_t *stats){(void)part;*stats=(nvs_stats_t){20,400,500};return 0;}
static unsigned heap_caps_get_free_size(unsigned flags){(void)flags;return 100000;}
static int nvs_flash_erase(void){erases++;return 0;}
static void esp_restart(void){restarts++;}
#include "scout_profile_storage.h"
int main(void){
    scout_profile_storage_load();assert(writes==1 && scout_profile_config.policy==0);
    stored.profile_limit=18;stored.retention_days=30;stored.policy=SCOUT_POLICY_WIPE_NAMES;
    read_error=0;scout_profile_storage_load();assert(writes==1 && scout_profile_config.profile_limit==18 && scout_profile_config.policy==2);
    read_error=-99;scout_profile_storage_load();assert(writes==1 && scout_profile_config_fault && stored.profile_limit==18);
    /* Version-1 configs: the old 16 s default becomes 5 s once and is rewritten; an explicit 30 s stays; a v2 16 s stays. */
    stored=scout_profile_config_defaults(100000,16000);stored.version=1;stored.detection_timeout_s=16;read_error=0;
    unsigned w=writes;scout_profile_storage_load();
    assert(scout_profile_config.version==3 && scout_profile_config.detection_timeout_s==5 && writes==w+1 && stored.version==3 && stored.detection_timeout_s==5);
    stored.version=1;stored.detection_timeout_s=30;w=writes;scout_profile_storage_load();
    assert(scout_profile_config.detection_timeout_s==30 && stored.version==3 && writes==w+1);
    stored.version=2;stored.detection_timeout_s=16;w=writes;scout_profile_storage_load();
    assert(scout_profile_config.detection_timeout_s==16 && writes==w+1 && stored.version==3);   /* v2 -> v3 rewrite keeps the explicit 16 s */
    stored=scout_profile_config_defaults(100000,16000);stored.version=2;stored.timeline_limit=2;w=writes;scout_profile_storage_load();   /* old entries default -> 16, once */
    assert(scout_profile_config.timeline_limit==16 && stored.version==3 && stored.timeline_limit==16 && writes==w+1);
    stored.version=2;stored.timeline_limit=4;w=writes;scout_profile_storage_load();assert(scout_profile_config.timeline_limit==4 && writes==w+1);   /* other values kept */
    stored.version=3;stored.timeline_limit=2;w=writes;scout_profile_storage_load();assert(scout_profile_config.timeline_limit==2 && writes==w);   /* explicit choice at v3 kept, no rewrite */
    assert(!erases && !restarts); /* Reading/saving policy never executes a policy. */
    scout_profile_config=scout_profile_config_defaults(100000,16000);scout_profile_config.retention_days=7;
    const uint32_t base=CLOCK_EARLIEST+100u*86400u;
    scout_clock=(wall_clock_t){.run=3,.runs={{3,base},{1,base-60u*86400u}}};
    scout_log=(scout_log_t){.run=3,.profile_count=1,.profiles={{.kind=SCOUT_LOG_ANALOG,.mhz=5800,.last_start={2,10},.last_end={1,20},.open_interval=SCOUT_LOG_NONE}}};
    scout_log_reset_intervals();
    scout_retention_clock_approved=false;scout_profile_retention(1000000);assert(scout_log.profile_count==1);
    scout_retention_clock_approved=true;scout_profile_retention(61000000);assert(scout_log.profile_count==1); /* newest observation undatable */
    scout_clock.runs[2]=(clock_run_t){2,base-86400u};
    scout_profile_retention(121000000);assert(scout_log.profile_count==1); /* recent restart beats old loss */
    scout_clock.runs[2].began=base-30u*86400u;
    scout_profile_retention(181000000);assert(scout_log.profile_count==0);
    assert(!erases && !restarts);
    puts("PASS: capability defaults, valid config preservation, I/O-error non-overwrite, inactive policy on save, approved-clock retention, newest-stamp/unknown-date retention");
}
'''
with tempfile.TemporaryDirectory(prefix='scout-profile-storage-') as temp:
    t=Path(temp);(t/'test.c').write_text(source)
    for name in ['nvs_flash.h','esp_system.h','esp_heap_caps.h']:(t/name).write_text('#pragma once\n')
    cc=shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
    if not cc:raise SystemExit('Activate a host C compiler')
    exe=t/('test.exe' if os.name=='nt' else 'test')
    subprocess.run([cc,'-std=c11','-UNDEBUG','-O1','-I'+str(t),'-I'+str(F),str(t/'test.c'),'-o',str(exe)],check=True)
    if '--compile-only' not in sys.argv:subprocess.run([str(exe)],check=True)
    else:print('PASS: profile storage C harness compiled (execution not attempted)')
