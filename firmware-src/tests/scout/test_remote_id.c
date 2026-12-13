/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#undef SCOUT_RUST_CORE   /* the radio half needs ESP-IDF */
#include "../../main/families/c5_c6_c61/scout_remote_id.h"
#define SCOUT_ALERT_RAM
#include "../../main/families/c5_c6_c61/scout_fleet.h"

extern uint8_t rust_scout_rid_wifi(const uint8_t *, size_t, scout_rid_report_t *);
extern bool rust_scout_rid_ble(const uint8_t *, size_t, scout_rid_report_t *);

static void put32(uint8_t *at, int32_t value) {
    for (unsigned i = 0; i < 4; ++i) at[i] = (uint8_t)((uint32_t)value >> (8 * i));
}

/* One legacy Bluetooth advertisement carrying a single message. */
static scout_rid_report_t ble_message(const uint8_t message[25]) {
    uint8_t packet[31] = {30,0x16,0xfa,0xff,0x0d,7};
    memcpy(packet+6,message,25);
    scout_rid_report_t report;
    assert(rust_scout_rid_ble(packet,sizeof(packet),&report));
    return report;
}

static void test_enhanced(void) {
    uint8_t basic[25] = {0x02,0x12};
    memcpy(basic+2,"AIRFRAME-ONE",12);
    scout_rid_report_t r = ble_message(basic);
    assert(r.ua_type == 2 && (r.meta & SCOUT_RID_BASIC));
    uint8_t op[25] = {0x52,0};
    memcpy(op+2,"OPERATOR-123456789012",20);
    scout_rid_report_t operator = ble_message(op);
    assert(strlen(operator.operator_id) == 20 && (operator.meta & SCOUT_RID_OPERATOR));
    scout_rid_merge(&operator,&r);
    assert(operator.ua_type == 2 && !strcmp(operator.id,"AIRFRAME-ONE"));
    uint8_t self[25] = {0x32,1};
    memset(self+2,'X',23);
    scout_rid_report_t description = ble_message(self);
    assert(strlen(description.self_id) == 23 && description.self_type == 1);
    scout_rid_merge(&description,&operator);
    assert(!strcmp(description.operator_id,operator.operator_id));
    /* A repeated empty Self ID clears it rather than reviving old text. */
    memset(self+2,0,23);
    r = ble_message(self); scout_rid_merge(&r,&description);
    assert(!r.self_id[0] && r.operator_id[0]);

    scout_fleet_t fleet = {0};
    assert(scout_fleet_observe(&fleet,&r) && fleet.count == 1);
    assert(!scout_fleet_observe(&fleet,&r));
    fleet.entry[0].friendly = 1;
    strcpy(r.id,"AIRFRAME-TWO");
    assert(scout_fleet_observe(&fleet,&r) && fleet.count == 1 && fleet.entry[0].friendly);
    scout_fleet = fleet;
    scout_rid_packet_t p = {.report=r,.source={2,3,4},.transport=3};
    assert(scout_fleet_friend(&p));
    p.source[5] = 99; assert(scout_fleet_friend(&p));
    p.report.operator_type = 201; assert(!scout_fleet_friend(&p));
    p.report.operator_type = 0;
    p.report.operator_id[0] = 0; assert(!scout_fleet_friend(&p));
    assert(!scout_fleet_observe(&fleet,&p.report));
    for (unsigned i = 1; i < SCOUT_FLEET_CAPACITY; i++) {
        r.operator_id[0] = (char)('A'+i);
        assert(scout_fleet_observe(&fleet,&r));
    }
    r.operator_id[0] = 'Z';
    assert(!scout_fleet_observe(&fleet,&r) && fleet.count == SCOUT_FLEET_CAPACITY && fleet.entry[0].friendly);

    /* Future protocol: transport heard, no supported fields decoded. */
    uint8_t future[31] = {30,0x16,0xfa,0xff,0x0d,7,0x53};
    assert(rust_scout_rid_ble(future,sizeof(future),&r));
    assert(!(r.meta & SCOUT_RID_DECODED) && r.wire_mask == (UINT64_C(1)<<24));
    assert(!memcmp(r.wire[24],future+6,25));
    assert(rust_scout_rid_ble_heard(future,sizeof(future)));
    for (unsigned i = 0; i < sizeof(future); i++) assert(!rust_scout_rid_ble_heard(future,i));
    future[4] = 0x0e; assert(!rust_scout_rid_ble_heard(future,sizeof(future)));
    uint8_t beacon[45] = {0x80};
    const uint8_t ie[] = {221,7,0xfa,0x0b,0xbc,0x0d,0,0xf3,0};
    memcpy(beacon+36,ie,sizeof(ie));
    assert(!rust_scout_rid_wifi(beacon,sizeof(beacon),&r));
    assert(rust_scout_rid_wifi_heard(beacon,sizeof(beacon)) == 1);
    for (unsigned i = 0; i < sizeof(beacon); i++) assert(!rust_scout_rid_wifi_heard(beacon,i));

    scout_rid_absence_t absence = {0};
    assert(!scout_rid_absent(&absence,true,false,0,1000000));
    assert(!scout_rid_absent(&absence,true,false,0,60000000)); /* no listening */
    assert(scout_rid_absent(&absence,true,false,5000000,60000001));
    assert(!scout_rid_absent(&absence,true,true,5000001,60000002)); /* heard suffices */
    assert(!scout_rid_absent(&absence,true,false,5000001,60000003));
    assert(!scout_rid_absent(&absence,false,false,9000000,90000000));
    assert(!scout_rid_absent(&absence,true,false,9000000,90000001));
    scout_fleet = (scout_fleet_t){0};
}

