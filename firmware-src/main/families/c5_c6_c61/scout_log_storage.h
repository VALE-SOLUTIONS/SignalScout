/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <errno.h>
#include <stddef.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "nvs.h"
#include "cyd_wallpaper.h"
#include "scout_signal_log.h"
#include "scout_rid_log.h"

static void scout_rid_log_contact(const scout_rid_entry_t *entry,int64_t now) {
    scout_rid_log_observe(entry,scout_log.run,now);
}

static bool scout_log_fault;
static int64_t scout_log_flush_at;

static bool scout_log_store(const scout_log_t *data) {
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("cyd", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, "signal_log_v2", data, sizeof(*data));
        if (err == ESP_OK) err = nvs_commit(nvs);
        nvs_close(nvs);
    }
    scout_log_fault = err != ESP_OK;
    return !scout_log_fault;
}

static bool scout_log_validate(const scout_log_t *saved) {
    if (!saved->run || saved->profile_count > SCOUT_LOG_PROFILE_CAP) return false;
    if (saved->mode > SCOUT_LOG_MODE_SIGNAL) return false;
    for (unsigned i = 0; i < saved->profile_count; ++i) {
        if (saved->profiles[i].kind >= sizeof(scout_log_names) / sizeof(scout_log_names[0])) return false;
        if (saved->profiles[i].open_interval != SCOUT_LOG_NONE &&
            saved->profiles[i].open_interval >= SCOUT_LOG_INTERVAL_CAP) return false;
    }
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; ++i) {
        const uint8_t p = saved->intervals[i].profile;
        if (p != SCOUT_LOG_NONE && p >= saved->profile_count) return false;
    }
    return true;
}

static void scout_log_load(void) {
    nvs_handle_t nvs;
    if (nvs_open("cyd", NVS_READONLY, &nvs) != ESP_OK) {
        scout_log_reset_intervals();
        return;
    }
    scout_log_t saved = {0};
    size_t size = sizeof(saved);
    const esp_err_t err = nvs_get_blob(nvs, "signal_log_v2", &saved, &size);
    nvs_close(nvs);
    if (err != ESP_OK || (size != sizeof(saved) && size != offsetof(scout_log_t, preferences)) || !scout_log_validate(&saved)) {
        scout_log_reset_intervals();
        return;
    }
    for (unsigned i = 0; i < saved.profile_count; i++) {
        saved.preferences[i].name[sizeof(saved.preferences[i].name)-1] = 0;
        saved.preferences[i].muted = saved.preferences[i].muted == 1;
        /* A reboot is a new observation session, never continue an old open interval. */
        saved.profiles[i].open_interval = SCOUT_LOG_NONE;
    }
    scout_log = saved;
    scout_log_intervals_ready = true;
    scout_log.run++;
    scout_log_dirty = scout_log.profile_count != 0;
    scout_log_urgent = scout_log_dirty;
}

static void scout_log_checkpoint(int64_t now) {
    if (!scout_log_dirty || (now < scout_log_flush_at && (!scout_log_urgent || scout_log_fault))) return;
    const bool saved = scout_log_store(&scout_log);
    scout_log_dirty = !saved;
    scout_log_urgent = false;
    scout_log_flush_at = now + (saved ? 300000000 : 5000000);
}

static bool scout_log_clear(void) {
    const uint8_t mode = scout_log.mode;
    scout_log_t empty = {.run=scout_log.run, .mode=mode};
    for (unsigned i = 0; i < SCOUT_LOG_INTERVAL_CAP; i++) empty.intervals[i].profile = SCOUT_LOG_NONE;
    if (!scout_log_store(&empty)) return false;
    scout_log = empty;
    scout_log_intervals_ready = true;
    scout_log_dirty = scout_log_urgent = scout_log_overflow = false;
    return true;
}

static bool scout_log_path_absent(const char *path) {
    struct stat info;
    errno = 0;
    return stat(path,&info) != 0 && errno == ENOENT;
}

static int scout_log_csv_row(char *line, size_t capacity, const scout_log_profile_t *entry) {
    char mhz[8] = "", level[16] = "", loss[30] = ",";
    if (entry->mhz) snprintf(mhz,sizeof(mhz),"%u",entry->mhz);
    if (entry->strength != SCOUT_LOG_NO_LEVEL) snprintf(level,sizeof(level),"%ld",(long)entry->strength);
    if (entry->last_end.run) snprintf(loss,sizeof(loss),"%lu,%lu",(unsigned long)entry->last_end.run,(unsigned long)entry->last_end.seconds);
    char first[32], seen[32], lost[32];
    clock_iso(&scout_clock,clock_at(&scout_clock,entry->first.run,entry->first.seconds),first);
    clock_iso(&scout_clock,clock_at(&scout_clock,entry->last_start.run,entry->last_start.seconds),seen);
    clock_iso(&scout_clock,clock_at(&scout_clock,entry->last_end.run,entry->last_end.seconds),lost);
    return snprintf(line,capacity,"%s,%s,%s,%s,%s,%lu,%lu,%lu,%lu,%s,%s,%s,%s\r\n",
        scout_log_names[entry->kind],scout_log_band(entry->kind,entry->mhz),mhz,level,
        level[0] ? scout_log_strength_unit(entry->kind) : "",(unsigned long)entry->first.run,
        (unsigned long)entry->first.seconds,(unsigned long)entry->last_start.run,(unsigned long)entry->last_start.seconds,loss,first,seen,lost);
}

