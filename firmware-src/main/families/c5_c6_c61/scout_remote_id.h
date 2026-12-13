/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SCOUT_RID_CAPACITY 4
#define SCOUT_RID_EXPIRY_US 30000000LL
#define SCOUT_RID_LIVE_US 6000000LL

/* Which fields a report holds; the last two mark that the message carrying them arrived. */
enum {
    SCOUT_RID_POSITION = 1, SCOUT_RID_ALTITUDE = 2, SCOUT_RID_HEIGHT = 4, SCOUT_RID_SPEED = 8,
    SCOUT_RID_HEADING = 16, SCOUT_RID_PILOT = 32, SCOUT_RID_LOCATION_MSG = 64, SCOUT_RID_SYSTEM_MSG = 128
};

/* Filled by rust-scout/src/remote_id.rs. Coordinates are degrees times 10^7. */
typedef struct {
    int32_t lat, lon, pilot_lat, pilot_lon;
    int16_t altitude_m, height_m;
    uint16_t speed_cms, heading;
    uint8_t fields;
    char id[21];
    bool takeoff;   /* the pilot position is the takeoff point, not a live fix */
    uint8_t status;
    bool serial;    /* the ID is a serial number, so its prefix names the maker */
    uint8_t meta, ua_type, operator_type, self_type;
    char operator_id[21], self_id[24];
    int16_t vspeed_dms, baro_m, ceiling_m, floor_m, op_alt_m;   /* vertical speed in 0.1 m/s; the rest metres */
    uint16_t area_count, area_radius_m;
    uint8_t h_acc, v_acc, s_acc;   /* ASTM F3411 accuracy codes, 0 unknown */
    uint8_t region, category, class_;   /* region 1 EU; category 1 open, 2 specific, 3 certified; class 1..7 = C0..C6 */
    uint8_t more;   /* SCOUT_RID_MORE_* */
    uint64_t wire_mask;
    uint8_t wire[34][25];
    uint8_t french_size, french_wire[251];
    uint8_t counter, has_counter;
} scout_rid_report_t;
_Static_assert(sizeof(scout_rid_report_t) == 1232, "must match the Rust Report");
enum { SCOUT_RID_MORE_VSPEED = 1, SCOUT_RID_MORE_BARO = 2, SCOUT_RID_MORE_ACC = 4, SCOUT_RID_MORE_AREA = 8,
       SCOUT_RID_MORE_CLASS = 16, SCOUT_RID_MORE_OPALT = 32 };

/* Accuracy bands from the ASTM F3411 tables; "" for unknown or a code the table does not have. */
static inline const char *scout_rid_hacc_text(unsigned code) {
    static const char *const t[] = {"","<18 km","<7.4 km","<3.7 km","<1.9 km","<926 m","<556 m","<185 m","<93 m","<30 m","<10 m","<3 m","<1 m"};
    return code < sizeof(t)/sizeof(t[0]) ? t[code] : "";
}
static inline const char *scout_rid_vacc_text(unsigned code) {
    static const char *const t[] = {"","<150 m","<45 m","<25 m","<10 m","<3 m","<1 m"};
    return code < sizeof(t)/sizeof(t[0]) ? t[code] : "";
}
static inline const char *scout_rid_sacc_text(unsigned code) {
    static const char *const t[] = {"","<10 m/s","<3 m/s","<1 m/s","<0.3 m/s"};
    return code < sizeof(t)/sizeof(t[0]) ? t[code] : "";
}
/* "EU Open C2"; empty when the drone did not say. */
static inline void scout_rid_class_text(char *out, size_t size, const scout_rid_report_t *r) {
    static const char *const cat[] = {"","Open","Specific","Certified"};
    out[0] = 0;
    if (!(r->more & SCOUT_RID_MORE_CLASS) || r->region != 1 || r->category > 3) return;
    if (r->class_ >= 1 && r->class_ <= 7) snprintf(out,size,"EU %s C%u",cat[r->category],r->class_-1);
    else snprintf(out,size,"EU %s",cat[r->category]);
}
enum { SCOUT_RID_BASIC = 1, SCOUT_RID_OPERATOR = 2, SCOUT_RID_SELF = 4, SCOUT_RID_DECODED = 8 };
extern uint8_t rust_scout_rid_wifi_heard(const uint8_t *, size_t);
extern bool rust_scout_rid_ble_heard(const uint8_t *, size_t);
enum { SCOUT_RID_EMERGENCY = 3 };   /* scout_rid_report_t.status */
extern const char *rust_scout_rid_maker(const scout_rid_report_t *);

