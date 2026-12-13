/* SPDX-License-Identifier: GPL-3.0-or-later
 * Per-aircraft RID snapshots. Separate NVS keys bound update size and preserve the existing signal log.
 */
#pragma once
#include "scout_rid_fields.h"
#include <stdlib.h>
#include <stddef.h>
/* shortcut: eight latest contact snapshots, export to SD before recording more aircraft. */
#define SCOUT_RID_LOG_CAPACITY 8
typedef struct {
    uint32_t magic, first_boot, first_seconds, seen_boot, seen_seconds;
    uint32_t packets, location_boot, location_seconds, system_boot, system_seconds;
    uint8_t transports, sources[3][6], channels[3];
    int8_t levels[3];
    scout_rid_packet_t packet;
    uint32_t checksum;
} scout_rid_log_entry_t;
static scout_rid_log_entry_t *scout_rid_log_entries;
static unsigned scout_rid_log_count;
static uint8_t scout_rid_log_dirty;
static int64_t scout_rid_log_next[SCOUT_RID_LOG_CAPACITY];
static bool scout_rid_log_fault, scout_rid_log_full;
static uint32_t scout_rid_log_hash(const void *data,size_t size) {
    const uint8_t *p=data;uint32_t h=2166136261u;
    while(size--)h=(h^*p++)*16777619u;
    return h;
}
static bool scout_rid_log_valid(const scout_rid_log_entry_t *e) {
    return e->magic==0x52494432 && e->first_boot && e->seen_boot && !e->packet.title &&
        e->packet.transport>=1 && e->packet.transport<=3 && !(e->packet.report.wire_mask>>34) &&
        e->packet.report.french_size<=251 && memchr(e->packet.report.id,0,sizeof(e->packet.report.id)) &&
        memchr(e->packet.report.operator_id,0,sizeof(e->packet.report.operator_id)) &&
        memchr(e->packet.report.self_id,0,sizeof(e->packet.report.self_id)) &&
        e->checksum==scout_rid_log_hash(e,offsetof(scout_rid_log_entry_t,checksum));
}
static bool scout_rid_log_allocate(void) {
    if(scout_rid_log_entries)return true;
#if defined(ESP_PLATFORM) && CONFIG_SPIRAM
    scout_rid_log_entries=heap_caps_calloc(SCOUT_RID_LOG_CAPACITY,sizeof(*scout_rid_log_entries),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
#else
    scout_rid_log_entries=calloc(SCOUT_RID_LOG_CAPACITY,sizeof(*scout_rid_log_entries));
#endif
    return scout_rid_log_entries!=NULL;
}
static void scout_rid_log_observe(const scout_rid_entry_t *contact,uint32_t boot,int64_t now) {
    if(contact->packet.title)return;
    if(!scout_rid_log_allocate()){scout_rid_log_fault=true;return;}
    unsigned slot=scout_rid_log_count;
    for(unsigned i=0;i<scout_rid_log_count;i++){
        const scout_rid_packet_t *p=&scout_rid_log_entries[i].packet;
        if ((p->report.id[0] && contact->packet.report.id[0] && !strcmp(p->report.id,contact->packet.report.id)) ||
            (scout_rid_same_radio(p,&contact->packet) && !scout_rid_identity_changed(&p->report,&contact->packet.report))) {slot=i;break;}
    }
    if(slot==SCOUT_RID_LOG_CAPACITY){scout_rid_log_full=true;return;}
    scout_rid_log_entry_t *e=&scout_rid_log_entries[slot];
    if(slot==scout_rid_log_count){
        memset(e,0,sizeof(*e));e->magic=0x52494432;e->first_boot=boot;e->first_seconds=(uint32_t)(contact->first_seen/1000000);
        scout_rid_log_count++;scout_rid_log_next[slot]=now+2000000; /* assemble initial message families first */
    } else if(e->seen_boot==boot && e->seen_seconds==(uint32_t)(contact->seen/1000000) &&
              !memcmp(&e->packet,&contact->packet,sizeof(e->packet)))return;
    e->seen_boot=boot;e->seen_seconds=(uint32_t)(contact->seen/1000000);e->packets=contact->packets;
    if(contact->location_seen){e->location_boot=boot;e->location_seconds=(uint32_t)(contact->location_seen/1000000);}
    if(contact->system_seen){e->system_boot=boot;e->system_seconds=(uint32_t)(contact->system_seen/1000000);}
    const unsigned t=contact->packet.transport-1;
    e->transports|=1u<<t;memcpy(e->sources[t],contact->packet.source,6);e->channels[t]=contact->packet.channel;e->levels[t]=contact->packet.rssi;
    scout_rid_report_t combined=contact->packet.report;
    /* Live contacts already contain assembled fields, even when the last packet was another type. */
    if((combined.wire_mask & (UINT64_C(1)<<5)) || contact->location_seen)combined.fields|=SCOUT_RID_LOCATION_MSG;
    if((combined.wire_mask & (UINT64_C(1)<<23)) || contact->system_seen)combined.fields|=SCOUT_RID_SYSTEM_MSG;
    scout_rid_merge(&combined,&e->packet.report);
    e->packet=contact->packet;e->packet.report=combined;e->packet.title=NULL;
    scout_rid_log_dirty|=1u<<slot;
}

#ifdef ESP_PLATFORM
static void scout_rid_log_load(void) {
    if(!scout_rid_log_allocate()){scout_rid_log_fault=true;return;}
    scout_rid_log_count=0;scout_rid_log_dirty=0;
    nvs_handle_t nvs;if(nvs_open("rid_history",NVS_READONLY,&nvs)!=ESP_OK)return;
    for(unsigned i=0;i<SCOUT_RID_LOG_CAPACITY;i++){
        char key[16];snprintf(key,sizeof(key),"c%u",i);
        scout_rid_log_entry_t saved;size_t size=sizeof(saved);
        if(nvs_get_blob(nvs,key,&saved,&size)==ESP_OK && size==sizeof(saved) && scout_rid_log_valid(&saved))
            scout_rid_log_entries[scout_rid_log_count++]=saved;
    }
    nvs_close(nvs);
}
static void scout_rid_log_checkpoint(int64_t now,bool force) {
    bool failed=false;
    for(unsigned i=0;i<scout_rid_log_count;i++){
        if(!(scout_rid_log_dirty & (1u<<i)) || (!force && now<scout_rid_log_next[i]))continue;
        scout_rid_log_entry_t *e=&scout_rid_log_entries[i];e->checksum=scout_rid_log_hash(e,offsetof(scout_rid_log_entry_t,checksum));
        char key[16];snprintf(key,sizeof(key),"c%u",i);nvs_handle_t nvs;
        esp_err_t err=nvs_open("rid_history",NVS_READWRITE,&nvs);
        if(err==ESP_OK){err=nvs_set_blob(nvs,key,e,sizeof(*e));if(err==ESP_OK)err=nvs_commit(nvs);nvs_close(nvs);}
        if(err==ESP_OK)scout_rid_log_dirty&=~(1u<<i);
        else printf("SCOUT RID log save failed: %d\n",(int)err);
        failed|=err!=ESP_OK;
        scout_rid_log_next[i]=now+(err==ESP_OK?30000000:5000000);
    }
    scout_rid_log_fault=failed || (scout_rid_log_fault && scout_rid_log_dirty);
}
static bool scout_rid_log_clear(void) {
    nvs_handle_t nvs;esp_err_t err=nvs_open("rid_history",NVS_READWRITE,&nvs);
    if(err!=ESP_OK)return false;
    err=nvs_erase_all(nvs);if(err==ESP_OK)err=nvs_commit(nvs);nvs_close(nvs);
    if(err!=ESP_OK)return false;
    if(scout_rid_log_entries)memset(scout_rid_log_entries,0,SCOUT_RID_LOG_CAPACITY*sizeof(*scout_rid_log_entries));
    scout_rid_log_count=0;scout_rid_log_dirty=0;scout_rid_log_full=scout_rid_log_fault=false;return true;
}
#endif

typedef struct {FILE *file;bool first,ok;uint32_t hash;size_t size;} scout_rid_json_context_t;
static void scout_rid_json_bytes(scout_rid_json_context_t *c,const char *s,size_t n) {
    for(size_t i=0;i<n;i++)c->hash=(c->hash^(uint8_t)s[i])*16777619u;
    c->size+=n;
    if(c->file && fwrite(s,1,n,c->file)!=n)c->ok=false;
}
static void scout_rid_json_string(scout_rid_json_context_t *c,const char *s) {
    scout_rid_json_bytes(c,"\"",1);
    for(const unsigned char *p=(const unsigned char*)s;*p;p++){
        char escaped[7];
        if(*p=='"' || *p=='\\'){escaped[0]='\\';escaped[1]=(char)*p;scout_rid_json_bytes(c,escaped,2);}
        else if(*p<32){snprintf(escaped,sizeof(escaped),"\\u%04x",*p);scout_rid_json_bytes(c,escaped,6);}
        else scout_rid_json_bytes(c,(const char*)p,1);
    }
    scout_rid_json_bytes(c,"\"",1);
}
static void scout_rid_json_field(void *context,const char *key,const char *value) {
    scout_rid_json_context_t *c=context;
    if(!c->first)scout_rid_json_bytes(c,",",1);
    c->first=false;
    scout_rid_json_string(c,key);scout_rid_json_bytes(c,":",1);scout_rid_json_string(c,value);
}
static void scout_rid_log_metadata(const scout_rid_log_entry_t *e,scout_rid_field_fn emit,void *ctx) {
    scout_rid_field(emit,ctx,"First received","Boot %lu / %lu s",(unsigned long)e->first_boot,(unsigned long)e->first_seconds);
    scout_rid_field(emit,ctx,"Last received","Boot %lu / %lu s",(unsigned long)e->seen_boot,(unsigned long)e->seen_seconds);
    scout_rid_field(emit,ctx,"Packets this visit","%lu",(unsigned long)e->packets);
    if(e->location_boot)scout_rid_field(emit,ctx,"Location received","Boot %lu / %lu s",(unsigned long)e->location_boot,(unsigned long)e->location_seconds);
    if(e->system_boot)scout_rid_field(emit,ctx,"System received","Boot %lu / %lu s",(unsigned long)e->system_boot,(unsigned long)e->system_seconds);
    for(unsigned t=0;t<3;t++)if(e->transports&(1u<<t)){
        char key[40];const uint8_t *a=e->sources[t];
        snprintf(key,sizeof(key),"Transport %u source",t+1);scout_rid_field(emit,ctx,key,"%02X:%02X:%02X:%02X:%02X:%02X",a[0],a[1],a[2],a[3],a[4],a[5]);
        snprintf(key,sizeof(key),"Transport %u last RSSI",t+1);scout_rid_field(emit,ctx,key,"%d dBm",e->levels[t]);
        snprintf(key,sizeof(key),"Transport %u last channel",t+1);scout_rid_field(emit,ctx,key,"%u",e->channels[t]);
    }
}
static bool scout_rid_log_json_checked(FILE *f,const scout_rid_log_entry_t *e,uint32_t *hash,size_t *size) {
    char prefix[400];
    const int n=snprintf(prefix,sizeof(prefix),"{\"schema\":1,\"first_boot\":%lu,\"first_seconds\":%lu,\"last_boot\":%lu,\"last_seconds\":%lu,\"packets_this_visit\":%lu,\"location_seconds\":%lu,\"system_seconds\":%lu,\"fields\":{",
        (unsigned long)e->first_boot,(unsigned long)e->first_seconds,(unsigned long)e->seen_boot,(unsigned long)e->seen_seconds,
        (unsigned long)e->packets,(unsigned long)e->location_seconds,(unsigned long)e->system_seconds);
    if(n<0 || n>=sizeof(prefix))return false;
    scout_rid_json_context_t ctx={.file=f,.first=true,.ok=true,.hash=hash?*hash:2166136261u,.size=size?*size:0};
    scout_rid_json_bytes(&ctx,prefix,(size_t)n);scout_rid_visit(&e->packet,scout_rid_json_field,&ctx);
    scout_rid_log_metadata(e,scout_rid_json_field,&ctx);
    scout_rid_json_bytes(&ctx,"}}\n",3);
    if(hash)*hash=ctx.hash;
    if(size)*size=ctx.size;
    return ctx.ok && (!f || !ferror(f));
}
