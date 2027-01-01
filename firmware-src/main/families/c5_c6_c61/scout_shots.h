/* SPDX-License-Identifier: GPL-3.0-or-later
 * Video screenshots on boards without an SD card: 8-bit frames in the "shots" flash partition, oldest
 * overwritten first. tools/watch_shots.py reads them over USB. */
#pragma once
#include "esp_partition.h"

enum { SCOUT_SHOT_SLOT = 0x9000 };   /* 36 KB: header and a 280 x 118 frame */
#define SCOUT_SHOT_MAGIC 0x31544853u /* "SHT1" */
typedef struct { uint32_t magic, seq; uint16_t width, height, mhz, spare; } scout_shot_header_t;

static const esp_partition_t *scout_shot_partition(void) {
    return esp_partition_find_first((esp_partition_type_t)0x40, ESP_PARTITION_SUBTYPE_ANY, "shots");
}

static bool scout_shot_read_header(const esp_partition_t *p, unsigned slot, scout_shot_header_t *h) {
    return esp_partition_read(p, slot * SCOUT_SHOT_SLOT, h, sizeof(*h)) == ESP_OK && h->magic == SCOUT_SHOT_MAGIC &&
           h->width && h->height && sizeof(*h) + (size_t)h->width * h->height <= SCOUT_SHOT_SLOT;
}

static uint32_t scout_shot_last(const esp_partition_t *p) {
    uint32_t last = 0;
    scout_shot_header_t h;
    for (unsigned i = 0; i < p->size / SCOUT_SHOT_SLOT; ++i)
        if (scout_shot_read_header(p, i, &h) && h.seq > last) last = h.seq;
    return last;
}

/* Saves the decoded picture. Returns its number, or 0 on failure. */
static uint32_t scout_shot_save(unsigned mhz) {
    const esp_partition_t *p = scout_shot_partition();
    const int width = SCOUT_VIDEO_W, height = SCOUT_VIDEO_H;
    const size_t size = (size_t)width * height;
    if (!p || !sv_picture || !sv_v.rows || sizeof(scout_shot_header_t) + size > SCOUT_SHOT_SLOT) return 0;
    uint8_t *copy = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!copy) return 0;
    for (int y = 0; y < height; ++y) {   /* a row not decoded yet takes its nearest decoded neighbour */
        int from = y;
        for (int d = 0; d < height; ++d) {
            const int up = y - d, down = y + d;
            if (up >= 0 && (sv_v.row_seen[up / 8] & (1u << (up % 8)))) { from = up; break; }
            if (down < height && (sv_v.row_seen[down / 8] & (1u << (down % 8)))) { from = down; break; }
        }
        memcpy(copy + (size_t)y * width, sv_picture + (size_t)from * width, width);
    }
    const uint32_t seq = scout_shot_last(p) + 1;
    const size_t at = (size_t)((seq - 1) % (p->size / SCOUT_SHOT_SLOT)) * SCOUT_SHOT_SLOT;
    const scout_shot_header_t h = {SCOUT_SHOT_MAGIC, seq, (uint16_t)width, (uint16_t)height, (uint16_t)mhz, 0};
    const bool ok = esp_partition_erase_range(p, at, SCOUT_SHOT_SLOT) == ESP_OK &&
                    esp_partition_write(p, at + sizeof(h), copy, size) == ESP_OK &&
                    esp_partition_write(p, at, &h, sizeof(h)) == ESP_OK;   /* header last: a partial write is not listed */
    free(copy);
    return ok ? seq : 0;
}