extern const char *rust_scout_name_wifi(const uint8_t *, size_t, scout_rid_report_t *);
extern const char *rust_scout_name_ble(const uint8_t *, size_t, scout_rid_report_t *);

static const char *wifi_name(const char *name, bool dji_tag, scout_rid_report_t *report) {
    uint8_t frame[96] = {0x80};
    size_t at = 36;
    frame[at++] = 0;
    frame[at++] = (uint8_t)strlen(name);
    memcpy(frame+at,name,strlen(name));
    at += strlen(name);
    if (dji_tag) {
        const uint8_t tag[] = {221,5,0x26,0x37,0x12,0x58,0x62};
        memcpy(frame+at,tag,sizeof(tag));
        at += sizeof(tag);
    }
    return rust_scout_name_wifi(frame,at,report);
}

static const char *ble_name(const char *name, scout_rid_report_t *report) {
    uint8_t data[40] = {2,1,6,(uint8_t)(strlen(name)+1),9};
    memcpy(data+5,name,strlen(name));
    return rust_scout_name_ble(data,5+strlen(name),report);
}

static void test_names(void) {
    scout_rid_report_t r;
    assert(!strcmp(wifi_name("TELLO-1234",false,&r),"Possible Tello") && !strcmp(r.id,"TELLO-1234"));
    assert(!strcmp(wifi_name("dji-mini-abc",false,&r),"Possible DJI"));
    assert(!strcmp(wifi_name("Mavic-1A2B3C",false,&r),"Possible DJI") && !strcmp(wifi_name("PHANTOM4_0F12",false,&r),"Possible DJI"));
    assert(!strcmp(wifi_name("Spark-ab12cd",false,&r),"Possible DJI") && !wifi_name("Sparkle Home",false,&r));
    assert(!strcmp(wifi_name("FIMI-X8SE-123",false,&r),"Possible FIMI"));
    assert(!strcmp(wifi_name("ExpressLRS TX",false,&r),"ExpressLRS setup"));
    assert(!strcmp(wifi_name("Potensic_0123456789_0123456789",false,&r),"Possible Potensic") && strlen(r.id)==20);
    assert(!wifi_name("HomeNetwork",false,&r) && !wifi_name("",false,&r) && !wifi_name("My TELLO",false,&r));
    assert(!wifi_name("DJIbouti Cafe",false,&r) && wifi_name("DJI",false,&r));
    /* The older DJI beacon counts under any name, or none. */
    assert(!strcmp(wifi_name("Renamed",true,&r),"DJI DroneID beacon") && !strcmp(r.id,"Renamed"));
    assert(!strcmp(wifi_name("",true,&r),"DJI DroneID beacon") && !strcmp(r.id,"Hidden network"));
    assert(!strcmp(ble_name("Skydio X10",&r),"Possible Skydio"));
    assert(!ble_name("DJI Mic 2",&r) && !ble_name("DJI Power 1000",&r) && !ble_name("Headphones",&r));
    const uint8_t cut[] = {20,9,'D','J','I'};
    for (size_t i = 0; i <= sizeof(cut); ++i) assert(!rust_scout_name_ble(cut,i,&r));
    uint8_t frame[46] = {0x80};
    frame[37]=200; memcpy(frame+38,"TELLO-12",8);
    for (size_t i = 0; i <= sizeof(frame); ++i) assert(!rust_scout_name_wifi(frame,i,&r));

    /* Only a serial number names a maker. */
    scout_rid_report_t id = {.id="1581F4TEST",.serial=true};
    assert(!strcmp(rust_scout_rid_maker(&id),"DJI"));
    id.serial = false;
    assert(!rust_scout_rid_maker(&id));
    id = (scout_rid_report_t){.id="9999TEST",.serial=true};
    assert(!rust_scout_rid_maker(&id));
}