typedef struct {
    uint8_t source[6], transport, channel;   /* transport: 1 beacon, 2 NAN, 3 Bluetooth */
    int8_t rssi;
    const char *title;   /* set for a name match, which is not Remote ID; the name is report.id */
    scout_rid_report_t report;
} scout_rid_packet_t;

typedef struct {
    scout_rid_packet_t packet;
    int64_t seen;
    int64_t trend_from, trend_at;
    int32_t fast, slow;   /* signal strength averages, 1/256 dB */
    bool trend_ble;
    uint8_t missed;   /* listening windows in a row that did not hear it (scout_rid_sweep) */
    int64_t first_seen, location_seen, system_seen;
    uint32_t packets;
} scout_rid_entry_t;
/* Runs in the UI drain task, never in a radio callback. */
static void (*scout_rid_observer)(const scout_rid_entry_t *,int64_t);

/* Bluetooth sends one message per packet: keep what an earlier one said until its kind repeats. */
static inline void scout_rid_merge(scout_rid_report_t *report, const scout_rid_report_t *old) {
    if (old->id[0] && !report->serial) { memcpy(report->id,old->id,sizeof(report->id));report->serial=old->serial; }
    const bool new_auth=(report->wire_mask & (UINT64_C(1)<<6)) && (old->wire_mask & (UINT64_C(1)<<6)) &&
        memcmp(report->wire[6],old->wire[6],8);
    for (unsigned i = 0; i < 34; ++i)
        if (!(report->wire_mask & (UINT64_C(1) << i)) && (old->wire_mask & (UINT64_C(1) << i)) &&
            !(new_auth && i>=6 && i<22)) {
            memcpy(report->wire[i], old->wire[i], 25);report->wire_mask|=UINT64_C(1)<<i;
        }
    if (!report->french_size && old->french_size) {
        report->french_size = old->french_size;
        memcpy(report->french_wire, old->french_wire, old->french_size);
    }
    if (!(report->meta & SCOUT_RID_BASIC)) report->ua_type = old->ua_type;
    if (!(report->meta & SCOUT_RID_OPERATOR)) {
        memcpy(report->operator_id, old->operator_id, sizeof(report->operator_id));
        report->operator_type = old->operator_type;
    }
    if (!(report->meta & SCOUT_RID_SELF)) {
        memcpy(report->self_id, old->self_id, sizeof(report->self_id));
        report->self_type = old->self_type;
    }
    report->meta |= old->meta;
    if (!report->id[0]) {
        memcpy(report->id, old->id, sizeof(report->id));
        report->serial = old->serial;
    }
    if (!(report->fields & SCOUT_RID_LOCATION_MSG)) {
        report->status = old->status;
        report->lat = old->lat;
        report->lon = old->lon;
        report->altitude_m = old->altitude_m;
        report->height_m = old->height_m;
        report->speed_cms = old->speed_cms;
        report->heading = old->heading;
        report->vspeed_dms = old->vspeed_dms;
        report->baro_m = old->baro_m;
        report->h_acc = old->h_acc; report->v_acc = old->v_acc; report->s_acc = old->s_acc;
        report->more = (uint8_t)((report->more & ~(SCOUT_RID_MORE_VSPEED | SCOUT_RID_MORE_BARO | SCOUT_RID_MORE_ACC)) |
                                 (old->more & (SCOUT_RID_MORE_VSPEED | SCOUT_RID_MORE_BARO | SCOUT_RID_MORE_ACC)));
        report->fields |= old->fields & (SCOUT_RID_POSITION | SCOUT_RID_ALTITUDE | SCOUT_RID_HEIGHT |
                                         SCOUT_RID_SPEED | SCOUT_RID_HEADING);
    }
    if (!(report->fields & SCOUT_RID_SYSTEM_MSG)) {
        report->pilot_lat = old->pilot_lat;
        report->pilot_lon = old->pilot_lon;
        report->takeoff = old->takeoff;
        report->ceiling_m = old->ceiling_m; report->floor_m = old->floor_m; report->op_alt_m = old->op_alt_m;
        report->area_count = old->area_count; report->area_radius_m = old->area_radius_m;
        report->region = old->region; report->category = old->category; report->class_ = old->class_;
        report->more = (uint8_t)((report->more & ~(SCOUT_RID_MORE_AREA | SCOUT_RID_MORE_CLASS | SCOUT_RID_MORE_OPALT)) |
                                 (old->more & (SCOUT_RID_MORE_AREA | SCOUT_RID_MORE_CLASS | SCOUT_RID_MORE_OPALT)));
        report->fields |= old->fields & SCOUT_RID_PILOT;
    }
}

