/* SPDX-License-Identifier: GPL-3.0-or-later
 * Bounded field visitor shared by the display and lossless RID log export.
 * Wire offsets checked against OpenDroneID core-c (Apache-2.0), not copied implementation code.
 */
#pragma once
#include <stdarg.h>
#include <stdlib.h>
#include "scout_remote_id.h"
typedef void (*scout_rid_field_fn)(void *, const char *, const char *);
static void scout_rid_field(scout_rid_field_fn emit, void *ctx, const char *key, const char *format, ...) {
    char value[160];
    va_list ap; va_start(ap,format); vsnprintf(value,sizeof(value),format,ap); va_end(ap);
    emit(ctx,key,value);
}
static uint16_t scout_rid_u16(const uint8_t *p) { return (uint16_t)p[0] | (uint16_t)p[1]<<8; }
static uint32_t scout_rid_u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24; }
static void scout_rid_hex(char *out, const uint8_t *data, unsigned n) {
    static const char hex[]="0123456789ABCDEF";
    for (unsigned i=0;i<n;i++) { out[2*i]=hex[data[i]>>4];out[2*i+1]=hex[data[i]&15]; }
    out[2*n]=0;
}
static void scout_rid_coordinate(scout_rid_field_fn emit, void *ctx, const char *key, int32_t value) {
    const uint32_t a=value<0?0u-(uint32_t)value:(uint32_t)value;
    scout_rid_field(emit,ctx,key,"%s%lu.%07lu",value<0?"-":"",(unsigned long)(a/10000000),(unsigned long)(a%10000000));
}
static void scout_rid_halfmetres(scout_rid_field_fn emit, void *ctx, const char *key, const uint8_t *raw) {
    const unsigned v=scout_rid_u16(raw);
    if (!v) emit(ctx,key,"Unknown");
    else { const int dm=(int)v*5-10000;scout_rid_field(emit,ctx,key,"%s%d.%d m",dm<0?"-":"",abs(dm)/10,abs(dm)%10); }
}
static const uint8_t *scout_rid_wire(const scout_rid_report_t *r,unsigned slot) {
    return (r->wire_mask & (UINT64_C(1)<<slot)) && (r->wire[slot][0]&15)<=2 ? r->wire[slot]:NULL;
}
static void scout_rid_visit(const scout_rid_packet_t *packet, scout_rid_field_fn emit, void *ctx) {
    const scout_rid_report_t *r=&packet->report;
    const uint8_t *loc=scout_rid_wire(r,5), *sys=scout_rid_wire(r,23), *self=scout_rid_wire(r,22), *op=scout_rid_wire(r,24);
    /* Position first: it is never pushed behind optional identity / authentication fields. */
    if (r->fields & SCOUT_RID_POSITION) {
        scout_rid_coordinate(emit,ctx,"Drone latitude",r->lat);scout_rid_coordinate(emit,ctx,"Drone longitude",r->lon);
    } else emit(ctx,"Drone position","Not received / unknown");
    if (sys) {
        static const char *const kinds[]={"Takeoff location","Live operator GNSS","Fixed operator location","Reserved location type"};
        scout_rid_field(emit,ctx,"Location reference","%s (code %u)",kinds[sys[1]&3],sys[1]&3);
    } else if (r->fields & SCOUT_RID_PILOT) emit(ctx,"Location reference",r->takeoff?"Takeoff location":"Operator location");
    if (r->fields & SCOUT_RID_PILOT) {
        scout_rid_coordinate(emit,ctx,r->takeoff?"Takeoff latitude":"Operator latitude",r->pilot_lat);
        scout_rid_coordinate(emit,ctx,r->takeoff?"Takeoff longitude":"Operator longitude",r->pilot_lon);
    } else emit(ctx,"Takeoff / operator position","Not received / unknown");
    if (loc) {
        static const char *const status[]={"Undeclared","On ground","Airborne","Emergency","RID system fault"};
        const unsigned s=loc[1]>>4;
        scout_rid_field(emit,ctx,"Flight status","%s (code %u)",s<5?status[s]:"Reserved",s);
        scout_rid_halfmetres(emit,ctx,"Geometric altitude (HAE)",loc+15);
        scout_rid_halfmetres(emit,ctx,"Barometric altitude",loc+13);
        scout_rid_halfmetres(emit,ctx,"Height",loc+17);
        emit(ctx,"Height reference",loc[1]&4?"Above ground":"Above takeoff");
        if ((loc[1]&1) && loc[3]==255) emit(ctx,"Horizontal speed","Unknown");
        else { unsigned cms=(loc[1]&1)?6375u+75u*loc[3]:25u*loc[3];scout_rid_field(emit,ctx,"Horizontal speed","%u.%02u m/s",cms/100,cms%100); }
        const int speed=(int)(int8_t)loc[4]*5;
        if ((int8_t)loc[4]==126) emit(ctx,"Vertical speed","Unknown");
        else scout_rid_field(emit,ctx,"Vertical speed","%s%d.%d m/s",speed<0?"-":"",abs(speed)/10,abs(speed)%10);
        const unsigned direction=loc[2]+(loc[1]&2?180u:0u);
        if (loc[2]==255 || direction>360) emit(ctx,"Heading","Unknown / reserved");
        else scout_rid_field(emit,ctx,"Heading","%u degrees true",direction%360);
        scout_rid_field(emit,ctx,"Horizontal accuracy","%s (code %u)",*scout_rid_hacc_text(loc[19]&15)?scout_rid_hacc_text(loc[19]&15):"Unknown / reserved",loc[19]&15);
        scout_rid_field(emit,ctx,"Vertical accuracy","%s (code %u)",*scout_rid_vacc_text(loc[19]>>4)?scout_rid_vacc_text(loc[19]>>4):"Unknown / reserved",loc[19]>>4);
        scout_rid_field(emit,ctx,"Barometric accuracy","%s (code %u)",*scout_rid_vacc_text(loc[20]>>4)?scout_rid_vacc_text(loc[20]>>4):"Unknown / reserved",loc[20]>>4);
        scout_rid_field(emit,ctx,"Speed accuracy","%s (code %u)",*scout_rid_sacc_text(loc[20]&15)?scout_rid_sacc_text(loc[20]&15):"Unknown / reserved",loc[20]&15);
        const unsigned ts=scout_rid_u16(loc+21), acc=loc[23]&15;
        if (ts==65535 || ts>36000) emit(ctx,"Location timestamp","Unknown / out of range");
        else scout_rid_field(emit,ctx,"Location timestamp","%u.%u s after UTC hour",ts/10,ts%10);
        if (!acc) emit(ctx,"Timestamp accuracy","Unknown");
        else scout_rid_field(emit,ctx,"Timestamp accuracy","%u.%u s (code %u)",acc/10,acc%10,acc);
    } else {
        if (r->fields & SCOUT_RID_ALTITUDE) scout_rid_field(emit,ctx,"Reported altitude","%d m",r->altitude_m);
        if (r->fields & SCOUT_RID_HEIGHT) scout_rid_field(emit,ctx,"Reported height","%d m",r->height_m);
        if (r->fields & SCOUT_RID_SPEED) scout_rid_field(emit,ctx,"Horizontal speed","%u.%02u m/s",r->speed_cms/100,r->speed_cms%100);
        if (r->fields & SCOUT_RID_HEADING) scout_rid_field(emit,ctx,"Heading","%u degrees",r->heading);
        emit(ctx,"Location message","Not received / not supported");
    }
    if (sys) {
        scout_rid_halfmetres(emit,ctx,"Reference altitude (HAE)",sys+18);
        scout_rid_field(emit,ctx,"Operating area count","%u",scout_rid_u16(sys+10));
        scout_rid_field(emit,ctx,"Operating area radius","%u m",10u*sys[12]);
        scout_rid_halfmetres(emit,ctx,"Area ceiling (HAE)",sys+13);scout_rid_halfmetres(emit,ctx,"Area floor (HAE)",sys+15);
        scout_rid_field(emit,ctx,"Classification system","%s (code %u)",((sys[1]>>2)&7)==1?"EU":((sys[1]>>2)&7)==0?"Undeclared":"Reserved",(sys[1]>>2)&7);
        static const char *const category[]={"Undeclared","Open","Specific","Certified"};
        scout_rid_field(emit,ctx,"Category","%s (code %u)",(sys[17]>>4)<4?category[sys[17]>>4]:"Reserved",sys[17]>>4);
        if ((sys[17]&15)>=1 && (sys[17]&15)<=7) scout_rid_field(emit,ctx,"EU class","C%u (code %u)",(sys[17]&15)-1,sys[17]&15);
        else scout_rid_field(emit,ctx,"EU class","Undeclared / reserved (%u)",sys[17]&15);
        if ((sys[0]&15)>=2) scout_rid_field(emit,ctx,"System timestamp","%lu s since 2019-01-01 UTC",(unsigned long)scout_rid_u32(sys+20));
        else emit(ctx,"System timestamp","Not defined in this version");
    } else emit(ctx,"System message","Not received / not supported");
    bool basic=false;
    for (unsigned slot=0;slot<5;slot++) {
        const uint8_t *b=scout_rid_wire(r,slot);if (!b) continue;basic=true;
        char key[40], id[41];unsigned len=0;while(len<20 && b[2+len])len++;
        bool printable=true;for(unsigned i=0;i<len;i++)if(b[2+i]<32 || b[2+i]>126)printable=false;
        if (slot<=2 && printable) {memcpy(id,b+2,len);id[len]=0;} else scout_rid_hex(id,b+2,20);
        static const char *const types[]={"None","Serial","CAA registration","UTM UUID","Session ID"};
        const unsigned kind=b[1]>>4;
        snprintf(key,sizeof(key),"Basic ID %u",slot);scout_rid_field(emit,ctx,key,"%s (code %u): %s",kind<5?types[kind]:"Reserved",kind,id);
        static const char *const aircraft[]={"Undeclared","Aeroplane","Helicopter / multirotor","Gyroplane","Hybrid lift","Ornithopter","Glider","Kite","Free balloon","Captive balloon","Airship","Parachute","Rocket","Tethered powered aircraft","Ground obstacle","Other"};
        snprintf(key,sizeof(key),"Aircraft type (ID %u)",slot);scout_rid_field(emit,ctx,key,"%s (code %u)",aircraft[b[1]&15],b[1]&15);
    }
    if (!basic) emit(ctx,"Aircraft identifier",r->id[0]?r->id:"Not received");
    if (op) {char id[21];memcpy(id,op+2,20);id[20]=0;for(unsigned i=0;i<20;i++)if((unsigned char)id[i]<32 || (unsigned char)id[i]>126)id[i]=id[i]? '?':0;
        scout_rid_field(emit,ctx,"Operator ID type","%u",op[1]);emit(ctx,"Operator ID",id);
    } else if(r->operator_id[0])emit(ctx,"Operator ID",r->operator_id);else emit(ctx,"Operator ID","Not received");
    if (self) {char desc[24];memcpy(desc,self+2,23);desc[23]=0;for(unsigned i=0;i<23;i++)if((unsigned char)desc[i]<32 || (unsigned char)desc[i]>126)desc[i]=desc[i]?'?':0;
        scout_rid_field(emit,ctx,"Self ID type","%u",self[1]);emit(ctx,"Self description",desc);
    } else emit(ctx,"Self description",r->self_id[0]?r->self_id:"Not received");
    char mac[18];snprintf(mac,sizeof(mac),"%02X:%02X:%02X:%02X:%02X:%02X",packet->source[0],packet->source[1],packet->source[2],packet->source[3],packet->source[4],packet->source[5]);
    emit(ctx,"Source MAC",mac);emit(ctx,"Transport",packet->transport==3?"Bluetooth":packet->transport==2?"Wi-Fi NAN":"Wi-Fi Beacon");
    if(packet->transport!=3)scout_rid_field(emit,ctx,"Received channel","%u",packet->channel);
    scout_rid_field(emit,ctx,"Received signal","%d dBm",packet->rssi);
    if(r->has_counter)scout_rid_field(emit,ctx,"Transport counter","%u",r->counter);
    unsigned auth_count=0;
    for(unsigned i=6;i<22;i++)if(r->wire_mask&(UINT64_C(1)<<i))auth_count++;
    if(!auth_count)emit(ctx,"Authentication","No pages received");
    else {
        scout_rid_field(emit,ctx,"Authentication","%u raw pages; NOT verified",auth_count);
        for(unsigned i=6;i<22;i++){const uint8_t *a=scout_rid_wire(r,i);if(!a)continue;char key[40],hex[47];unsigned page=a[1]&15;
            snprintf(key,sizeof(key),"Auth page %u type",page);scout_rid_field(emit,ctx,key,"%u",a[1]>>4);
            if(page==0){scout_rid_field(emit,ctx,"Auth last page","%u",a[2]);scout_rid_field(emit,ctx,"Auth length","%u bytes",a[3]);
                scout_rid_field(emit,ctx,"Auth timestamp","%lu s since 2019-01-01 UTC",(unsigned long)scout_rid_u32(a+4));}
            scout_rid_hex(hex,a+(page?2:8),page?23:17);snprintf(key,sizeof(key),"Auth page %u data",page);emit(ctx,key,hex);
        }
    }
    /* All 25 bytes, including reserved fields and unsupported future versions, are retained. */
    for(unsigned i=0;i<34;i++)if(r->wire_mask&(UINT64_C(1)<<i)){
        char key[40],hex[51];const uint8_t *w=r->wire[i];
        snprintf(key,sizeof(key),"Raw slot %u type %u v%u",i,w[0]>>4,w[0]&15);scout_rid_hex(hex,w,25);emit(ctx,key,hex);
    }
    if(r->french_size){
        for(unsigned off=0;off+2<=r->french_size;){
            const unsigned kind=r->french_wire[off],n=r->french_wire[off+1];off+=2;
            if(off+n>r->french_size)break;
            const uint8_t *v=r->french_wire+off;
            if(kind==1 && n==1)scout_rid_field(emit,ctx,"French protocol version","%u",v[0]);
            if(kind==2 || kind==3){
                /* Split unusually long TLVs without truncating printable identifier text. */
                for(unsigned pos=0;pos<n;pos+=40){char key[40],text[41];unsigned len=n-pos;if(len>40)len=40;
                    for(unsigned j=0;j<len;j++)text[j]=(v[pos+j]>=32 && v[pos+j]<=126)?v[pos+j]:'?';
                    text[len]=0;
                    snprintf(key,sizeof(key),"French %s offset %u",kind==2?"identifier":"serial",pos);emit(ctx,key,text);}
            }
            off+=n;
        }
        for(unsigned off=0;off<r->french_size;off+=20){char key[40],hex[41];unsigned n=r->french_size-off;if(n>20)n=20;
            snprintf(key,sizeof(key),"French RID raw offset %u",off);scout_rid_hex(hex,r->french_wire+off,n);emit(ctx,key,hex);}
    }
}