static size_t put_be(uint8_t *at, uint8_t kind, int32_t value, unsigned len) {
    at[0] = kind; at[1] = (uint8_t)len;
    for (unsigned i = 0; i < len; ++i) at[2 + i] = (uint8_t)((uint32_t)value >> (8 * (len - 1 - i)));
    return 2 + len;
}

/* A beacon as github.com/khancyr/droneID_FR builds it: 1e5 degrees, big-endian, two's complement. */
static size_t french_beacon(uint8_t *frame, const char *fr_id, const char *serial, int32_t lat, int32_t lon) {
    memset(frame, 0, 36);
    frame[0] = 0x80;
    size_t at = 36;
    const size_t ie = at;
    const uint8_t head[] = {221, 0, 0x6a, 0x5c, 0x35, 0x01, 1, 1, 1};
    memcpy(frame + at, head, sizeof(head));
    at += sizeof(head);
    frame[at++] = 2; frame[at++] = (uint8_t)strlen(fr_id);
    memcpy(frame + at, fr_id, strlen(fr_id)); at += strlen(fr_id);
    if (serial) {
        frame[at++] = 3; frame[at++] = (uint8_t)strlen(serial);
        memcpy(frame + at, serial, strlen(serial)); at += strlen(serial);
    }
    at += put_be(frame + at, 4, lat, 4);
    at += put_be(frame + at, 5, lon, 4);
    at += put_be(frame + at, 6, 120, 2);
    at += put_be(frame + at, 7, -5, 2);
    at += put_be(frame + at, 8, 4885000, 4);
    at += put_be(frame + at, 9, -235000, 4);
    at += put_be(frame + at, 10, 12, 1);
    at += put_be(frame + at, 11, 270, 2);
    at += put_be(frame + at, 42, 7, 1);   /* an unknown field is skipped */
    frame[ie + 1] = (uint8_t)(at - ie - 2);
    return at;
}

