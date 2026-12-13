/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "fpv_detect.h"
enum { FPV_SCAN, FPV_VERIFY, FPV_HIT, FPV_LOCK };
/* The receiver's phase discriminator reads a normal FM video transmitter's sync below black as polarity
 * -1 (measured on the NM-CYD-C5 with a real transmitter sending normal video, which showed INV with +1).
 * +1 is video turned upside down, which friendly pilots rarely do: shown as "INV", a hint, not proof. */
#define FPV_NORMAL_POLARITY (-1)
static inline bool fpv_inverted(int polarity) { return polarity && polarity != FPV_NORMAL_POLARITY; }
/* Carrier offset from the tuned LO, in kHz, from one capture's discriminator bins (fpv_detect: 10 samples
 * of 256-step phase at 20 MS/s, so one unit = 7.8125 kHz). The VTX's PLL holds the AVERAGE frequency on
 * its channel, so the mean is the carrier whatever the picture. Normal video reads sync high, so the bins
 * run opposite to frequency (FPV_NORMAL_POLARITY). */
static inline int32_t fpv_carrier_khz(const int16_t *bins, unsigned n) {
    int64_t sum = 0;
    for (unsigned i = 0; i < n; i++) sum += bins[i];
    return (int32_t)(FPV_NORMAL_POLARITY * sum * 125 / (16 * (int64_t)n));   /* x 7.8125 kHz */
}
typedef struct {
    unsigned mode, h_bursts, v_bursts;
    int polarity;
    int64_t deadline, last_sync;
} fpv_scan_t;
#ifdef SCOUT_RUST_CORE
extern void rust_fpv_resume(fpv_scan_t *);
extern bool rust_fpv_observe(fpv_scan_t *, fpv_evidence_t, int64_t);
#define fpv_resume rust_fpv_resume
#define fpv_observe rust_fpv_observe
_Static_assert(sizeof(fpv_scan_t)==32, "Rust scan ABI size");
_Static_assert(sizeof(fpv_evidence_t)==12, "Rust evidence ABI size");
#else
static void fpv_resume(fpv_scan_t *s) { *s = (fpv_scan_t){0}; }
static bool fpv_observe(fpv_scan_t *s, fpv_evidence_t e, int64_t now) {
    if (s->mode == FPV_VERIFY && now >= s->deadline) {
        fpv_resume(s);
        return false;
    }
    bool h = e.h_pairs >= 4;
    if (s->mode == FPV_HIT || s->mode == FPV_LOCK) {
        if (h && e.polarity == s->polarity) s->last_sync = now;
        return false;
    }
    if (s->mode == FPV_SCAN) {
        if (!h) return false;
        s->mode = FPV_VERIFY;
        s->polarity = e.polarity;
        s->deadline = now + 400000;
    }
    if (e.polarity == s->polarity) {
        if (h) s->h_bursts++;
        if (e.v_pairs >= 2) s->v_bursts++;
    }
    if (s->h_bursts >= 3 && s->v_bursts) {
        s->mode = FPV_HIT;
        s->last_sync = now;
        return true;
    }
    return false;
}

#endif
