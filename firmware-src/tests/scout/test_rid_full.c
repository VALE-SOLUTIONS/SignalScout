/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef SCOUT_RUST_CORE
#include "../../main/families/c5_c6_c61/scout_rid_view.h"
typedef int nvs_handle_t;
typedef int esp_err_t;
enum {ESP_OK,NVS_READONLY,NVS_READWRITE};
static unsigned char blobs[8][2048];
static size_t sizes[8];
static bool fail_commit;
static unsigned writes;
static int nvs_open(const char *s,int m,int *h){(void)s;(void)m;*h=1;return 0;}
static int nvs_get_blob(int h,const char *key,void *p,size_t *n){(void)h;unsigned i=atoi(key+1);if(!sizes[i] || *n<sizes[i])return 99;memcpy(p,blobs[i],sizes[i]);*n=sizes[i];return 0;}
static int nvs_set_blob(int h,const char *key,const void *p,size_t n){(void)h;unsigned i=atoi(key+1);assert(i<8 && n<=2048);memcpy(blobs[i],p,n);sizes[i]=n;writes++;return 0;}
static int nvs_commit(int h){(void)h;return fail_commit?99:0;}
static int nvs_erase_all(int h){(void)h;memset(sizes,0,sizeof(sizes));return 0;}
static void nvs_close(int h){(void)h;}
#define ESP_PLATFORM
#include "../../main/families/c5_c6_c61/scout_rid_log.h"
extern bool rust_scout_rid_ble(const uint8_t *,size_t,scout_rid_report_t *);
static scout_rid_report_t decode(const uint8_t *message){
    uint8_t data[31]={30,0x16,0xfa,0xff,0x0d,17};memcpy(data+6,message,25);
    scout_rid_report_t r;assert(rust_scout_rid_ble(data,sizeof(data),&r));return r;
}
static void put32(uint8_t *p,int32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)((uint32_t)v>>(8*i));}
static void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static char keys[160][64],values[160][160];static unsigned fields;
static void collect(void *ctx,const char *k,const char *v){(void)ctx;assert(fields<160);strcpy(keys[fields],k);strcpy(values[fields++],v);}
static const char *value(const char *key){for(unsigned i=0;i<fields;i++)if(!strcmp(keys[i],key))return values[i];assert(0);return "";}
static int measure(const char *s){return (int)strlen(s)*6;}
int main(int argc,char **argv){
    uint8_t basic[25]={2,0x12};memcpy(basic+2,"1581F-TEST",10);
    scout_rid_packet_t p={.transport=3,.source={2,3,4,5,6,7},.rssi=-63};p.report=decode(basic);
    uint8_t caa[25]={2,0x22};memcpy(caa+2,"CAA-SECOND-ID",13);
    scout_rid_report_t r=decode(caa);assert(!scout_rid_identity_changed(&r,&p.report));scout_rid_merge(&r,&p.report);p.report=r;
    uint8_t binary[25]={2,0x32};for(unsigned i=0;i<20;i++)binary[i+2]=(uint8_t)i;
    r=decode(binary);scout_rid_report_t first=r;binary[21]=99;scout_rid_report_t second=decode(binary);
    assert(strcmp(first.id,second.id) && scout_rid_identity_changed(&first,&second));
    scout_rid_merge(&r,&p.report);p.report=r;
    uint8_t loc[25]={0x12,0x24,90,5,255};put32(loc+5,425123456);put32(loc+9,-1145123456);
    put16(loc+13,1999);put16(loc+15,2201);put16(loc+17,2021);loc[19]=0x4a;loc[20]=0x24;put16(loc+21,12345);loc[23]=7;
    r=decode(loc);scout_rid_merge(&r,&p.report);p.report=r;
    uint8_t sys[25]={0x42,4};put32(sys+2,425000000);put32(sys+6,-1145000000);put16(sys+10,2);sys[12]=30;
    put16(sys+13,2301);put16(sys+15,2001);sys[17]=0x13;put16(sys+18,2203);put32(sys+20,1234567);
    r=decode(sys);scout_rid_merge(&r,&p.report);p.report=r;
    uint8_t op[25]={0x52};memcpy(op+2,"OPERATOR-123456789012",20);r=decode(op);scout_rid_merge(&r,&p.report);p.report=r;
    uint8_t self[25]={0x32,1};memset(self+2,'X',23);self[2]='"';self[3]='\\';r=decode(self);scout_rid_merge(&r,&p.report);p.report=r;
    for(unsigned page=0;page<16;page++){
        uint8_t auth[25]={0x22};auth[1]=(uint8_t)(0x30|page);memset(auth+2,(int)page,23);
        if(!page){auth[2]=15;auth[3]=255;put32(auth+4,7654321);}
        r=decode(auth);scout_rid_merge(&r,&p.report);p.report=r;
    }
    uint8_t future[25]={0x63,0xa5};r=decode(future);assert(!(r.meta&SCOUT_RID_DECODED));scout_rid_merge(&r,&p.report);p.report=r;
    scout_rid_visit(&p,collect,NULL);
    assert(!strcmp(value("Drone latitude"),"42.5123456") && !strcmp(value("Drone longitude"),"-114.5123456"));
    assert(!strcmp(value("Takeoff latitude"),"42.5000000"));
    assert(!strcmp(value("Geometric altitude (HAE)"),"100.5 m") && !strcmp(value("Barometric altitude"),"-0.5 m"));
    assert(!strcmp(value("Horizontal speed"),"1.25 m/s") && !strcmp(value("Vertical speed"),"-0.5 m/s"));
    assert(!strcmp(value("Location timestamp"),"1234.5 s after UTC hour") && !strcmp(value("Timestamp accuracy"),"0.7 s (code 7)"));
    assert(!strcmp(value("Auth page 15 type"),"3") && strlen(value("Auth page 15 data"))==46);
    assert(!strcmp(value("Authentication"),"16 raw pages; NOT verified"));
    assert(strlen(value("Raw slot 25 type 6 v3"))==50 && strstr(value("Basic ID 2"),"CAA-SECOND-ID"));
    char expected[30000]="",actual[30000];
    for(unsigned i=0;i<fields;i++){strcat(expected,keys[i]);strcat(expected,": ");strcat(expected,values[i]);}
    for(unsigned width=36;width<=252;width+=108){
        actual[0]=0;unsigned total=1;
        for(unsigned firstline=0;firstline<total;firstline+=7){
            struct {scout_rid_page_t page;uint32_t guard;} test={.page={.first=firstline,.capacity=7,.pixels=(int)width,.measure=measure},.guard=0xfeedbeef};
            scout_rid_visit(&p,scout_rid_page_field,&test.page);total=test.page.count;
            assert(test.guard==0xfeedbeef);
            for(unsigned row=0;row<7 && firstline+row<total;row++){assert(measure(test.page.lines[row])<=(int)width);strcat(actual,test.page.lines[row]);}
        }
        assert(!strcmp(actual,expected));
    }
    scout_rid_entry_t contact={.packet=p,.seen=10000000,.first_seen=1000000,.location_seen=9000000,.system_seen=8000000,.packets=25};
    scout_rid_log_observe(&contact,1,10000000);assert(scout_rid_log_count==1 && scout_rid_log_dirty);
    scout_rid_log_checkpoint(11000000,false);assert(!writes);
    fail_commit=true;scout_rid_log_checkpoint(12000000,false);assert(scout_rid_log_dirty && scout_rid_log_fault);
    fail_commit=false;scout_rid_log_checkpoint(17000000,false);assert(!scout_rid_log_dirty && !scout_rid_log_fault);
    unsigned saved_writes=writes;contact.seen++;scout_rid_log_observe(&contact,1,18000000);scout_rid_log_checkpoint(18000000,false);assert(writes==saved_writes);
    scout_rid_log_checkpoint(18000000,true);assert(writes==saved_writes+1);
    scout_rid_log_load();assert(scout_rid_log_count==1 && scout_rid_log_valid(scout_rid_log_entries));
    assert(!memcmp(scout_rid_log_entries[0].packet.report.wire,p.report.wire,sizeof(p.report.wire)));
    FILE *out=argc>1?fopen(argv[1],"wb"):tmpfile();assert(out);
    uint32_t hash=2166136261u;size_t size=0;assert(scout_rid_log_json_checked(out,scout_rid_log_entries,&hash,&size));assert(size>5000);assert(!fclose(out));
    blobs[0][10]^=1;scout_rid_log_load();assert(!scout_rid_log_count);
    assert(scout_rid_log_clear());
    for(unsigned i=0;i<9;i++){contact.packet.source[5]=(uint8_t)i;snprintf(contact.packet.report.id,21,"AIR-%u",i);scout_rid_log_observe(&contact,2,20000000+i);}
    assert(scout_rid_log_count==8 && scout_rid_log_full && !strcmp(scout_rid_log_entries[0].packet.report.id,"AIR-0"));
    puts("PASS: complete RID decoding, raw/auth/multiple IDs, precise coordinates, lossless pagination, JSON export, persistence and storage failure handling");
}