static void test_french(void) {
    uint8_t frame[160];
    scout_rid_report_t r;
    size_t len = french_beacon(frame, "XYZ123000000000000000000004567", NULL, 4885661, -235222);
    assert(rust_scout_rid_wifi(frame, len, &r) == 1);
    assert(rust_scout_rid_wifi_heard(frame, len) == 1);
    assert(!strcmp(r.id, "XYZ1234567") && !r.serial);
    assert(r.lat == 488566100 && r.lon == -23522200);
    assert(r.altitude_m == 120 && r.height_m == -5 && r.speed_cms == 1200 && r.heading == 270);
    assert(r.pilot_lat == 488500000 && r.pilot_lon == -23500000 && r.takeoff);
    assert(r.fields == (SCOUT_RID_POSITION|SCOUT_RID_ALTITUDE|SCOUT_RID_HEIGHT|SCOUT_RID_SPEED|SCOUT_RID_HEADING|
                        SCOUT_RID_PILOT|SCOUT_RID_LOCATION_MSG|SCOUT_RID_SYSTEM_MSG));
    assert(r.meta == (SCOUT_RID_BASIC|SCOUT_RID_DECODED));
    /* A cut frame overruns its element: nothing decodes, nothing reads past the end. */
    for (size_t i = 0; i < len; ++i) assert(!rust_scout_rid_wifi(frame, i, &r));
    /* A serial that names nothing too long to fit keeps its distinct tail. */
    len = french_beacon(frame, "ILLEGAL_DRONE_APPELEZ_POLICE17", NULL, 4885661, 235222);
    assert(rust_scout_rid_wifi(frame, len, &r) == 1 && !strcmp(r.id, "ILLEGAPELEZ_POLICE17"));
    /* A CTA-2063 serial fits the ID and names the maker. */
    len = french_beacon(frame, "XYZ123000000000000000000004567", "1581F4TEST", 4885661, 235222);
    assert(rust_scout_rid_wifi(frame, len, &r) == 1 && !strcmp(r.id, "1581F4TEST") && r.serial);
    assert(!strcmp(rust_scout_rid_maker(&r), "DJI"));
    /* No fix: an ID alone still counts. No fix and no printable ID: heard, not decoded. */
    len = french_beacon(frame, "XYZ123000000000000000000004567", NULL, 0, 0);
    assert(rust_scout_rid_wifi(frame, len, &r) == 1 && !(r.fields & SCOUT_RID_POSITION));
    len = french_beacon(frame, "\x01\x02", NULL, 0, 0);
    assert(!rust_scout_rid_wifi(frame, len, &r) && rust_scout_rid_wifi_heard(frame, len) == 1);
    /* Off the globe is a corrupt frame. */
    len = french_beacon(frame, "\x01", NULL, 9000001, 0);
    assert(!rust_scout_rid_wifi(frame, len, &r));
}

static const char *mac_name(const char *name, const uint8_t mac[6], scout_rid_report_t *report) {
    uint8_t frame[96] = {0x80};
    memcpy(frame + 10, mac, 6);
    size_t at = 36;
    frame[at++] = 0;
    frame[at++] = (uint8_t)strlen(name);
    memcpy(frame + at, name, strlen(name));
    return rust_scout_name_wifi(frame, at + strlen(name), report);
}

static void test_prefixes(void) {
    scout_rid_report_t r;
    const char *t;
    t = mac_name("", (const uint8_t[]){0x60,0x60,0x1f,1,2,3}, &r);
    assert(t && !strcmp(t, "Possible DJI MAC") && !strcmp(r.id, "Hidden network"));
    assert(!mac_name("", (const uint8_t[]){0x62,0x60,0x1f,1,2,3}, &r));   /* randomized */
    assert(!mac_name("OsmoAction4-1A2B", (const uint8_t[]){0x60,0x60,0x1f,1,2,3}, &r));
    assert(!mac_name("DJI Mic 2", (const uint8_t[]){0x60,0x60,0x1f,1,2,3}, &r));
    assert(!mac_name("DJI Pocket 3", (const uint8_t[]){1,2,3,4,5,6}, &r));
    /* A medium (28-bit) block and a small (36-bit) one end where they end. */
    t = mac_name("Net", (const uint8_t[]){0xec,0x5b,0xcd,0xe7,0,0}, &r);
    assert(t && !strcmp(t, "Possible Autel MAC") && !strcmp(r.id, "Net"));
    assert(!mac_name("Net", (const uint8_t[]){0xec,0x5b,0xcd,0xf0,0,0}, &r));
    t = mac_name("Net", (const uint8_t[]){0x8c,0x1f,0x64,0xb0,0x7f,0}, &r);
    assert(t && !strcmp(t, "Possible AeroVironment MAC"));
    assert(!mac_name("Net", (const uint8_t[]){0x8c,0x1f,0x64,0xb0,0x80,0}, &r));
    /* A name match is more specific than the block. */
    t = mac_name("TELLO-1", (const uint8_t[]){0x60,0x60,0x1f,1,2,3}, &r);
    assert(t && !strcmp(t, "Possible Tello"));
    assert(!mac_name("HomeNetwork", (const uint8_t[]){0x24,0x91,0x23,1,2,3}, &r));   /* DJI Ronin: gimbals */
}