/* Two running averages: the signal is approaching while the quick one is 3 dB above the slow one.
 * Wi-Fi and Bluetooth levels differ, so only one of them is followed at a time. */
static inline void scout_rid_trend_add(scout_rid_entry_t *e, int64_t now) {
    const bool ble = e->packet.transport == 3;
    const int32_t level = e->packet.rssi * 256;
    const int64_t gap = now - e->trend_at;
    if (!e->trend_at || gap > 15000000 || (ble != e->trend_ble && gap > 8000000)) {
        e->fast = e->slow = level;
        e->trend_from = e->trend_at = now;
        e->trend_ble = ble;
    } else if (ble == e->trend_ble) {
        /* One packet after a listening gap must not swing the average: count at most a second. */
        const int32_t ms = gap > 1000000 ? 1000 : (int32_t)(gap / 1000);
        e->fast += (level - e->fast) * ms / (3000 + ms);
        e->slow += (level - e->slow) * ms / (12000 + ms);
        e->trend_at = now;
    }
}

/* 1 closer, -1 further, 0 steady or not enough packets yet. */
static inline int scout_rid_trend(const scout_rid_entry_t *e, int64_t now) {
    if (e->trend_at - e->trend_from < 6000000 || now - e->trend_at > 10000000) return 0;
    const int32_t change = e->fast - e->slow;
    return change >= 3 * 256 ? 1 : change <= -3 * 256 ? -1 : 0;
}

static inline bool scout_rid_fresh(const scout_rid_entry_t *e, int64_t now) {
    return e->seen && now - e->seen < SCOUT_RID_EXPIRY_US;
}

/* Recent contacts stay in the list, but only live reception drives a warning. A completed silent
 * listening window stops it immediately, even before the wall-clock live timeout. */
static inline bool scout_rid_live(const scout_rid_entry_t *e, int64_t now) {
    return e->seen && !e->missed && now >= e->seen && now - e->seen < SCOUT_RID_LIVE_US;
}

static inline bool scout_rid_same_radio(const scout_rid_packet_t *a, const scout_rid_packet_t *b) {
    return (a->transport == 3) == (b->transport == 3) && !memcmp(a->source, b->source, sizeof(a->source));
}

/* Different Basic ID types can describe the same aircraft; conflicting values of the same type cannot. */
static inline bool scout_rid_identity_changed(const scout_rid_report_t *a, const scout_rid_report_t *b) {
    const uint64_t common = a->wire_mask & b->wire_mask & UINT64_C(30);
    for (unsigned i=1;i<5;i++) if ((common & (UINT64_C(1)<<i)) && memcmp(a->wire[i]+2,b->wire[i]+2,20)) return true;
    if ((a->wire_mask & 30) && (b->wire_mask & 30)) return false;
    return a->id[0] && b->id[0] && strcmp(a->id,b->id) != 0;
}

