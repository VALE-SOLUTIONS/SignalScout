#!/usr/bin/env python3
"""Run the actual Signal Log storage code with a fake NVS and a temporary SD directory."""
import os
import sys
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1] / 'firmware-src'
source = r'''
#define _CRT_SECURE_NO_WARNINGS
#include <assert.h>
#include <stdio.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
static int test_open(const char *path,int flags,int mode){
    (void)mode;return _open(path,flags|_O_BINARY,_S_IREAD|_S_IWRITE);
}
#define open test_open
#define close _close
#define fdopen _fdopen
#define fsync _commit
#define unlink _unlink
#endif
#include "nvs.h"
#include "scout_rid_fields.h"
#define ESP_PLATFORM
#include "scout_rid_log.h"
#undef ESP_PLATFORM
#include "scout_log_storage.h"

static scout_log_t stored, pending;
static bool present, nvs_ok=true, sd_ok=true;
esp_err_t nvs_open(const char *name,int mode,nvs_handle_t *h){
    (void)mode;
    if(!strcmp(name,"rid_history")) {*h=2;return ESP_OK;}
    assert(!strcmp(name,"cyd"));*h=1;return ESP_OK;
}
void nvs_close(nvs_handle_t h){assert(h==1 || h==2);}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *value,size_t len){
    assert(h==1 && !strcmp(key,"signal_log_v2") && len==sizeof(pending));
    memcpy(&pending,value,len);return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *value,size_t *len){
    assert(h==1 && !strcmp(key,"signal_log_v2") && *len==sizeof(stored));
    if(!present)return ESP_FAIL;
    memcpy(value,&stored,*len);return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h){
    assert(h==1 || h==2);if(!nvs_ok)return ESP_FAIL;
    if(h==1){stored=pending;present=true;}
    return ESP_OK;
}
esp_err_t nvs_erase_all(nvs_handle_t h){assert(h==2);return ESP_OK;}
esp_err_t cyd_sd_access(esp_err_t (*action)(const char *,void *),void *ctx){return sd_ok?action(".",ctx):ESP_FAIL;}
int main(void){
    char status[40], line[280];
    scout_log_record(SCOUT_LOG_ANALOG,5769,44,1000000);
    scout_log_set_name(0,"Camera");scout_log_set_alarm(0,false);
    scout_log_checkpoint(1000000);
    /* The clock is set after the detection: its real time still comes out. */
    clock_boot(&scout_clock,scout_log.run);
    scout_clock.zone_minutes=-300;
    clock_set(&scout_clock,1796941717u,10);
    scout_log_record(SCOUT_LOG_ANALOG,5769,45,2000000);
    scout_log_lost(SCOUT_LOG_ANALOG,5769,5000000);
    scout_log_checkpoint(5000000);
    scout_log=(scout_log_t){.run=1}; scout_log_intervals_ready=false;
    scout_log_load();
    clock_boot(&scout_clock,scout_log.run);
    assert(scout_log.run==2 && scout_log.profile_count==1);
    assert(scout_log.profiles[0].first.seconds==1 && scout_log.profiles[0].last_start.seconds==1);
    assert(scout_log.profiles[0].last_end.seconds==5 && scout_log.profiles[0].strength==45);
    const scout_rid_entry_t rid={.packet={.transport=3,.report={.id="RID-SD-TEST"}},.first_seen=2000000,.seen=2000000,.packets=1};
    scout_rid_log_observe(&rid,scout_log.run,2000000);
    sd_ok=false;
    scout_log_save_to_sd(status,sizeof(status));
    assert(strstr(status,"Save failed") && scout_log.profile_count==1 && stored.profile_count==1 && scout_rid_log_count==1);
    sd_ok=true;
    FILE *file=fopen("SC000001.CSV","wb");assert(file);fputs("keep me",file);assert(!fclose(file));
    nvs_ok=false;
    assert(!scout_log_clear() && scout_log.profile_count==1);
    scout_log_save_to_sd(status,sizeof(status));
    assert(strstr(status,"Saved SC000002.CSV") && scout_log.profile_count==1 && stored.profile_count==1 && scout_rid_log_count==1);
    nvs_ok=true;
    scout_log_save_to_sd(status,sizeof(status));
    assert(!strcmp(status,"Saved SC000003.CSV + RID JSONL") && scout_log.profile_count==1 && stored.profile_count==1 && scout_rid_log_count==1);
    assert(!strcmp(scout_log.preferences[0].name,"Camera") && scout_log.preferences[0].muted);
    assert(scout_log_profile_intervals(0,(uint8_t[SCOUT_LOG_INTERVAL_CAP]){0},SCOUT_LOG_INTERVAL_CAP)==1);
    char json[2048];
    file=fopen("RI000003.JSONL","rb");assert(file && fgets(json,sizeof(json),file));
    assert(strstr(json,"\"Aircraft identifier\":\"RID-SD-TEST\"") && fgetc(file)==EOF);fclose(file);
    file=fopen("SC000001.CSV","rb");assert(file && fgets(line,sizeof(line),file) && !strcmp(line,"keep me"));fclose(file);
    file=fopen("SC000003.CSV","rb");assert(file && fgets(line,sizeof(line),file));
    assert(fgets(line,sizeof(line),file) && !strcmp(line,"Analog video,5.8 GHz,5769,45,dB above floor,1,1,1,1,1,5,2026-12-10T17:28:28-05:00,2026-12-10T17:28:28-05:00,2026-12-10T17:28:32-05:00\r\n"));
    assert(fgetc(file)==EOF);fclose(file);
    /* Profile identities are exact: adjacent frequencies never merge. */
    scout_log=(scout_log_t){.run=1}; scout_log_intervals_ready=false; scout_log_ensure();
    const unsigned seen[]={5800,5805,5806,5809,5800,5809};
    for(unsigned i=0;i<6;i++)scout_log_record(SCOUT_LOG_ANALOG,seen[i],40+i,(20+i)*1000000LL);
    assert(scout_log.profile_count==4 && scout_log.profiles[0].mhz==5800 && scout_log.profiles[0].strength==44);
    assert(scout_log.profiles[0].first.seconds==20 && scout_log.profiles[0].last_start.seconds==20);
    scout_log_lost(SCOUT_LOG_ANALOG,5809,30000000);
    assert(scout_log.profiles[3].last_end.seconds==30);
    scout_log_record(SCOUT_LOG_ANALOG,5819,40,31000000);
    scout_log_record(SCOUT_LOG_ANALOG,5780,40,32000000);
    scout_log_record(SCOUT_LOG_DIGITAL,5800,40,33000000);
    assert(scout_log.profile_count==7);
    assert(scout_log_list_count()>=1);
    scout_log_set_mode(SCOUT_LOG_MODE_CHRONO);
    assert(scout_log_list_count()>=1);
    scout_log_set_mode(SCOUT_LOG_MODE_SIGNAL);
    assert(scout_log_list_count()==7);
    puts("PASS: reboot persistence, first/last/lost times, SD failure, archive collision, exact frequency/type identities, and non-destructive verified export");
}
'''

