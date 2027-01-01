/* SPDX-License-Identifier: GPL-3.0-or-later
 * Registry of authorized export devices: a small fixed table (8 entries, 228 bytes) with opaque 32-bit device
 * ids (a hash of a public identifier, never a secret or a key). It holds NO static storage: callers keep it on
 * the stack or heap and persist it with scout_auth_load()/scout_auth_save() (scout_profile_storage.h).
 *
 * This is only the registry and its management data model. The firmware has no authenticated transport
 * (scout_authenticated_export_available() is false), so nothing here identifies a host or enforces anything;
 * entries are added by a future pairing mechanism (or by tests) and removed from Settings > Security. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define SCOUT_AUTH_CAP 8
#define SCOUT_AUTH_LABEL 16
#define SCOUT_AUTH_MAGIC 0xA7D1u
#define SCOUT_AUTH_VERSION 1
typedef struct {
    uint32_t id;          /* opaque, non-zero */
    uint32_t added;       /* UTC seconds, 0 = clock was not set */
    uint32_t last_seen;   /* UTC seconds, 0 = never / unknown (shown as Null) */
    char label[SCOUT_AUTH_LABEL];
} scout_auth_entry_t;
typedef struct {
    uint16_t magic;
    uint8_t version, count;
    scout_auth_entry_t entries[SCOUT_AUTH_CAP];
} scout_auth_t;   /* 4 + 8*28 = 228 bytes, stored as one NVS blob */
typedef enum { SCOUT_AUTH_ADDED, SCOUT_AUTH_DUPLICATE, SCOUT_AUTH_FULL, SCOUT_AUTH_INVALID } scout_auth_result_t;
typedef enum { SCOUT_AUTH_LOAD_OK, SCOUT_AUTH_LOAD_EMPTY, SCOUT_AUTH_LOAD_BAD } scout_auth_load_t;

static void scout_auth_init(scout_auth_t *r) { memset(r, 0, sizeof(*r)); r->magic = SCOUT_AUTH_MAGIC; r->version = SCOUT_AUTH_VERSION; }
/* FNV-1a over a public device identifier: an opaque id, not a credential. Never returns 0. */
static uint32_t scout_auth_hash(const void *data, size_t n) {
    const uint8_t *p = data; uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 16777619u; }
    return h ? h : 1u;
}
static int scout_auth_find(const scout_auth_t *r, uint32_t id) {
    for (unsigned i = 0; id && i < r->count && i < SCOUT_AUTH_CAP; i++) { if (r->entries[i].id == id) return (int)i; }
    return -1;
}
/* A blob read from storage is trusted only when magic, version, count, labels and ids are all sane. */
static bool scout_auth_valid(const scout_auth_t *r) {
    if (r->magic != SCOUT_AUTH_MAGIC || r->version != SCOUT_AUTH_VERSION || r->count > SCOUT_AUTH_CAP) return false;
    for (unsigned i = 0; i < r->count; i++) {
        if (!r->entries[i].id || memchr(r->entries[i].label, 0, SCOUT_AUTH_LABEL) == NULL) return false;
        for (unsigned j = 0; j < i; j++) { if (r->entries[j].id == r->entries[i].id) return false; }
    }
    return true;
}
static scout_auth_result_t scout_auth_add(scout_auth_t *r, uint32_t id, const char *label, uint32_t utc) {
    if (!id) return SCOUT_AUTH_INVALID;
    if (scout_auth_find(r, id) >= 0) return SCOUT_AUTH_DUPLICATE;
    if (r->count >= SCOUT_AUTH_CAP) return SCOUT_AUTH_FULL;
    scout_auth_entry_t *e = &r->entries[r->count++];
    memset(e, 0, sizeof(*e));
    e->id = id; e->added = utc;
    if (label) { strncpy(e->label, label, SCOUT_AUTH_LABEL - 1); e->label[SCOUT_AUTH_LABEL - 1] = 0; }
    return SCOUT_AUTH_ADDED;
}
static bool scout_auth_remove(scout_auth_t *r, unsigned index) {
    if (index >= r->count) return false;
    for (unsigned i = index + 1; i < r->count; i++) r->entries[i - 1] = r->entries[i];
    memset(&r->entries[--r->count], 0, sizeof(r->entries[0]));
    return true;
}
static void scout_auth_remove_all(scout_auth_t *r) { scout_auth_init(r); }
static bool scout_auth_touch(scout_auth_t *r, uint32_t id, uint32_t utc) {
    const int i = scout_auth_find(r, id);
    if (i < 0) return false;
    r->entries[i].last_seen = utc;
    return true;
}