/* The all-signal cycle listens in one window at a time, so a contact is not heard again for a whole
 * cycle and an entry has to outlive the 30 s expiry. After each window, ones that stayed silent
 * through two windows in a row are removed from the recent list. Their warning already stops after
 * the first silent window or the live timeout (scout_rid_live).
 * Returns how many were dropped. */
#define SCOUT_RID_MISSED_WINDOWS 2
static inline unsigned scout_rid_sweep(scout_rid_entry_t list[SCOUT_RID_CAPACITY], int64_t window_start) {
    unsigned dropped = 0;
    for (unsigned i = 0; i < SCOUT_RID_CAPACITY; i++) {
        if (!list[i].seen || list[i].seen >= window_start) continue;
        if (++list[i].missed >= SCOUT_RID_MISSED_WINDOWS) { list[i].seen = 0; dropped++; }
    }
    return dropped;
}

/* What the menu card says about live contacts: "2 reports now" while one was heard in the last few
 * seconds, otherwise how long ago the newest one was. */
static inline void scout_rid_now_text(char *out, size_t size, unsigned count, int64_t newest_age_us, const char *noun) {
    char text[64];
    if (!size) return;
    if (!count) { out[0] = 0; return; }
    if (count > 99) count = 99;
    const unsigned age = newest_age_us > 99000000LL ? 99 : (unsigned)(newest_age_us / 1000000);
    if (newest_age_us < SCOUT_RID_LIVE_US) snprintf(text, sizeof(text), "%u %.20s%s now", count, noun, count == 1 ? "" : "s");
    else snprintf(text, sizeof(text), "%u %.20s%s, last %us ago", count, noun, count == 1 ? "" : "s", age);
    snprintf(out, size, "%.*s", (int)size - 1, text);
}
/* Age of the newest entry that is fresh, or -1. */
static inline int64_t scout_rid_newest_age(const scout_rid_entry_t list[SCOUT_RID_CAPACITY], int64_t now) {
    int64_t best = -1;
    for (unsigned i = 0; i < SCOUT_RID_CAPACITY; i++) {
        if (!list[i].seen || now - list[i].seen >= SCOUT_RID_EXPIRY_US) continue;
        if (best < 0 || now - list[i].seen < best) best = now - list[i].seen;
    }
    return best;
}

/* Update the matching entry, or replace the oldest one. */
static inline scout_rid_entry_t *scout_rid_store(scout_rid_entry_t list[SCOUT_RID_CAPACITY], scout_rid_packet_t packet, int64_t now) {
    unsigned slot = 0;
    bool known = false;
    const bool location = (packet.report.fields & SCOUT_RID_LOCATION_MSG) != 0;
    const bool system = (packet.report.fields & SCOUT_RID_SYSTEM_MSG) != 0;
    for (unsigned i = 0; i < SCOUT_RID_CAPACITY && !known; ++i) {
        const scout_rid_packet_t *previous = &list[i].packet;
        if (scout_rid_fresh(&list[i], now) && (scout_rid_same_radio(previous, &packet) ||
            (previous->report.id[0] && !strcmp(previous->report.id, packet.report.id)))) {
            slot = i;
            known = true;
            /* A reused radio with a different aircraft ID must not inherit an old operator/friend. */
            if (scout_rid_identity_changed(&packet.report,&previous->report))
                list[slot] = (scout_rid_entry_t){0};
            else scout_rid_merge(&packet.report, &previous->report);
        } else if (list[i].seen < list[slot].seen) slot = i;
    }
    if (!known) list[slot] = (scout_rid_entry_t){0};
    list[slot].packet = packet;
    list[slot].seen = now;
    if (!list[slot].first_seen) list[slot].first_seen = now;
    if (location) list[slot].location_seen = now;
    if (system) list[slot].system_seen = now;
    list[slot].packets++;
    list[slot].missed = 0;
    scout_rid_trend_add(&list[slot], now);
    return &list[slot];
}

