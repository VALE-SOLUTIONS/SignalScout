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
#include <string.h>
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
typedef struct {const char *name,*value;bool on,plain;} scout_row_t;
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
typedef struct {int x,y,w,h;unsigned c;} fill_t;
static fill_t fills[16384],rounds[1024];static unsigned nfills,nrounds,nlabels;
static struct {int x,y;unsigned fg;char text[64];} labels[2048];
static void clear_rec(void){nfills=nrounds=nlabels=0;}
static void cyd_fill(int x,int y,int w,int h,uint16_t c){if(nfills<16384)fills[nfills++]=(fill_t){x,y,w,h,c};draw_calls++;}
static void cyd_label(int x,int y,const char *s,uint16_t fg,uint16_t bg,cyd_font_t f){(void)bg;(void)f;if(nlabels<2048){labels[nlabels].x=x;labels[nlabels].y=y;labels[nlabels].fg=fg;snprintf(labels[nlabels].text,64,"%s",s);nlabels++;}draw_calls++;}
static bool has_label(const char *s){for(unsigned i=0;i<nlabels;i++)if(!strcmp(labels[i].text,s))return true;return false;}
static bool has_label_prefix(const char *s){for(unsigned i=0;i<nlabels;i++)if(!strncmp(labels[i].text,s,strlen(s)))return true;return false;}
static bool has_fill(int x,int y,int w,int h){for(unsigned i=0;i<nfills;i++)if(fills[i].x==x&&fills[i].y==y&&fills[i].w==w&&fills[i].h==h)return true;return false;}
static bool has_round(int x,int y,int w){for(unsigned i=0;i<nrounds;i++)if(rounds[i].x==x&&rounds[i].y==y&&rounds[i].w==w)return true;return false;}
static int cyd_label_width(const char *s,cyd_font_t f){(void)f;return strlen(s)*6;}
static cyd_font_t scout_fit_font(const char *s,int w){(void)s;(void)w;return 0;}
static void scout_round(int x,int y,int w,int h,int r,uint16_t c){(void)r;if(nrounds<1024)rounds[nrounds++]=(fill_t){x,y,w,h,c};cyd_fill(x,y,w,h,c);}
static void scout_center(int x,int y,int w,const char *s,uint16_t fg,uint16_t bg){(void)w;cyd_label(x,y,s,fg,bg,0);}
static void scout_draw_scrollbar(int x,int y,int h,unsigned first,unsigned visible,unsigned total){(void)x;(void)y;(void)h;(void)first;(void)visible;(void)total;}
static bool battery_present;static int battery_percent_value=55;static bool battery_charging;
static bool scout_battery(int *percent,bool *charging){*percent=battery_percent_value;*charging=battery_charging;return battery_present;}
static unsigned toasts;static char last_toast[64];
static void scout_spectrum_draw_at(int x,int y,int w,int h,const char *v){(void)v;cyd_fill(x,y,w,h,0);}
static void scout_open_page(unsigned page){scout.page=page;scout.dirty=true;}
static void scout_open_video_result(bool digital){selected_video=digital;scout.page=SCOUT_SCAN_PAGE;}
static void scout_toast(const char *s,uint16_t c,int64_t t){(void)c;(void)t;toasts++;snprintf(last_toast,sizeof(last_toast),"%s",s);}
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

    /* ---- UI revision checks ---- */
    const uint16_t white=CYD_RGB(238,243,250),header_grey=CYD_RGB(40,42,46);
    width=240;height=320;scout.page=SCOUT_MENU;scout.ui_section=0;scout.ui_focus=0;
    /* Header: dark grey, date and time separated by one space and no comma, USB text without a gauge, no Back arrow. */
    scout_clock=(wall_clock_t){0};clock_boot(&scout_clock,scout_log.run);clock_set(&scout_clock,CLOCK_EARLIEST+100u*86400u+9*3600u+5*60u,now/1000000);
    clear_rec();scout_title_painted=true;battery_present=false;scout_profile_banner(now+7000000);
    assert(has_fill(0,0,240,40) && fills[0].c==header_grey && has_label("USB") && !has_label("<"));
    {bool stamp=false;for(unsigned i=0;i<nlabels;i++)if(strlen(labels[i].text)==11 && labels[i].text[2]=='-' && labels[i].text[5]==' ' && labels[i].text[8]==':' && !strchr(labels[i].text,','))stamp=true;assert(stamp);}
    assert(has_label("test-version"));
    /* Battery icon (outline, fill level, percent, bolt while charging) when a gauge exists. */
    battery_present=true;battery_percent_value=55;battery_charging=true;clear_rec();scout_title_painted=true;scout_profile_banner(now+8000000);
    assert(has_label("55%") && !has_label("USB") && has_fill(240-8-22-3,2,22,10) && has_fill(240-8-22-3+2,4,(22-4)*55/100,6));
    battery_charging=false;battery_percent_value=10;clear_rec();scout_title_painted=true;scout_profile_banner(now+9000000);assert(has_label("10%"));
    battery_present=false;
    /* Page titles live in the header; a settings sub-page shows its name there. */
    scout.page=SCOUT_SETTINGS;scout.ui_section=1;clear_rec();scout_title_painted=true;scout_profile_banner(now+10000000);assert(has_label("Detection"));
    scout.ui_section=8;clear_rec();scout_title_painted=true;scout_profile_banner(now+11000000);assert(has_label("Freq Range"));
    scout.page=SCOUT_MENU;scout.ui_section=0;
    /* Home: trapezoid notch 11 deep and 75 wide (was 7 and 15); clamped on narrow screens; no empty-state text. */
    memset(scout_log_live,0,0);scout_log_live_clear();scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;
    clear_rec();scout_draw_home(now);
    for(int k=0;k<11;k++)assert(has_fill(120-37+k,244+k,75-2*k,1));
    assert(!has_label("No current signals") && !has_label_prefix("No "));
    width=100;clear_rec();scout_draw_home(now);{const int nw=100-16-36;for(int k=0;k<(nw-3)/2+1 && k<11;k++)assert(has_fill(50-nw/2+k,height-64-12+k,nw-2*k,1));}
    width=240;
    for(unsigned k=0;k<10;k++)scout_log_record(k,(k<4||k==8)?5800:2440,k==5?-50:30,now);
    clear_rec();scout_draw_home(now);
    {unsigned left=0,right=0,rotated=0,upright=0;
     for(unsigned i=0;i<nlabels;i++)for(unsigned k=0;k<10;k++)if(!strcmp(labels[i].text,scout_type_short[k])){if(labels[i].x<120)left++;else right++;}
     for(unsigned i=0;i<nfills;i++)if(fills[i].c==white){if(fills[i].w==2&&fills[i].h==1)rotated++;if(fills[i].w==1&&fills[i].h==2)upright++;}
     assert(left==9 && right==1 && rotated>0 && !upright);}
    clear_rec();scout_draw_home(now);
    /* Profile view: read-only rows are plain text; editable rows keep buttons; dividers span label end to value start. */
    scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;scout_log_live_clear();
    scout_log_record(SCOUT_LOG_ANALOG,5800,10,now);scout_log_set_name(0,"Camera");
    scout.page=SCOUT_SIGNAL_LOG;scout.log_selection=0;scout.profile_kind=SCOUT_LOG_ANALOG;scout.profile_mhz=5800;scout.profile_view=0;scout.ui_scroll=0;scout.ui_confirm=0;
    clear_rec();scout_draw_profile(now);
    for(int r=0;r<6;r++)assert(!has_round(8,44+r*scout_profile_pitch(),220));
    {const int lw=(int)strlen("Signal Type")*6,vw=(int)strlen(scout_log_names[SCOUT_LOG_ANALOG])*6,x0=16+lw+5,x1=240-24-vw-5;assert(has_fill(x0,44+3*scout_profile_pitch()+10,x1-x0,1));}
    scout.ui_scroll=4;clear_rec();scout_draw_profile(now);assert(has_label("Last Detect Lost") && has_label("Null"));scout.ui_scroll=0;   /* never lost: Null */
    scout.ui_scroll=7;clear_rec();scout_draw_profile(now);assert(has_round(8,44+2*scout_profile_pitch(),220));   /* Alarm (row 9) is a button */
    scout.ui_scroll=0;
    /* Narrow screens keep the stacked value layout with no divider. */
    width=172;clear_rec();scout_draw_profile(now);{const int lw=(int)strlen("Last Detect Start")*6;for(unsigned i=0;i<nfills;i++)assert(!(fills[i].h==1&&fills[i].x==16+lw+5));}
    width=240;
    /* Timeline: a plain list, no buttons; Lost is indented by one character. */
    scout_log_lost(SCOUT_LOG_ANALOG,5800,now+2000000);scout_log_record(SCOUT_LOG_ANALOG,5800,12,now+3000000);
    scout.profile_view=1;clear_rec();scout_draw_profile(now);
    assert(has_label_prefix("Spotted ") && has_label_prefix(" Lost ") && !has_label("Start") && !has_label("Lost"));
    for(int r=0;r<6;r++)assert(!has_round(8,44+r*scout_profile_pitch(),220));
    scout.profile_view=0;
    /* Detection: exact numeric entry replaces preset cycling. */
    assert(scout_profile_config_defaults(100000,16000).detection_timeout_s==5);
    scout.page=SCOUT_SETTINGS;scout.ui_section=1;scout.ui_scroll=0;scout.ui_confirm=0;scout.profile_view=0;
    scout_profile_config.min_mhz=5362;scout_profile_config.max_mhz=5945;scout_profile_config.detection_timeout_s=5;scout_profile_config.bands=3;
    tap_row(1);assert(scout.ui_section==8 && !strcmp(scout.name_draft,"5362") && !strcmp(scout.name_draft+8,"5945"));
    #define PRESS(item) do{int px,py;assert(scout_num_point(item,&px,&py));scout_profile_settings_input(px,py);}while(0)
    #define TYPE(text) do{for(const char *q=text;*q;q++)PRESS(*q-'0');}while(0)
    for(int k=0;k<4;k++)PRESS(SCOUT_NUM_DEL);TYPE("5658");scout_draw_profile(now);
    unsigned before=saves;PRESS(SCOUT_NUM_SAVE);
    assert(scout.ui_section==1 && scout_profile_config.min_mhz==5658 && scout_profile_config.max_mhz==5945 && saves==before+1);
    tap_row(1);PRESS(SCOUT_NUM_MAX);for(int k=0;k<4;k++)PRESS(SCOUT_NUM_DEL);TYPE("5600");   /* below min */
    before=saves;toasts=0;PRESS(SCOUT_NUM_SAVE);assert(scout.ui_section==8 && toasts==1 && scout_profile_config.max_mhz==5945 && saves==before);
    for(int k=0;k<4;k++)PRESS(SCOUT_NUM_DEL);TYPE("5917");PRESS(SCOUT_NUM_SAVE);assert(scout.ui_section==1 && scout_profile_config.max_mhz==5917);
    tap_row(1);PRESS(SCOUT_NUM_MIN);for(int k=0;k<4;k++)PRESS(SCOUT_NUM_DEL);TYPE("2400");toasts=0;PRESS(SCOUT_NUM_SAVE);   /* outside hardware range */
    assert(scout.ui_section==8 && toasts==1 && scout_profile_config.min_mhz==5658);
    for(int k=0;k<4;k++)PRESS(SCOUT_NUM_DEL);toasts=0;PRESS(SCOUT_NUM_SAVE);assert(toasts==1 && scout.ui_section==8);   /* empty */
    PRESS(SCOUT_NUM_CANCEL);assert(scout.ui_section==1 && scout_profile_config.min_mhz==5658);
    tap_row(2);assert(scout.ui_section==9 && !strcmp(scout.name_draft,"5"));
    PRESS(SCOUT_NUM_DEL);TYPE("1200");assert(!strcmp(scout.name_draft,"120"));   /* at most three digits */
    PRESS(SCOUT_NUM_SAVE);assert(scout.ui_section==1 && scout_profile_config.detection_timeout_s==120);
    tap_row(2);for(int k=0;k<3;k++)PRESS(SCOUT_NUM_DEL);TYPE("2");toasts=0;PRESS(SCOUT_NUM_SAVE);assert(toasts==1 && scout.ui_section==9 && scout_profile_config.detection_timeout_s==120);
    PRESS(SCOUT_NUM_DEL);TYPE("7");PRESS(SCOUT_NUM_SAVE);assert(scout_profile_config.detection_timeout_s==7);
    tap_row(2);scout_draw_profile(now);scout_profile_settings_draw();scout_profile_settings_input(20,20);assert(scout.ui_section==1);   /* header back */
    /* Bands: per-band enable. */
    tap_row(0);assert(scout.ui_section==7);tap_row(0);assert(scout_profile_config.bands==2);tap_row(1);assert(scout_profile_config.bands==0);tap_row(0);tap_row(1);assert(scout_profile_config.bands==3);
    scout_profile_settings_input(20,20);assert(scout.ui_section==1);
    /* Button-only boards reach every popup control. */
    touch=false;tap_row(1);for(unsigned k=0;k<15;k++){scout.ui_focus=k;scout_new_button(false,false);}scout_new_button(false,true);touch=true;
    scout.ui_section=0;
    puts("PASS: live type navigation after reorder, policy confirmation/no-action-on-save, factory reset confirmation, responsive real UI drawing, profile Forget confirmation, dark header + battery icon/USB fallback, trapezoid notch, rotated white icon + bullet overflow, plain read-only rows + Null, label-to-value divider, plain Spotted/ Lost timeline, exact numeric Freq Range/Timeout entry with validation, per-band enable");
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
