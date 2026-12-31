"""Exercise the actual profile/home/settings UI against counted display/platform stubs."""
from pathlib import Path
import os, shutil, subprocess, tempfile, sys
R=Path(__file__).resolve().parents[1]; F=R/'firmware-src/main/families/c5_c6_c61'
s=(F/'cyd_ui.h').read_text()
datetime=s[s.index('static void scout_log_datetime('):s.index('static void scout_log_refresh_rows(void) {')]
accent=s[s.index('static uint16_t scout_log_kind_accent('):s.index('static void scout_log_title(')]
source=r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#define CYD_W 240
#define CYD_H 320
#define CYD_RGB(r,g,b) ((uint16_t)(((r)>>3)<<11|((g)>>2)<<5|((b)>>3)))
#define CYD_RED CYD_RGB(255,0,0)
#define CYD_FONT_SMALL 0
#define CYD_FONT_UI 1
#define CYD_FONT_TITLE 2
#define SCOUT_VERSION_LABEL "test-version"
#define SCOUT_BAND_LOW 5362
#define SCOUT_BAND_HIGH 5945
#include "scout_navigation.h"
#include "scout_signal_log.h"
#include "scout_mute_ranges.h"
typedef int cyd_font_t;
typedef struct {const char *name,*value;bool on;} scout_row_t;
static bool touch=true,scout_dark,scout_title_painted;
#define SCOUT_TOUCH touch
static unsigned scout_full_view;
static int width=240,height=320;
static struct {
    unsigned page,ui_section,ui_scroll,ui_focus,ui_confirm,ui_count,profile_kind,profile_mhz,profile_view,return_signals_page;
    bool tuner_open,video_full,spectrum_24,return_signals,dirty;
    int log_selection;
    int64_t last_draw;
    char name_draft[25];
    uint8_t signals_drawn[10];
    unsigned log_row_count,log_page;
    scout_log_row_t log_rows[SCOUT_LOG_INTERVAL_CAP];
} scout={.log_selection=-1};
static unsigned scout_sensitivity,scout_settings_kind;
#define CYD_SIGNAL_ANALOG 1
static bool scout_alert_advanced,scout_profile_config_fault;
static int64_t now=1000000;
static int64_t esp_timer_get_time(void){return now;}
static uint32_t scout_clock_now(int64_t t){return clock_at(&scout_clock,scout_log.run,(uint32_t)(t/1000000));}
static int cyd_width(void){return width;}
static int cyd_height(void){return height;}
static unsigned draw_calls,saves,resets;
static int selected_video=-1;
static bool cyd_frame_begin(void){return false;}
static void cyd_frame_end(int a,int b){(void)a;(void)b;}
static void cyd_fill(int x,int y,int w,int h,uint16_t c){(void)x;(void)y;(void)w;(void)h;(void)c;draw_calls++;}
static void cyd_label(int x,int y,const char *s,uint16_t fg,uint16_t bg,cyd_font_t f){(void)x;(void)y;(void)s;(void)fg;(void)bg;(void)f;draw_calls++;}
static int cyd_label_width(const char *s,cyd_font_t f){(void)f;return strlen(s)*6;}
static cyd_font_t scout_fit_font(const char *s,int w){(void)s;(void)w;return 0;}
static void scout_round(int x,int y,int w,int h,int r,uint16_t c){(void)r;cyd_fill(x,y,w,h,c);}
static void scout_center(int x,int y,int w,const char *s,uint16_t fg,uint16_t bg){(void)w;cyd_label(x,y,s,fg,bg,0);}
static void scout_draw_scrollbar(int x,int y,int h,unsigned first,unsigned visible,unsigned total){(void)x;(void)y;(void)h;(void)first;(void)visible;(void)total;}
static bool scout_battery(int *percent,bool *charging){(void)percent;(void)charging;return false;}
static void scout_spectrum_draw_at(int x,int y,int w,int h,const char *v){(void)v;cyd_fill(x,y,w,h,0);}
static void scout_open_page(unsigned page){scout.page=page;scout.dirty=true;}
static void scout_open_video_result(bool digital){selected_video=digital;scout.page=SCOUT_SCAN_PAGE;}
static void scout_toast(const char *s,uint16_t c,int64_t t){(void)s;(void)c;(void)t;}
static bool scout_profile_config_save(void){saves++;return true;}
static bool scout_profile_factory_reset(void){resets++;return true;}
static void scout_log_checkpoint(int64_t t){(void)t;}
#define SCOUT_LOG_LIST_ROWS(h) ((h)>160?4:1)
static void scout_log_refresh_rows(void){scout.log_row_count=scout_log_build_rows(scout.log_rows,SCOUT_LOG_INTERVAL_CAP);}
static void scout_log_button(bool right){(void)right;}
static void scout_navigation_action(int action){(void)action;}
static void scout_settings_input(int x,int y){(void)x;(void)y;}
static void scout_alerts_input(int x,int y){(void)x;(void)y;}
static void scout_alert_save(const char *key,unsigned value){(void)key;(void)value;}
typedef struct {unsigned used_entries,total_entries;} nvs_stats_t;
#define ESP_OK 0
static int nvs_get_stats(const char *part,nvs_stats_t *stats){(void)part;*stats=(nvs_stats_t){20,100};return 0;}
'''+datetime+accent+r'''
#include "scout_profile_ui.h"
static void tap_row(unsigned row) {
    scout.ui_scroll=row/scout_profile_visible()*scout_profile_visible();
    scout_profile_settings_input(width/2,scout_profile_top()+(row-scout.ui_scroll)*scout_profile_pitch()+6);
}
int main(void) {
    /* All supported types are listed, with a live mapping tied to the last drawn rows. */
    scout_profile_open_signals();
    scout_log_record(SCOUT_LOG_ANALOG,5800,10,now);
    scout_log_record(SCOUT_LOG_RID_WIFI,2412,-40,now);
    scout_profile_signals_draw(now);
    assert(scout.signals_drawn[0]==SCOUT_LOG_RID_WIFI && scout.signals_drawn[1]==SCOUT_LOG_ANALOG);
    /* A reading changes before a tap: activate what was drawn, not a newly sorted index. */
    now+=1000000;scout_log_record(SCOUT_LOG_ANALOG,5800,40,now);scout_log_record(SCOUT_LOG_RID_WIFI,2412,-90,now);
    tap_row(0);assert(scout.page==SCOUT_REMOTE_ID && scout.return_signals);
    scout_profile_open_signals();scout_profile_signals_draw(now);tap_row(0);
    assert(scout.page==SCOUT_SCAN_PAGE && selected_video==0);
    /* Saving/enabling a policy never performs any destructive action. */
    scout.page=SCOUT_SETTINGS;scout.ui_section=3;scout.ui_scroll=0;scout.ui_confirm=0;
    tap_row(4);assert(scout.ui_confirm==11 && !scout_profile_config.policy && !resets);
    scout.ui_scroll=0;tap_row(1);assert(!scout.ui_confirm && !scout_profile_config.policy);
    tap_row(4);scout.ui_scroll=0;tap_row(2);assert(scout_profile_config.policy==1 && !resets);
    tap_row(6);assert((scout_profile_config.policy&4) && !resets);
    tap_row(7);assert(scout.ui_confirm==18 && !resets);scout.ui_scroll=0;tap_row(2);
    assert((scout_profile_config.policy&8) && !resets);
    /* Factory reset is a separate explicitly confirmed local action. */
    scout.ui_section=0;scout.ui_scroll=0;tap_row(4);assert(scout.ui_confirm==2 && !resets);
    scout.ui_scroll=0;tap_row(1);assert(!resets);
    tap_row(4);scout.ui_scroll=0;tap_row(2);assert(resets==1);
    /* Responsive rendering and scrolling use the actual firmware functions. */
    const int dimensions[][2]={{172,320},{240,280},{240,320},{320,172},{160,80}};
    for(unsigned d=0;d<5;d++) {
        width=dimensions[d][0];height=dimensions[d][1];scout.page=SCOUT_MENU;scout_draw_home(now);scout_profile_banner(now);
        scout.ui_section=4;scout_profile_signals_draw(now);scout.ui_scroll=9;scout_profile_signals_draw(now);
    }
    width=240;height=320;scout.page=SCOUT_SIGNAL_LOG;scout.log_selection=0;scout.profile_kind=SCOUT_LOG_ANALOG;scout.profile_mhz=5800;scout.profile_view=0;scout.ui_scroll=0;scout.ui_confirm=0;
    scout_log_set_name(scout_selected_profile(),"Camera");
    scout_row_t rows[16];char texts[8][40];unsigned count=scout_profile_detail_rows(rows,texts);
    assert(!strcmp(rows[0].name,"Camera") && count==13);
    scout_draw_profile(now);
    scout.ui_confirm=1;scout.ui_scroll=0;
    scout_profiles_input(width/2,scout_profile_top()+scout_profile_pitch()+5);assert(scout_log.profile_count==2);
    scout.ui_confirm=1;scout.ui_scroll=0;
    scout_profiles_input(width/2,scout_profile_top()+2*scout_profile_pitch()+5);assert(scout_log.profile_count==1);
    assert(draw_calls && saves);
    puts("PASS: live type navigation after reorder, policy confirmation/no-action-on-save, factory reset confirmation, responsive real UI drawing, profile Forget confirmation");
}
'''
with tempfile.TemporaryDirectory(prefix='scout-ui-') as temp:
    t=Path(temp);(t/'test.c').write_text(source);(t/'cyd_c5.h').write_text('#pragma once\n')
    cc=shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
    if not cc:raise SystemExit('Activate a host C compiler')
    exe=t/('test.exe' if os.name=='nt' else 'test')
    subprocess.run([cc,'-std=c11','-UNDEBUG','-O1','-Wall','-Werror=misleading-indentation','-I'+str(t),'-I'+str(F),str(t/'test.c'),'-lm','-o',str(exe)],check=True)
    if '--compile-only' not in sys.argv:subprocess.run([str(exe)],check=True)
    else:print('PASS: firmware UI C harness compiled (execution not attempted)')