/* Contacts: an aircraft that drops out for a while (a tree line, a missed listening window) and
 * comes back within the grace period is the same contact, so it is not announced as new. Matched on
 * its ID or on its radio, since the ID often arrives a packet or two after the first one. */
#define SCOUT_RID_GRACE_US 90000000LL
#define SCOUT_RID_RECALL 8
typedef struct {
    uint32_t id[SCOUT_RID_RECALL], radio[SCOUT_RID_RECALL];
    int64_t seen[SCOUT_RID_RECALL];
    uint32_t contacts;   /* grows by one for every new contact */
} scout_rid_recall_t;

static inline uint32_t scout_rid_hash(const uint8_t *bytes, size_t n) {
    uint32_t hash = 2166136261u;   /* FNV-1a; 0 is kept for "none" */
    for (size_t i = 0; i < n; i++) hash = (hash ^ bytes[i]) * 16777619u;
    return hash ? hash : 1;
}
/* Notes the aircraft and returns the contact count; it only grows when this one is new. */
static inline uint32_t scout_rid_recall(scout_rid_recall_t *r, const scout_rid_packet_t *p, int64_t now) {
    const uint32_t id = p->report.id[0] ? scout_rid_hash((const uint8_t *)p->report.id, strlen(p->report.id)) : 0;
    const uint32_t radio = scout_rid_hash(p->source, sizeof(p->source)) ^ (p->transport == 3);
    unsigned slot = 0;
    for (unsigned i = 0; i < SCOUT_RID_RECALL; i++) {
        const bool recent = r->seen[i] && now - r->seen[i] < SCOUT_RID_GRACE_US;
        if (recent && ((id && r->id[i] == id) || r->radio[i] == radio)) {
            if (id) r->id[i] = id;
            r->radio[i] = radio;
            r->seen[i] = now;
            return r->contacts;
        }
        if (r->seen[i] < r->seen[slot]) slot = i;
    }
    r->id[slot] = id;
    r->radio[slot] = radio;
    r->seen[slot] = now;
    return ++r->contacts;
}

typedef struct {
    unsigned matches, ble_matches, name_matches;
    uint8_t next_channel, channel;
    uint8_t latest_wifi_channel, latest_name_channel;
    int8_t latest_wifi_rssi, latest_ble_rssi, latest_name_rssi;
    bool ble_enabled, ble_window;
    int64_t listened_us, polled_at;
    int64_t channel_until, window_until;
    /* Remote ID reports, and separately radios whose name looks like a drone. */
    scout_rid_entry_t aircraft[SCOUT_RID_CAPACITY], names[SCOUT_RID_CAPACITY];
} scout_rid_state_t;
/* Static data must stay below the RF capture bank. */
static scout_rid_state_t *scout_rid;

static unsigned scout_rid_recent(int64_t now) {
    unsigned count = 0;
    for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; ++i)
        if (scout_rid_fresh(&scout_rid->aircraft[i], now)) ++count;
    return count;
}

static unsigned scout_rid_names(int64_t now) {
    unsigned count = 0;
    for (unsigned i = 0; scout_rid && i < SCOUT_RID_CAPACITY; ++i)
        if (scout_rid_fresh(&scout_rid->names[i], now)) ++count;
    return count;
}

typedef struct { int64_t from, listening; } scout_rid_absence_t;
static inline bool scout_rid_absent(scout_rid_absence_t *s, bool dji, bool heard,
                                    int64_t listened, int64_t now) {
    if (!dji || heard) { *s = (scout_rid_absence_t){0}; return false; }
    if (!s->from || listened < s->listening) { s->from = now; s->listening = listened; }
    return now - s->from >= 15000000 && listened - s->listening >= 5000000;
}