/* Feed 2 s of packets every 4 s, as the shared radio hears them, and return the trend. */
static int trend_after(int start, int tenth_db_per_s, bool noisy) {
    scout_rid_entry_t list[SCOUT_RID_CAPACITY] = {0};
    scout_rid_packet_t p = {.source={1},.transport=3,.report={.id="T"}};
    int64_t now = 1000000;
    int worst = 0;
    for (unsigned i = 0; i < 300; ++i, now += 200000) {
        if (i % 20 >= 10) continue;
        p.rssi = (int8_t)(start + tenth_db_per_s * (int)i / 50 + (noisy ? (int)(i * 7 % 9) - 4 : 0));
        scout_rid_store(list,p,now);
        const int trend = scout_rid_trend(&list[0],now);
        if (trend) worst = trend;
    }
    assert(scout_rid_trend(&list[0],now + 11000000) == 0);
    return worst;
}

static void test_trend(void) {
    assert(trend_after(-70,0,false) == 0 && trend_after(-70,0,true) == 0);
    assert(trend_after(-90,6,false) == 1 && trend_after(-90,6,true) == 1);
    assert(trend_after(-50,-6,false) == -1);
    /* The same aircraft on Wi-Fi is louder: that alone is not movement. */
    scout_rid_entry_t list[SCOUT_RID_CAPACITY] = {0};
    for (unsigned i = 0; i < 100; ++i) {
        scout_rid_packet_t p = {.source={1},.transport=i & 1 ? 3 : 1,.rssi=i & 1 ? -80 : -50,.report={.id="T"}};
        scout_rid_store(list,p,1000000 + i * 200000);
        assert(scout_rid_trend(&list[0],1000000 + i * 200000) == 0);
    }
    assert(list[0].seen && !list[1].seen);
    /* A fifth aircraft replaces the oldest and starts a new trend. */
    for (uint8_t i = 2; i < 6; ++i) {
        scout_rid_packet_t p = {.source={i},.transport=1,.rssi=-60};
        scout_rid_store(list,p,30000000 + i);
    }
    for (unsigned i = 0; i < 4; ++i) assert(!list[i].packet.report.id[0] && list[i].trend_from == list[i].trend_at);
}

static void test_details(void) {
    /* Heading 270 (90 + west), 12.5 m/s, barometer 100 m, GPS 120.5 m, height 45 m. */
    uint8_t location[25] = {0x12,0x22,90,50};
    put32(location+5,377749000);
    put32(location+9,-1224194000);
    location[13]=0x98; location[14]=0x08;
    location[15]=0xc1; location[16]=0x08;
    location[17]=0x2a; location[18]=0x08;
    uint8_t system[25] = {0x42,1};
    put32(system+2,377750000);
    put32(system+6,-1224200000);

    scout_rid_report_t r = ble_message(location);
    assert(r.fields == (SCOUT_RID_POSITION|SCOUT_RID_ALTITUDE|SCOUT_RID_HEIGHT|SCOUT_RID_SPEED|
                        SCOUT_RID_HEADING|SCOUT_RID_LOCATION_MSG));
    assert(r.lat==377749000 && r.lon==-1224194000 && r.altitude_m==120 && r.height_m==45);
    assert(r.speed_cms==1250 && r.heading==270 && r.status==2);
    const scout_rid_report_t pilot = ble_message(system);
    assert(pilot.fields==(SCOUT_RID_PILOT|SCOUT_RID_SYSTEM_MSG));
    assert(pilot.pilot_lat==377750000 && pilot.pilot_lon==-1224200000 && !pilot.takeoff);
    system[1]=0;
    assert(ble_message(system).takeoff);

    /* Separate packets add up, in either order, and keep the ID. */
    scout_rid_report_t both = pilot;
    strcpy(r.id,"TEST-RID");
    scout_rid_merge(&both,&r);
    assert(both.lat==377749000 && both.pilot_lat==377750000 && both.heading==270 && !strcmp(both.id,"TEST-RID"));
    assert((both.fields & (SCOUT_RID_POSITION|SCOUT_RID_PILOT))==(SCOUT_RID_POSITION|SCOUT_RID_PILOT));

    /* Every "unknown" value stays unknown, and a lost fix clears the old position. */
    uint8_t unknown[25] = {0x12,0x03,181,255};
    scout_rid_report_t lost = ble_message(unknown);
    assert(lost.fields==SCOUT_RID_LOCATION_MSG);
    scout_rid_merge(&lost,&both);
    assert(!(lost.fields & SCOUT_RID_POSITION) && (lost.fields & SCOUT_RID_PILOT));
    put32(system+2,900000001);
    assert(ble_message(system).fields==SCOUT_RID_SYSTEM_MSG);

    location[1]=0x01; location[3]=100;   /* the fast speed scale */
    location[15]=location[16]=0;         /* no GPS altitude: barometer */
    r = ble_message(location);
    assert(r.speed_cms==13875 && r.heading==90 && r.altitude_m==100);

    /* A message pack fills everything at once. */
    uint8_t packed[87] = {2,1,6,83,0x16,0xfa,0xff,0x0d,8,0xf2,25,3,0x02,0x12,'T','E','S','T'};
    memcpy(packed+37,location,25);
    put32(system+2,377750000);
    memcpy(packed+62,system,25);
    assert(rust_scout_rid_ble(packed,sizeof(packed),&r) && !strcmp(r.id,"TEST"));
    assert((r.fields & (SCOUT_RID_POSITION|SCOUT_RID_PILOT))==(SCOUT_RID_POSITION|SCOUT_RID_PILOT));

    /* One unreadable message (type 6, from a later version) no longer throws the pack away... */
    uint8_t future[25] = {0x62};
    memcpy(packed+37,future,25);
    assert(rust_scout_rid_ble(packed,sizeof(packed),&r) && !strcmp(r.id,"TEST"));
    assert((r.fields & SCOUT_RID_PILOT) && !(r.fields & SCOUT_RID_POSITION));
    /* Unsupported types remain available as raw data even without an identifier. */
    memset(packed+12,0,25); packed[12]=0x62;
    assert(rust_scout_rid_ble(packed,sizeof(packed),&r));
    assert(r.wire_mask & (UINT64_C(1)<<25));
}