with tempfile.TemporaryDirectory(prefix='scout-log-') as temp:
    folder = Path(temp)
    (folder / 'esp_err.h').write_text('#pragma once\ntypedef int esp_err_t;\n#define ESP_OK 0\n#define ESP_FAIL (-1)\n')
    (folder / 'nvs.h').write_text('''#pragma once
#include <stddef.h>
#include "esp_err.h"
typedef int nvs_handle_t;
enum {NVS_READONLY,NVS_READWRITE};
esp_err_t nvs_open(const char *,int,nvs_handle_t *);
void nvs_close(nvs_handle_t);
esp_err_t nvs_set_blob(nvs_handle_t,const char *,const void *,size_t);
esp_err_t nvs_get_blob(nvs_handle_t,const char *,void *,size_t *);
esp_err_t nvs_commit(nvs_handle_t);
esp_err_t nvs_erase_all(nvs_handle_t);
''')
    if os.name == 'nt':
        (folder / 'unistd.h').write_text('#include <io.h>\n')
    (folder / 'test.c').write_text(source)
    includes = [folder, root / 'main/families/c5_c6_c61', root / 'components/cyd_c5/include']
    if cl := shutil.which('cl'):
        exe = folder / 'test.exe'
        command = [cl, '/nologo', '/std:c11', '/O2', *['/I' + str(p) for p in includes], 'test.c', '/Fe:' + str(exe)]
    else:
        exe = folder / 'test'
        cc = shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
        if not cc:
            raise SystemExit('Activate a host C compiler')
        command = [cc, '-std=gnu11', '-O2', '-UNDEBUG', *['-I' + str(p) for p in includes], 'test.c', '-o', str(exe)]
    subprocess.run(command, cwd=folder, check=True)
    if '--compile-only' not in sys.argv:
        subprocess.run([str(exe)], cwd=folder, check=True)
    else:
        print('PASS: signal log storage C harness compiled (execution not attempted)')