#if defined(SCOUT_RUST_CORE)
#include "freertos/queue.h"
#include <stdatomic.h>
#if CONFIG_BT_NIMBLE_ENABLED
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#endif
extern uint8_t rust_scout_rid_wifi(const uint8_t *, size_t, scout_rid_report_t *);
extern const char *rust_scout_name_wifi(const uint8_t *, size_t, scout_rid_report_t *);
static QueueHandle_t scout_rid_inbox;
static atomic_uint scout_rid_wifi_frames;
static wifi_promiscuous_filter_t scout_rid_saved_filter;
static wifi_band_mode_t scout_rid_saved_band;
static bool scout_rid_wifi_saved;

#if CONFIG_BT_NIMBLE_ENABLED
extern bool rust_scout_rid_ble(const uint8_t *, size_t, scout_rid_report_t *);
extern const char *rust_scout_name_ble(const uint8_t *, size_t, scout_rid_report_t *);
static atomic_bool scout_rid_ble_ready;
static atomic_uint scout_rid_ble_reports;

static int scout_rid_ble_receive(struct ble_gap_event *event, void *arg) {
    (void)arg;
    const uint8_t *data, *address;
    size_t size;
    int8_t rssi;
    if (event->type == BLE_GAP_EVENT_EXT_DISC) {
        const struct ble_gap_ext_disc_desc *report = &event->ext_disc;
        if (report->data_status != BLE_GAP_EXT_ADV_DATA_STATUS_COMPLETE) return 0;
        data = report->data;
        size = report->length_data;
        address = report->addr.val;
        rssi = report->rssi;
    } else if (event->type == BLE_GAP_EVENT_DISC) {
        const struct ble_gap_disc_desc *report = &event->disc;
        data = report->data;
        size = report->length_data;
        address = report->addr.val;
        rssi = report->rssi;
    } else return 0;
    atomic_fetch_add_explicit(&scout_rid_ble_reports, 1, memory_order_relaxed);
    scout_rid_packet_t packet = {.transport = 3, .rssi = rssi};
    if (rust_scout_rid_ble(data, size, &packet.report) ||
        rust_scout_rid_ble_heard(data, size) ||
        (packet.title = rust_scout_name_ble(data, size, &packet.report))) {
        memcpy(packet.source, address, sizeof(packet.source));
        (void)xQueueSend(scout_rid_inbox, &packet, 0);
    }
    return 0;
}

static void scout_rid_ble_synced(void) {
    atomic_store_explicit(&scout_rid_ble_ready, true, memory_order_release);
}

