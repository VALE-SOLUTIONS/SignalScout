#!/usr/bin/env python3
"""Exercise digital baseline setup with an allocator that has no PSRAM."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
FAMILY = ROOT / "firmware-src/main/families/c5_c6_c61"
source = (FAMILY / "cyd_ui.h").read_text(encoding="utf-8")
start = source.index("static void scout_cal_begin(void) {")
end = source.index("static void scout_cal_input", start)
harness = r'''#include <assert.h>
#include <stdlib.h>
#include "scout_signal_cal.h"
#define SCOUT_SPEC_W 320
#define MALLOC_CAP_8BIT 1
#define MALLOC_CAP_SPIRAM 2
typedef struct { int unused; } scout_rf_track_t, scout_control_t;
static struct { scout_rf_track_t digital; scout_control_t control;
    unsigned spectrum_step; bool spectrum_valid, dirty;
    int16_t spectrum_plot[SCOUT_SPEC_W]; } scout;
static struct { scout_signal_cal_t cal; } scout_cold;
static int dummy;
static int *scout_rid = &dummy;
static int64_t esp_timer_get_time(void) { return 100; }
static void scout_start_auto(bool unused) { (void)unused; }
static void scout_rid_start(void) {}
static bool exhaust;
static void *heap_caps_malloc(size_t size, unsigned caps) {
    if (exhaust || (caps & MALLOC_CAP_SPIRAM)) return NULL;
    return malloc(size);
}
static void scout_cal_finish(bool passed) {
    scout_cold.cal.stage = passed ? SCOUT_CAL_REVIEW : SCOUT_CAL_FAILED;
}
'''
harness += source[start:end] + r'''
int main(void) {
    scout_cold.cal.tool = SCOUT_CAL_DIGITAL;
    scout_cal_begin();
    assert(scout_cold.cal.stage == SCOUT_CAL_BASELINE && scout_cold.cal.quiet_plot);
    for (unsigned i = 0; i < SCOUT_SPEC_W; ++i) assert(scout_cold.cal.quiet_plot[i] == INT16_MIN);
    free(scout_cold.cal.quiet_plot);
    scout_cold.cal.quiet_plot = NULL;
    exhaust = true;
    scout_cal_begin();
    assert(scout_cold.cal.stage == SCOUT_CAL_FAILED);
}
'''
with tempfile.TemporaryDirectory(dir=os.getenv("TMPDIR")) as work:
    path = Path(work)
    (path / "test.c").write_text(harness, encoding="utf-8")
    exe = path / "test.exe"
    subprocess.run([*shlex.split(os.getenv("CC", "cc")), "-std=c11", "-I", str(FAMILY),
                    str(path / "test.c"), "-o", str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