static esp_err_t scout_log_export(const char *root, void *context) {
    static const char header[] = "Signal,Band,MHz,Strength,Unit,First boot,First seconds,LastDetectStart boot,LastDetectStart seconds,LastDetectEnd boot,LastDetectEnd seconds,First time,LastDetectStart time,LastDetectEnd time\r\n";
    char *name = context;
    char archive[64], temporary[64], rid_archive[64], rid_temporary[64];
    unsigned file_number;
    for (file_number = 1; file_number <= 999999; ++file_number) {
        snprintf(archive,sizeof(archive),"%s/SC%06u.CSV",root,file_number);
        snprintf(temporary,sizeof(temporary),"%s/SC%06u.TMP",root,file_number);
        snprintf(rid_archive,sizeof(rid_archive),"%s/RI%06u.JSONL",root,file_number);
        snprintf(rid_temporary,sizeof(rid_temporary),"%s/RI%06u.TMP",root,file_number);
        if (scout_log_path_absent(archive) && scout_log_path_absent(temporary) &&
            scout_log_path_absent(rid_archive) && scout_log_path_absent(rid_temporary)) break;
        if (errno != ENOENT && errno != 0) return ESP_FAIL;
    }
    if (file_number > 999999) return ESP_FAIL;
    const int fd = open(temporary,O_WRONLY | O_CREAT | O_EXCL,0666);
    if (fd < 0) return ESP_FAIL;
    FILE *file = fdopen(fd,"wb");
    bool ok = file && fputs(header,file) >= 0;
    char line[280], readback[280];
    for (unsigned i = 0; ok && i < scout_log.profile_count; ++i) {
        const int len = scout_log_csv_row(line,sizeof(line),&scout_log.profiles[i]);
        ok = len > 0 && len < (int)sizeof(line) && fputs(line,file) >= 0;
    }
    if (file) {
        ok = ok && fflush(file) == 0 && fsync(fd) == 0;
        if (fclose(file)) ok = false;
    } else close(fd);
    if (ok) {
        file = fopen(temporary,"rb");
        ok = file && fgets(readback,sizeof(readback),file) && !strcmp(readback,header);
        for (unsigned i = 0; ok && i < scout_log.profile_count; ++i) {
            scout_log_csv_row(line,sizeof(line),&scout_log.profiles[i]);
            ok = fgets(readback,sizeof(readback),file) && !strcmp(readback,line);
        }
        if (file) {
            ok = ok && fgetc(file) == EOF && !ferror(file);
            if (fclose(file)) ok = false;
        }
    }
    bool rid_owned=false, rid_renamed=false;
    if(ok){
        const int rid_fd=open(rid_temporary,O_WRONLY|O_CREAT|O_EXCL,0666);
        if(rid_fd<0)ok=false;
        else {
            rid_owned=true;FILE *rid=fdopen(rid_fd,"wb");ok=rid!=NULL;
            uint32_t expected=2166136261u;size_t expected_size=0;
            for(unsigned i=0;ok && i<scout_rid_log_count;i++)
                ok=scout_rid_log_json_checked(rid,&scout_rid_log_entries[i],&expected,&expected_size);
            if(rid){ok=ok && fflush(rid)==0 && fsync(rid_fd)==0;if(fclose(rid))ok=false;}
            else close(rid_fd);
            if(ok){
                rid=fopen(rid_temporary,"rb");ok=rid!=NULL;
                if(rid){uint32_t actual=2166136261u;size_t actual_size=0;int c;
                    while((c=fgetc(rid))!=EOF){actual=(actual^(uint8_t)c)*16777619u;actual_size++;}
                    ok=!ferror(rid) && actual==expected && actual_size==expected_size;
                    if(fclose(rid))ok=false;
                }
            }
        }
    }
    if(ok){ok=rename(rid_temporary,rid_archive)==0;rid_renamed=ok;}
    if (ok && rename(temporary,archive) == 0) {
        snprintf(name,13,"SC%06u.CSV",file_number);
        return ESP_OK;
    }
    unlink(temporary);
    if(rid_owned)unlink(rid_temporary);
    if(rid_renamed)unlink(rid_archive);
    return ESP_FAIL;
}

static void scout_log_save_to_sd(char *status, size_t capacity) {
    char name[13] = "";
    if (cyd_sd_access(scout_log_export,name) != ESP_OK)
        snprintf(status,capacity,"Save failed. Log kept.");
    else
        snprintf(status,capacity,"Saved %s + RID JSONL",name);
}