/* Silent contacts leave the recent list after two listening windows. */
static void test_sweep(void) {
    const int64_t s = 1000000, window = 100 * s;
    scout_rid_entry_t list[SCOUT_RID_CAPACITY] = {0};
    scout_rid_packet_t a = {.source={0x60,1,1,1,1,1},.transport=3,.rssi=-70};
    scout_rid_store(list,a,90*s);                                   /* heard before this window only */
    scout_rid_packet_t b = {.source={0x60,2,2,2,2,2},.transport=3,.rssi=-70};
    scout_rid_store(list,b,102*s);                                  /* heard in this window */
    assert(scout_rid_sweep(list,window) == 0 && list[0].missed == 1 && list[1].missed == 0);
    assert(scout_rid_fresh(&list[0],110*s));                        /* one miss is not gone (Wi-Fi hops channels) */
    scout_rid_store(list,a,103*s);                                  /* heard again: the count resets */
    assert(list[0].missed == 0);
    assert(scout_rid_sweep(list,window + 20*s) == 0);               /* both silent through one window */
    assert(list[0].missed == 1 && list[1].missed == 1);
    assert(scout_rid_sweep(list,window + 40*s) == 2 && !list[0].seen && !list[1].seen);   /* a second one: gone */
    assert(scout_rid_sweep(list,window + 60*s) == 0);               /* nothing left to drop */
    assert(!scout_rid_fresh(&list[0],200*s) && scout_rid_newest_age(list,200*s) < 0);
}

static void test_live_warning(void) {
    const int64_t at = 10000000;
    scout_rid_entry_t list[SCOUT_RID_CAPACITY] = {0};
    scout_rid_packet_t a = {.source={0x60,1,1,1,1,1},.transport=3,.rssi=-70};
    assert(!scout_rid_live(&list[0], at));
    scout_rid_store(list, a, at);
    assert(scout_rid_live(&list[0], at));
    assert(!scout_rid_live(&list[0], at - 1));
    assert(scout_rid_live(&list[0], at + SCOUT_RID_LIVE_US - 1));
    assert(!scout_rid_live(&list[0], at + SCOUT_RID_LIVE_US));
    assert(scout_rid_fresh(&list[0], at + SCOUT_RID_LIVE_US));   /* history cannot keep flashing */
    /* One silent window cancels the warning before the age limit, without deleting the contact. */
    assert(!scout_rid_sweep(list, at + 1));
    assert(scout_rid_fresh(&list[0], at + 1000000));
    assert(!scout_rid_live(&list[0], at + 1000000));
    scout_rid_store(list, a, at + 2000000);
    assert(scout_rid_live(&list[0], at + 2000000));   /* reception resumes the warning */
}

