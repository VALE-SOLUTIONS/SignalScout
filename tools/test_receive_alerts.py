#!/usr/bin/env python3
"""Run the actual indicator timer with mocked hardware and no RF transmitter."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
driver = (root/'firmware-src/components/cyd_c5/cyd_indicator.c').read_text()
driver = '\n'.join(line for line in driver.splitlines() if not line.startswith('#include'))
harness = r'''
#include <assert.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include "cyd_turn.h"
#include "scout_indicator.h"
#include "scout_digital.h"
#define CYD_SIGNAL_NONE 0
#define CYD_SIGNAL_ANALOG 1
#define CYD_SIGNAL_DIGITAL 2
#define CYD_SIGNAL_CONTROL 3
#define CYD_SIGNAL_REMOTE_ID 4
#define CONFIG_CYD_C5_BUZZER_GPIO -1
#define CONFIG_CYD_C5_VIBRATION_GPIO -1
#define CYD_HAS_CODEC 1
#define CYD_PIN_LED -1
#define CYD_CLICK_CLASSIC 0
#define CYD_CLICK_CRICKET 1
#define CYD_CLICK_SCRITCH 2
#define CYD_CLICK_WARBLE 3
#define CYD_CLICK_TICKING 4
#define CYD_CLICK_PACKS 5
#define ESP_OK 0
#define ESP_ERR_NO_MEM 1
#define LEDC_TIMER_0 0
#define LEDC_TIMER_1 1
#define LEDC_CHANNEL_0 0
#define LEDC_CHANNEL_1 1
#define LEDC_LOW_SPEED_MODE 0
#define LEDC_TIMER_10_BIT 10
#define LEDC_AUTO_CLK 0
#define GPIO_DRIVE_CAP_3 3
#define GPIO_MODE_INPUT 0
#define GPIO_PULLUP_ONLY 0
typedef int esp_err_t;
typedef void *rmt_channel_handle_t, *rmt_encoder_handle_t, *esp_timer_handle_t;
typedef struct { unsigned unused; } rmt_symbol_word_t;
typedef struct { struct { unsigned queue_nonblocking; } flags; } rmt_transmit_config_t;
typedef struct { int gpio_num,speed_mode,channel,timer_sel,duty; } ledc_channel_config_t;
typedef struct { int speed_mode,duty_resolution,timer_num,freq_hz,clk_cfg; } ledc_timer_config_t;
typedef struct { void(*callback)(void*); const char *name; bool skip_unhandled_events; } esp_timer_create_args_t;
static int64_t clock_us;
static unsigned clicks, clicked_kind;
static int64_t esp_timer_get_time(void) { return clock_us; }
static unsigned esp_random(void) { return 0; } /* rate mode would pulse as often as possible */
static int ledc_set_duty(int a,int b,unsigned c) { return 0; }
static int ledc_update_duty(int a,int b) { return 0; }
static int ledc_set_freq(int a,int b,unsigned c) { return 0; }
static int ledc_channel_config(const ledc_channel_config_t *a) { return 0; }
static int ledc_timer_config(const ledc_timer_config_t *a) { return 0; }
static int gpio_set_drive_capability(int a,int b) { return 0; }
static int gpio_set_direction(int a,int b) { return 0; }
static int gpio_set_pull_mode(int a,int b) { return 0; }
static int rmt_transmit(void*a,void*b,const void*c,size_t d,const rmt_transmit_config_t*e) { return 0; }
static int esp_timer_create(const esp_timer_create_args_t *a,void **out) { *out=(void*)1; return 0; }
static int esp_timer_start_periodic(void *a,unsigned b) { return 0; }
static int esp_timer_delete(void *a) { return 0; }
static void cyd_audio_click(unsigned kind) { clicks++; clicked_kind=kind; }
'''
harness += driver + r'''
static void advance(unsigned ticks) { while(ticks--) { clock_us+=8333; tick(NULL); } }
int main(void) {
    scout_rf_track_t track={0};
    const unsigned channels[]={5761,5780,5835};
    for(unsigned i=0;i<3;i++) {
        track.best=(scout_rf_hit_t){channels[i],10000,1500,SCOUT_RF_DJI};
        scout_rf_finish_sweep(&track);
    }
    assert(track.shown.kind==SCOUT_RF_DJI && track.shown.mhz==5835 && track.family_checks==3);
    scout_rf_dwell_t dwell={0};
    assert(!scout_rf_dwelt_hit(&dwell,(scout_rf_hit_t){5761,10000,1500,SCOUT_RF_DJI},1000000));
    assert(!scout_rf_dwelt_hit(&dwell,(scout_rf_hit_t){5780,10000,1500,SCOUT_RF_DJI},2500000));
    assert(scout_rf_dwelt_hit(&dwell,(scout_rf_hit_t){5835,10000,1500,SCOUT_RF_DJI},3000000));
    assert(!scout_rf_dwelt_hit(&dwell,(scout_rf_hit_t){0},3100000));
    assert(!scout_rf_dwelt_hit(&dwell,(scout_rf_hit_t){5761,10000,1500,SCOUT_RF_DJI},3200000));
    scout_rf_finish_sweep(&track);scout_rf_finish_sweep(&track);
    assert(!track.shown.kind);
    track=(scout_rf_track_t){0};
    for(unsigned i=0;i<3;i++) {
        track.best=(scout_rf_hit_t){channels[i],10000,1500,SCOUT_RF_UNKNOWN};
        scout_rf_finish_sweep(&track);
    }
    assert(!track.shown.kind); /* generic energy at unrelated frequencies does not confirm */
    int64_t consumed=0, at;
    assert(!scout_hit_new(&consumed,0,100));
    assert(!scout_hit_new(&consumed,200,100)); /* future */
    assert(scout_hit_new(&consumed,100,100));
    assert(!scout_hit_new(&consumed,100,200)); /* redraw/cached track */
    assert(!scout_hit_new(&consumed,200,250200)); /* old capture */
    assert(!scout_hit_new(&consumed,200,250201));
    assert(scout_hit_new(&consumed,300000,300001));
    assert(cyd_indicator_init()==ESP_OK);
    cyd_indicator_enable(true,true);
    cyd_indicator_hits(4); advance(1);
    assert(clicks==1 && clicked_kind==3 && cyd_indicator_halo(&at)==4 && at==clock_us);
    int64_t last=at;
    for(unsigned i=0;i<2400;i++) { cyd_indicator_hits(0); advance(1); }
    assert(clicks==1 && cyd_indicator_halo(&at)==4 && at==last); /* 20 s silence: fade never restarts */
    cyd_indicator_hits(2); advance(1);
    assert(clicks==2 && clicked_kind==2 && cyd_indicator_halo(&at)==2 && at>last);
    advance(3);
    cyd_indicator_enable(true,false); /* mute: visual pulse, no warble */
    cyd_indicator_hits(8); advance(1);
    assert(clicks==2 && cyd_indicator_halo(&at)==8);
    advance(3);
    cyd_indicator_hits(1); cyd_indicator_signals(NULL); advance(1);
    assert(cyd_indicator_halo(&at)==0 && clicks==2); /* cancel pending activity */
    cyd_indicator_enable(true,true);
    cyd_indicator_hits(2|4); advance(1);
    assert(clicks==3 && cyd_indicator_halo(&at)==6); /* simultaneous hits coalesce */
    advance(3);
    cyd_indicator_test(); advance(1);
    assert(clicks==4); /* hardware test remains available in receive-driven mode */
    puts("PASS: fresh-hit deduplication, no retained/random activity, mute, cancellation, halo and test mode");
}
'''
with tempfile.TemporaryDirectory(prefix='scout-receive-') as tmp:
    path=Path(tmp)
    (path/'test.c').write_text(harness)
    exe=path/('test.exe' if os.name=='nt' else 'test')
    command=shlex.split(os.environ.get('CC','cc'))
    command += ['-std=c11','-O2','-UNDEBUG','-I'+str(root/'firmware-src/components/cyd_c5/include'),
                '-I'+str(root/'firmware-src/main/families/c5_c6_c61'),str(path/'test.c'),'-o',str(exe)]
    subprocess.run(command,check=True)
    subprocess.run([str(exe)],check=True)