static void scout_rid_ble_task(void *arg) {
    (void)arg;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static bool scout_rid_ble_init(void) {
    atomic_store_explicit(&scout_rid_ble_ready, false, memory_order_relaxed);
    atomic_store_explicit(&scout_rid_ble_reports, 0, memory_order_relaxed);
    if (nimble_port_init() != ESP_OK) return false;
    ble_hs_cfg.sync_cb = scout_rid_ble_synced;
    nimble_port_freertos_init(scout_rid_ble_task);
    return true;
}

static bool scout_rid_ble_listen(void) {
    if (!atomic_load_explicit(&scout_rid_ble_ready, memory_order_acquire)) return false;
    const struct ble_gap_ext_disc_params passive = {.itvl = 160, .window = 160, .passive = 1};
    return ble_gap_ext_disc(BLE_OWN_ADDR_PUBLIC, 0, 0, 0, 0, 0, &passive, &passive,
                            scout_rid_ble_receive, NULL) == 0;
}

static void scout_rid_ble_pause(void) {
    if (ble_gap_disc_active()) (void)ble_gap_disc_cancel();
}

static void scout_rid_ble_close(void) {
    scout_rid_ble_pause();
    if (nimble_port_stop() == 0) (void)nimble_port_deinit();
}

static unsigned scout_rid_ble_frames(void) {
    return atomic_load_explicit(&scout_rid_ble_reports, memory_order_relaxed);
}
#else
static bool scout_rid_ble_init(void) { return false; }
static bool scout_rid_ble_listen(void) { return false; }
static void scout_rid_ble_pause(void) {}
static void scout_rid_ble_close(void) {}
static unsigned scout_rid_ble_frames(void) { return 0; }
#endif

static void scout_rid_wifi_receive(void *buf, wifi_promiscuous_pkt_type_t type) {
    if (type != WIFI_PKT_MGMT) return;
    const wifi_promiscuous_pkt_t *frame = buf;
    if (frame->rx_ctrl.rx_state || frame->rx_ctrl.sig_len < 28) return;
    atomic_fetch_add_explicit(&scout_rid_wifi_frames, 1, memory_order_relaxed);
    scout_rid_packet_t packet = {0};
    packet.transport = rust_scout_rid_wifi(frame->payload, frame->rx_ctrl.sig_len - 4, &packet.report);
    if (!packet.transport)
        packet.transport = rust_scout_rid_wifi_heard(frame->payload, frame->rx_ctrl.sig_len - 4);
    if (!packet.transport) {
        packet.title = rust_scout_name_wifi(frame->payload, frame->rx_ctrl.sig_len - 4, &packet.report);
        /* A busy named network must not crowd Remote ID out of the queue. */
        if (!packet.title || uxQueueSpacesAvailable(scout_rid_inbox) < 4) return;
        packet.transport = 1;
    }
    memcpy(packet.source, frame->payload + 10, sizeof(packet.source));
    packet.rssi = frame->rx_ctrl.rssi;
    packet.channel = frame->rx_ctrl.channel;
    (void)xQueueSend(scout_rid_inbox, &packet, 0);
}

static void scout_rid_suspend(void) {
    if (scout_rid) scout_rid->polled_at = 0;
    if (scout_rid_wifi_saved) {
        (void)esp_wifi_set_promiscuous(false);
        if (scout_rid && scout_rid->ble_enabled) scout_rid_ble_close();
        (void)esp_wifi_set_promiscuous_rx_cb(NULL);
        (void)esp_wifi_set_promiscuous_filter(&scout_rid_saved_filter);
        (void)esp_wifi_set_band_mode(scout_rid_saved_band);
        (void)esp_wifi_set_promiscuous(true);
        scout_rid_wifi_saved = false;
        rx_ready = false;
    }
}

static void scout_rid_stop(void) {
    scout_rid_suspend();
    free(scout_rid);
    scout_rid = NULL;
}

static void scout_rid_start(void) {
    if (scout_rid_wifi_saved) return;
    if (!scout_rid)
        scout_rid = heap_caps_calloc(1, sizeof(*scout_rid), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    /* Boards without PSRAM (Waveshare ESP32-C5-LCD-1.47): the ~1 KB state fits internal RAM. */
    if (!scout_rid)
        scout_rid = heap_caps_calloc(1, sizeof(*scout_rid), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!scout_rid) return;
    if (!scout_rid_inbox) scout_rid_inbox = xQueueCreate(12, sizeof(scout_rid_packet_t));
    if (!scout_rid_inbox || esp_wifi_get_promiscuous_filter(&scout_rid_saved_filter) ||
        esp_wifi_get_band_mode(&scout_rid_saved_band)) {
        scout_rid_stop();
        return;
    }
    xQueueReset(scout_rid_inbox);
    atomic_store_explicit(&scout_rid_wifi_frames, 0, memory_order_relaxed);
    scout_rid_wifi_saved = true;
    const wifi_promiscuous_filter_t filter = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT};
    if (esp_wifi_set_band_mode(WIFI_BAND_MODE_AUTO) ||
        esp_wifi_set_channel(6, WIFI_SECOND_CHAN_NONE) ||
        esp_wifi_set_promiscuous_filter(&filter) ||
        esp_wifi_set_promiscuous_rx_cb(scout_rid_wifi_receive)) {
        scout_rid_stop();
        return;
    }
    scout_rid->ble_enabled = scout_rid_ble_init();
    scout_rid->ble_window = false;
    scout_rid->channel_until = 0;
    scout_rid->window_until = esp_timer_get_time() + 2000000;
}

static void scout_rid_record(scout_rid_packet_t packet, int64_t now) {
    if (packet.title) {
        /* A radio that also sends Remote ID already has its card. */
        for (unsigned i = 0; i < SCOUT_RID_CAPACITY; ++i)
            if (scout_rid_fresh(&scout_rid->aircraft[i], now) &&
                scout_rid_same_radio(&scout_rid->aircraft[i].packet, &packet)) return;
        scout_rid_store(scout_rid->names, packet, now);
        scout_rid->name_matches++;
        scout_rid->latest_name_rssi = packet.rssi;
        scout_rid->latest_name_channel = packet.channel;
        return;
    }
    scout_rid_entry_t *entry=scout_rid_store(scout_rid->aircraft, packet, now);
    if(scout_rid_observer)scout_rid_observer(entry,now);
    scout_rid->matches++;
    if (packet.transport == 3) {
        scout_rid->ble_matches++;
        scout_rid->latest_ble_rssi = packet.rssi;
    } else {
        scout_rid->latest_wifi_rssi = packet.rssi;
        scout_rid->latest_wifi_channel = packet.channel;
    }
}

static void scout_rid_poll(int64_t now) {
    if (!scout_rid) return;
    /* Only time actually spent in the listener counts; a scan gap is not evidence of absence. */
    if (scout_rid->polled_at && now > scout_rid->polled_at && now - scout_rid->polled_at < 500000)
        scout_rid->listened_us += now - scout_rid->polled_at;
    scout_rid->polled_at = now;
    static const uint8_t channels[] = {6,149,1,11,6,149,36,44,6,149,153,157,
                                       6,149,161,165,2,3,4,5,7,8,9,10,12,13,40,48};
    /* The C5 has one RF path. Give Wi-Fi and Bluetooth dedicated listening windows. */
    if (scout_rid->ble_enabled && now >= scout_rid->window_until) {
        if (scout_rid->ble_window) {
            scout_rid_ble_pause();
            (void)esp_wifi_set_promiscuous(true);
            scout_rid->ble_window = false;
            scout_rid->channel_until = 0;
        } else if (esp_wifi_set_promiscuous(false) == ESP_OK) {
            scout_rid->ble_window = scout_rid_ble_listen();
            if (!scout_rid->ble_window) (void)esp_wifi_set_promiscuous(true);
        }
        scout_rid->window_until = now + 2000000;
    }
    if (!scout_rid->ble_window && now >= scout_rid->channel_until) {
        for (unsigned i = 0; i < sizeof(channels); ++i) {
            const uint8_t channel = channels[scout_rid->next_channel];
            scout_rid->next_channel = (scout_rid->next_channel + 1) % sizeof(channels);
            if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) continue;
            scout_rid->channel = channel;
            scout_rid->channel_until = now + (channel == 6 || channel == 149 ? 477000 : 231000);
            break;
        }
        if (now >= scout_rid->channel_until) {
            scout_rid_stop();
            return;
        }
    }
    scout_rid_packet_t packet;
    for (unsigned i = 0; i < 12 && xQueueReceive(scout_rid_inbox, &packet, 0); ++i)
        scout_rid_record(packet, now);
}

static unsigned scout_rid_frames(void) {
    return atomic_load_explicit(&scout_rid_wifi_frames, memory_order_relaxed);
}
#else
static void scout_rid_start(void) {}
static void scout_rid_suspend(void) {}
static void scout_rid_stop(void) {}
static void scout_rid_poll(int64_t now) { (void)now; }
static unsigned scout_rid_frames(void) { return 0; }
static unsigned scout_rid_ble_frames(void) { return 0; }
#endif