/* The menu card says whether the contact is live now, not that it was recent. */
static void test_more_fields(void) {
    uint8_t loc[25] = {0x12,0x20};   /* airborne */
    loc[4] = (uint8_t)-6;            /* climb: -3 m/s */
    loc[13] = 0x30; loc[14] = 0x08;  /* baro raw 2096: 48 m */
    loc[19] = 0x6a;                  /* vertical <1 m, horizontal <10 m */
    loc[20] = 0x03;                  /* speed <1 m/s */
    scout_rid_report_t r = ble_message(loc);
    assert(r.more & SCOUT_RID_MORE_VSPEED && r.vspeed_dms == -30);
    assert(r.more & SCOUT_RID_MORE_BARO && r.baro_m == 48);
    assert(r.more & SCOUT_RID_MORE_ACC && r.h_acc == 10 && r.v_acc == 6 && r.s_acc == 3);
    assert(!strcmp(scout_rid_hacc_text(r.h_acc),"<10 m") && !strcmp(scout_rid_vacc_text(r.v_acc),"<1 m"));
    loc[4] = 126; loc[13] = loc[14] = 0; loc[19] = loc[20] = 0;
    r = ble_message(loc);
    assert(!(r.more & (SCOUT_RID_MORE_VSPEED | SCOUT_RID_MORE_BARO | SCOUT_RID_MORE_ACC)));   /* unknowns stay unset */

    uint8_t sys[25] = {0x42,0x04};   /* region 1 (EU) */
    sys[10] = 3; sys[12] = 50;       /* 3 aircraft, 500 m radius */
    sys[13] = 0xe8; sys[14] = 0x08;  /* ceiling raw 2280: 140 m */
    sys[15] = 0xd0; sys[16] = 0x07;  /* floor raw 2000: 0 m */
    sys[17] = 0x13;                  /* open, class 3 = C2 */
    sys[18] = 0x30; sys[19] = 0x08;  /* operator altitude 48 m */
    r = ble_message(sys);
    char text[24];
    scout_rid_class_text(text,sizeof(text),&r);
    assert(!strcmp(text,"EU Open C2"));
    assert(r.more & SCOUT_RID_MORE_AREA && r.area_count == 3 && r.area_radius_m == 500 && r.ceiling_m == 140 && r.floor_m == 0);
    assert(r.more & SCOUT_RID_MORE_OPALT && r.op_alt_m == 48);

    /* A later message of the other kind keeps what an earlier one said. */
    scout_rid_report_t loc_only = ble_message(loc), merged = loc_only;
    scout_rid_merge(&merged,&r);
    assert(merged.more & SCOUT_RID_MORE_CLASS && merged.area_count == 3);
    scout_rid_merge(&r,&loc_only);
    assert(r.more & SCOUT_RID_MORE_CLASS);
}

static void test_now_text(void) {
    const int64_t s = 1000000;
    char t[48];
    scout_rid_now_text(t,sizeof(t),1,2*s,"Remote ID");  assert(!strcmp(t,"1 Remote ID now"));
    scout_rid_now_text(t,sizeof(t),2,0,"Remote ID");    assert(!strcmp(t,"2 Remote IDs now"));
    scout_rid_now_text(t,sizeof(t),1,12*s,"drone");     assert(!strcmp(t,"1 drone, last 12s ago"));
    scout_rid_now_text(t,sizeof(t),0,0,"drone");        assert(!t[0]);
    scout_rid_entry_t list[SCOUT_RID_CAPACITY] = {{.seen=50*s},{.seen=58*s}};
    assert(scout_rid_newest_age(list,60*s) == 2*s);
    assert(scout_rid_newest_age(list,90*s) < 0);                    /* both past the 30 s expiry */
}

/* A drone that drops out and returns within the grace period is the same contact. */
static void test_recall(void) {
    scout_rid_recall_t r = {0};
    scout_rid_packet_t a = {.source={0x60,1,1,1,1,1},.transport=1}, b = {.source={0x60,2,2,2,2,2},.transport=3};
    const int64_t s = 1000000;
    const uint32_t first = scout_rid_recall(&r,&a,10*s);
    assert(first == 1 && scout_rid_recall(&r,&a,11*s) == first);
    strcpy(a.report.id,"1581F-FRIEND");                       /* the ID arrives: still the same contact */
    assert(scout_rid_recall(&r,&a,12*s) == first);
    a.source[5] = 9;                                          /* new random address, same ID */
    assert(scout_rid_recall(&r,&a,13*s) == first);
    assert(scout_rid_recall(&r,&a,13*s + SCOUT_RID_GRACE_US - 1) == first);   /* back after a gap */
    assert(scout_rid_recall(&r,&b,14*s) == 2);                /* another drone is news */
    assert(scout_rid_recall(&r,&a,200*s + SCOUT_RID_GRACE_US) == 3);   /* gone past the grace: new again */
    /* More drones than slots: the oldest is forgotten, never an out-of-bounds write. */
    for (unsigned i = 0; i < 3 * SCOUT_RID_RECALL; i++) {
        scout_rid_packet_t p = {.source={0x60,9,9,9,9,(uint8_t)i},.transport=1};
        assert(scout_rid_recall(&r,&p,300*s + i) == 4 + i);
    }
}

int main(void) {
    test_live_warning();
    test_enhanced();
    test_recall();
    test_sweep();
    test_now_text();
    test_more_fields();
    const uint8_t pack[28] = {0xf2,25,1,0x02,0x12,'T','E','S','T','-','R','I','D'};
    uint8_t beacon[71] = {0x80};
    const uint8_t vendor[] = {221,33,0xfa,0x0b,0xbc,0x0d,0};
    memcpy(beacon+36,vendor,sizeof(vendor));
    memcpy(beacon+43,pack,sizeof(pack));
    test_details();
    test_names();
    test_french();
    test_prefixes();
    test_trend();
    scout_rid_report_t report;
    assert(rust_scout_rid_wifi(beacon,sizeof(beacon),&report)==1 && !strcmp(report.id,"TEST-RID"));
    for (size_t i=0;i<sizeof(beacon);++i) assert(!rust_scout_rid_wifi(beacon,i,&report));
    beacon[45]=9;
    assert(!rust_scout_rid_wifi(beacon,sizeof(beacon),&report));
    beacon[45]=1;
    beacon[41]=0;
    assert(!rust_scout_rid_wifi(beacon,sizeof(beacon),&report));

    uint8_t nan[72] = {0xd0};
    const uint8_t header[] = {0x04,0x09,0x50,0x6f,0x9a,0x13,3,39,0,
                              0x88,0x69,0x19,0x9d,0x92,0x09,1,0,0x10,29,0};
    memcpy(nan+24,header,sizeof(header));
    memcpy(nan+44,pack,sizeof(pack));
    assert(rust_scout_rid_wifi(nan,sizeof(nan),&report)==2 && !strcmp(report.id,"TEST-RID"));
    nan[42]=28;
    assert(!rust_scout_rid_wifi(nan,sizeof(nan),&report));
    nan[42]=29;
    nan[47]=0x12; /* A valid Location message without Basic ID. */
    assert(rust_scout_rid_wifi(nan,sizeof(nan),&report)==2 && report.id[0]==0);

    uint8_t legacy[31] = {30,0x16,0xfa,0xff,0x0d,7};
    memcpy(legacy+6,pack+3,25);
    assert(rust_scout_rid_ble(legacy,sizeof(legacy),&report) && !strcmp(report.id,"TEST-RID"));
    for (size_t i=0;i<sizeof(legacy);++i) assert(!rust_scout_rid_ble(legacy,i,&report));
    legacy[4]=0x0e;
    assert(!rust_scout_rid_ble(legacy,sizeof(legacy),&report));

    uint8_t extended[37] = {2,1,6,33,0x16,0xfa,0xff,0x0d,8};
    memcpy(extended+9,pack,sizeof(pack));
    assert(rust_scout_rid_ble(extended,sizeof(extended),&report) && !strcmp(report.id,"TEST-RID"));
    extended[11]=2;
    assert(!rust_scout_rid_ble(extended,sizeof(extended),&report));
    puts("PASS: Wi-Fi Beacon, Wi-Fi NAN, legacy and extended Bluetooth Remote ID, flight details, pilot position, merging, drone names, makers, signal trend, and malformed input rejection");
}
