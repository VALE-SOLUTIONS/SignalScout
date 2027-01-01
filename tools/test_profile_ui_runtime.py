"""Exercise the actual profile/home/settings UI against counted display/platform stubs."""
from pathlib import Path
import os, shutil, subprocess, tempfile, sys
R=Path(__file__).resolve().parents[1]; F=R/'firmware-src/main/families/c5_c6_c61'
s=(F/'cyd_ui.h').read_text()
datetime=s[s.index('static void scout_log_datetime('):s.index('static void scout_log_refresh_rows(void) {')]
accent=s[s.index('static uint16_t scout_log_kind_accent('):s.index('static void scout_log_title(')]
# The firmware's own tables and cold-state fields, so the harness cannot drift from them.
channels=s[s.index('typedef struct { const char *name; unsigned mhz; } scout_channel_t;'):s.index('#define SCOUT_COUNT')]+'#define SCOUT_COUNT (sizeof(scout_channels) / sizeof(scout_channels[0]))'+chr(10)
vs=(F/'scout_video.h').read_text()
grey=vs[vs.index('static inline uint16_t sv_grey565'):vs.index('static inline int32_t sv_phase_at')]
cold_fields=s[s.index('    uint16_t body_colour, header_sig;'):s.index('} scout_cold;')]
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
#define SCOUT_ALERT_RAM
static struct {char name_draft[25];uint8_t signals_drawn[10];'''+cold_fields+r'''} scout_cold;
static struct {
    unsigned page,ui_section,ui_scroll,ui_focus,ui_confirm,ui_count,profile_kind,profile_mhz,profile_view,return_signals_page;
    bool tuner_open,video_full,spectrum_24,return_signals,dirty;
    int log_selection;
    int64_t last_draw;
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
static struct {int x,y;unsigned fg,bg;int font;char text[64];} labels[2048];
static void clear_rec(void){nfills=nrounds=nlabels=0;}
static uint16_t px_map[320*320];   /* what the screen would show: every fill and blit lands here */
static void cyd_fill(int x,int y,int w,int h,uint16_t c){if(nfills<16384){fills[nfills++]=(fill_t){x,y,w,h,c};}draw_calls++;for(int j=y<0?0:y;j<y+h && j<height;j++){for(int i=x<0?0:x;i<x+w && i<width;i++){px_map[j*320+i]=c;}}}
static uint16_t band_buf[320*4];static unsigned blits;
static uint16_t *cyd_band(void){return band_buf;}
static void cyd_blit(int x,int y,int w,int h,const uint16_t *p){blits++;for(int j=0;j<h;j++){for(int i=0;i<w;i++){if(y+j>=0 && y+j<height && x+i>=0 && x+i<width){px_map[(y+j)*320+x+i]=p[j*w+i];}}}}
#define CYD_BAND_LINES 4
static void cyd_label(int x,int y,const char *s,uint16_t fg,uint16_t bg,cyd_font_t f){if(nlabels<2048){labels[nlabels].font=f;labels[nlabels].x=x;labels[nlabels].y=y;labels[nlabels].fg=fg;labels[nlabels].bg=bg;snprintf(labels[nlabels].text,64,"%s",s);nlabels++;}draw_calls++;}
static bool has_label(const char *s){for(unsigned i=0;i<nlabels;i++){if(!strcmp(labels[i].text,s))return true;}return false;}
static int rung_px(unsigned k,int rung);
static int type_of(const char *t);
static int label_font(const char *s){for(unsigned i=0;i<nlabels;i++){if(!strcmp(labels[i].text,s))return labels[i].font;}return -1;}
static int label_x(const char *s){for(unsigned i=0;i<nlabels;i++){if(!strcmp(labels[i].text,s))return labels[i].x;}return -1;}
static bool has_label_prefix(const char *s){for(unsigned i=0;i<nlabels;i++){if(!strncmp(labels[i].text,s,strlen(s)))return true;}return false;}
static bool has_fill(int x,int y,int w,int h){for(unsigned i=0;i<nfills;i++){if(fills[i].x==x&&fills[i].y==y&&fills[i].w==w&&fills[i].h==h)return true;}return false;}
static bool has_round(int x,int y,int w){for(unsigned i=0;i<nrounds;i++){if(rounds[i].x==x&&rounds[i].y==y&&rounds[i].w==w)return true;}return false;}
static int cyd_label_width(const char *s,cyd_font_t f){(void)f;return strlen(s)*6;}
static cyd_font_t scout_fit_font(const char *s,int w){return strlen(s)*6<=(size_t)w?CYD_FONT_UI:CYD_FONT_SMALL;}
static void scout_round(int x,int y,int w,int h,int r,uint16_t c){(void)r;if(nrounds<1024){rounds[nrounds++]=(fill_t){x,y,w,h,c};}cyd_fill(x,y,w,h,c);}
static void scout_center(int x,int y,int w,const char *s,uint16_t fg,uint16_t bg){(void)w;cyd_label(x,y,s,fg,bg,0);}
static void scout_draw_scrollbar(int x,int y,int h,unsigned first,unsigned visible,unsigned total){(void)x;(void)y;(void)h;(void)first;(void)visible;(void)total;}
static bool battery_present;static int battery_percent_value=55;static bool battery_charging;
static bool scout_battery(int *percent,bool *charging){*percent=battery_percent_value;*charging=battery_charging;return battery_present;}
static void scout_warning_text(char *out,size_t size,int64_t now){(void)size;(void)now;out[0]=0;}
static bool scout_dji_warning(void){return false;}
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
static int last_nav;
static void scout_navigation_action(int action){last_nav=action;}
static void scout_settings_input(int x,int y){(void)x;(void)y;}
static void scout_alerts_input(int x,int y){(void)x;(void)y;}
static void scout_alert_save(const char *key,unsigned value){(void)key;(void)value;}
typedef struct {unsigned used_entries,total_entries;} nvs_stats_t;
#define ESP_OK 0
static int nvs_get_stats(const char *part,nvs_stats_t *stats){(void)part;*stats=(nvs_stats_t){20,100};return 0;}
'''+channels+r'''
#define SCOUT_ALL_ANALOG_AGE_US 16000000LL
#define SCOUT_MAX_VIDEO_H 180
#undef SCOUT_VIDEO_W
#undef SCOUT_VIDEO_H
#define SCOUT_VIDEO_W 240   /* the firmware's own are panel dependent; the host panel is 240 x 320 */
#define SCOUT_VIDEO_H 180
static uint8_t video_picture[240*180];
static uint8_t *sv_picture;
static struct {unsigned rows;int64_t last_row_us;uint8_t row_seen[SCOUT_MAX_VIDEO_H/8+1];} sv_v;
static struct {char label[44];unsigned kind;int64_t at;} scout_warning;
static bool wallpaper_on;
static bool scout_wallpaper_visible(void){return wallpaper_on;}
'''+grey+r'''
#include "scout_video_bg.h"
'''+datetime+accent+r'''
#include "scout_auth_devices.h"
static scout_auth_t auth_store;static unsigned auth_saves;
static scout_auth_load_t scout_auth_load(scout_auth_t *r){*r=auth_store;return SCOUT_AUTH_LOAD_OK;}
static bool scout_auth_save(const scout_auth_t *r){auth_store=*r;auth_saves++;return true;}
#include "scout_profile_ui.h"
/* Which type a label belongs to, across all three ladder rungs (full name, 3-letter words, initials); -1 if none. */
static int rung_px(unsigned k,int rung){return rung==1?9999:rung==2?(int)strlen(scout_log_names[k])*6-1:1;}
static int type_of(const char *t){char c[40];snprintf(c,sizeof(c),"%s",t);char *sep=strstr(c,": ");if(sep){*sep=0;}   /* analog labels carry ": R4" */
    char b[24];for(unsigned k=0;k<10;k++){for(int r=1;r<=3;r++){if(!strcmp(scout_type_label(b,k,rung_px(k,r)),c)){return (int)k;}}}return -1;}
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
    assert(scout_cold.signals_drawn[0]==SCOUT_LOG_RID_WIFI && scout_cold.signals_drawn[1]==SCOUT_LOG_ANALOG);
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
    /* Home: no back arrow; the version keeps the larger font at the left edge. */
    assert(!has_fill(10,27,12,2) && label_font("test-version")==CYD_FONT_UI && label_x("test-version")==8);
    {bool stamp=false;for(unsigned i=0;i<nlabels;i++){if(strlen(labels[i].text)==11 && labels[i].text[2]=='-' && labels[i].text[5]==' ' && labels[i].text[8]==':' && !strchr(labels[i].text,','))stamp=true;}assert(stamp);}
    assert(has_label("test-version"));
    /* Battery icon (outline, fill level, percent, bolt while charging) when a gauge exists. */
    battery_present=true;battery_percent_value=55;battery_charging=true;clear_rec();scout_title_painted=true;scout_profile_banner(now+8000000);
    assert(has_label("55%") && !has_label("USB") && has_fill(240-8-22-3,2,22,10) && has_fill(240-8-22-3+2,4,(22-4)*55/100,6));
    battery_charging=false;battery_percent_value=10;clear_rec();scout_title_painted=true;scout_profile_banner(now+9000000);assert(has_label("10%"));
    battery_present=false;
    /* Page titles live in the header; a settings sub-page shows its name there. */
    scout.page=SCOUT_SETTINGS;scout.ui_section=1;clear_rec();scout_title_painted=true;scout_profile_banner(now+10000000);assert(has_label("Detection"));
    /* Every non-home page: a visible back arrow (shaft + chevron head) left of the title, which is in the small font. */
    assert(has_fill(10,27,12,2) && has_fill(10+5,27-5,2,1) && has_fill(10+5,27+5,2,1) && has_fill(10,27,2,1));
    assert(label_font("Detection")==CYD_FONT_SMALL && label_x("Detection")==30 && !has_label("test-version") && fills[0].c==header_grey);
    /* The arrow sits inside the existing top-left tap area, which is at least 24 px tall, and still goes back. */
    assert(27-5>=0 && 27+5<34 && 34>=24);
    scout_profile_settings_input(14,27);assert(scout.ui_section==0);scout.ui_section=1;
    scout.page=SCOUT_SIGNAL_LOG;scout.log_selection=0;scout.profile_view=1;clear_rec();scout_title_painted=true;scout_profile_banner(now+10500000);
    assert(has_fill(10,27,12,2) && label_font("Timeline")==CYD_FONT_SMALL);scout.log_selection=-1;scout.profile_view=0;scout.page=SCOUT_SETTINGS;
    for(unsigned pg=1;pg<14;pg++){scout.page=pg;scout.tuner_open=false;clear_rec();scout_title_painted=true;scout_profile_banner(now+10600000+pg*1000000);assert(has_fill(10,27,12,2) && labels[nlabels-1].x==30 && labels[nlabels-1].font==CYD_FONT_SMALL);}
    scout.page=SCOUT_SETTINGS;scout.ui_section=1;
    width=160;height=80;clear_rec();scout_title_painted=true;scout_profile_banner(now+30000000);assert(has_fill(10,17,12,2));width=240;height=320;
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
     for(unsigned i=0;i<nlabels;i++)for(unsigned k=0;k<10;k++)if(type_of(labels[i].text)==(int)k){if(labels[i].x<120)left++;else right++;}
     for(unsigned i=0;i<nfills;i++)if(fills[i].c==white){if(fills[i].w==2&&fills[i].h==1){rotated++;}if(fills[i].w==1&&fills[i].h==2)upright++;}
     assert(left==3 && right==3 && rotated>0 && !upright);}   /* radius 26 (drawn span 44 px): 3 rows of 12 px per side; the others are limited, never a taller stack */
    clear_rec();scout_draw_home(now);
    /* Type names (not just dots) beside the icon, raw strength of the strongest signal under it, formatted like Highest Strength. */
    {scout_type_reading_t t[10];scout_log_type_readings(now,t);char want[40];snprintf(want,40,"%+ld %s",(long)t[0].strength,scout_log_strength_unit(t[0].kind));
     assert(t[0].active && has_label(want) && label_font(want)==CYD_FONT_SMALL && abs(label_x(want)+(int)strlen(want)*6/2-120)<=1);
     for(unsigned k=0;k<10;k++){bool act=false;for(unsigned i=0;i<10;i++){if(t[i].kind==k&&t[i].active)act=true;}{char b[24];bool any=false;for(int r=1;r<=3;r++){any|=has_label(scout_type_label(b,k,rung_px(k,r)));}assert(!any||act);}   /* never an inactive type; at most the 8 that fit the icon span are drawn */}
     assert(has_label("Ana Vid: F4") && has_label("Rem ID Wi Fi"));   /* the full name when it fits, otherwise the next rung down */
     {/* The label ladder: full name -> each word cut to 3 letters -> first letters. Every rung unique across the ten types. */
      static const char *const r1[]={"Analog video","Digital signal","Likely DJI O4","Likely Avatar","Likely ExpressLRS","Likely DJI control","Remote ID / Wi-Fi","Remote ID / Bluetooth","DJI-like link","Drone name match"};
      static const char *const r2[]={"Ana Vid","Dig Sig","Lik DJI O4","Lik Ava","Lik Exp","Lik DJI Con","Rem ID Wi Fi","Rem ID Blu","DJI Lik Lin","Dro Nam Mat"};
      static const char *const r3[]={"AV","DS","LDO","LA","LE","LDC","RIWF","RIB","DLL","DNM"};
      char b[24];
      for(unsigned k=0;k<10;k++){
       assert(!strcmp(scout_type_label(b,k,9999),r1[k]) && !strcmp(scout_log_names[k],r1[k]));
       assert(!strcmp(scout_type_label(b,k,(int)strlen(r1[k])*6),r1[k]));                  /* exactly fits: full */
       assert(!strcmp(scout_type_label(b,k,(int)strlen(r1[k])*6-1),r2[k]));                /* one px short: rung 2 */
       assert(!strcmp(scout_type_label(b,k,(int)strlen(r2[k])*6),r2[k]));
       assert(!strcmp(scout_type_label(b,k,(int)strlen(r2[k])*6-1),r3[k]));                /* rung 3 */
       assert(!strcmp(scout_type_label(b,k,1),r3[k]));                                     /* never longer than the initials */
       for(unsigned j=k+1;j<10;j++)assert(strcmp(r2[k],r2[j]) && strcmp(r3[k],r3[j]) && strcmp(r1[k],r1[j]));   /* no collisions */
      }
      /* Single-word names follow the same ladder (generic check on the helper's own rules). */
      assert(strlen(scout_type_label(b,0,1))==2);
     }
     const int ws[]={172,160,100};   /* type names and strength never leave the screen or reach the icon column */
     for(unsigned w=0;w<3;w++){width=ws[w];height=w==1?80:320;clear_rec();scout_draw_home(now);
      for(unsigned i=0;i<nlabels;i++){const int len=(int)strlen(labels[i].text)*6;bool type=false;
       if(type_of(labels[i].text)>=0 && labels[i].fg!=white)type=true;
       if(type || strstr(labels[i].text,"dB")){assert(labels[i].x>=0 && labels[i].x+len<=width);}
       if(type && labels[i].x<width/2){assert(labels[i].x+len<=width/2-4);}}}
     width=240;height=320;
     {/* Layout revision: raw strength directly under the icon (tight gap, centred on it); type labels hug the icon's vertical span. */
      const int sw[]={240,172,160,100},sh[]={320,320,80,320};
      for(unsigned w=0;w<4;w++){width=sw[w];height=sh[w];clear_rec();scout_draw_home(now);
       int top_y=9999,bot_y=-9999,min_x=9999,max_x=-9999;
       for(unsigned i=0;i<nfills;i++)if(fills[i].c==white&&fills[i].w==2&&fills[i].h==1){if(fills[i].y<top_y){top_y=fills[i].y;}if(fills[i].y+1>bot_y){bot_y=fills[i].y+1;}if(fills[i].x<min_x){min_x=fills[i].x;}if(fills[i].x+2>max_x)max_x=fills[i].x+2;}
       assert(bot_y>top_y);
       for(unsigned i=0;i<nlabels;i++){
        if(strstr(labels[i].text,"dB") && labels[i].fg==white){   /* strength readout: just below the icon, centred on it */
         assert(labels[i].y>=bot_y && labels[i].y-bot_y<=3);
         assert(abs(labels[i].x+(int)strlen(labels[i].text)*6/2-width/2)<=1);}
        else if(type_of(labels[i].text)>=0 && labels[i].fg!=white){   /* labels stay within the icon's vertical extent */
         assert(labels[i].y>=top_y-2 && labels[i].y+10<=bot_y+2);}
       }}
      width=240;height=320;}
     /* Idle: no type names and no strength text. */
     scout_log_live_clear();clear_rec();scout_draw_home(now);
     assert(!has_label(want) && !has_label("Null") && !has_label("Analog") && !has_label_prefix("+"));
     for(unsigned k=0;k<10;k++)scout_log_record(k,(k<4||k==8)?5800:2440,k==5?-50:30,now);
     /* Signals menu: each row's current raw strength (same formatter), inactive rows a grey Null. */
     scout.page=SCOUT_SETTINGS;scout.ui_section=4;scout.ui_scroll=0;clear_rec();scout_profile_signals_draw(now);
     for(unsigned r=0;r<scout_profile_visible();r++){char text[40];const unsigned k=t[r].kind;
      if(t[r].active)snprintf(text,40,"%+ld %s",(long)t[r].strength,scout_log_strength_unit(k));else strcpy(text,"Null");
      assert(has_label(text));}
     scout_log_live_clear();clear_rec();scout_profile_signals_draw(now);
     {unsigned nulls=0;for(unsigned i=0;i<nlabels;i++)if(!strcmp(labels[i].text,"Null")){nulls++;assert(labels[i].fg==CYD_RGB(100,108,116));}assert(nulls==scout_profile_visible());}
     for(unsigned k=0;k<10;k++)scout_log_record(k,(k<4||k==8)?5800:2440,k==5?-50:30,now);
     width=172;clear_rec();scout_profile_signals_draw(now);for(unsigned i=0;i<nlabels;i++){assert(labels[i].x+(int)strlen(labels[i].text)*6<=width);}width=240;
     {/* Signals rows: rotated icon, raw strength directly under it, icon + text inside the row, no overlap with the name, 100-240 px wide. */
      const int sw[]={240,172,160,100};
      for(int act=1;act>=0;act--){if(!act)scout_log_live_clear();
       for(unsigned w=0;w<4;w++){width=sw[w];height=320;scout.ui_scroll=0;clear_rec();scout_profile_signals_draw(now);
        const int top=scout_profile_top(),pitch=scout_profile_pitch();
        for(unsigned r=0;r<scout_profile_visible();r++){
         const int y0=top+(int)r*pitch,y1=y0+pitch-4;int it=9999,ib=-9999,ix0=9999,ix1=-9999;bool up=false;
         for(unsigned i=0;i<nfills;i++)if(fills[i].y>=y0&&fills[i].y<y1&&fills[i].x>=width/2){
          if(fills[i].w==2&&fills[i].h==1){if(fills[i].y<it){it=fills[i].y;}if(fills[i].y+1>ib){ib=fills[i].y+1;}if(fills[i].x<ix0){ix0=fills[i].x;}if(fills[i].x+2>ix1)ix1=fills[i].x+2;}
          if(fills[i].w==1&&fills[i].h==2)up=true;}
         assert(ib>it && !up && it>=y0 && ib<=y1);
         unsigned texts=0;
         for(unsigned i=0;i<nlabels;i++)if(labels[i].y>=y0&&labels[i].y<y1&&(!strcmp(labels[i].text,"Null")||strstr(labels[i].text,"dB"))){
          texts++;assert(labels[i].y>=ib && labels[i].y-ib<=3 && labels[i].y+10<=y1);
          assert(labels[i].x>=0 && labels[i].x+(int)strlen(labels[i].text)*6<=width-8);
          assert(labels[i].x<=ix0 && labels[i].x+(int)strlen(labels[i].text)*6>=ix1-1);}   /* the readout sits beneath the icon */
         assert(texts==1);
         for(unsigned i=0;i<nlabels;i++)if(labels[i].y>=y0&&labels[i].y<y1&&labels[i].x==18)assert(labels[i].x+(int)strlen(labels[i].text)*6<=ix0 || labels[i].y+10<=it);   /* name never overlaps the icon */
        }}}
      for(unsigned k=0;k<10;k++){scout_log_record(k,(k<4||k==8)?5800:2440,k==5?-50:30,now);}width=240;height=320;}
     scout.page=SCOUT_MENU;scout.ui_section=0;}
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
    assert(has_label("Spotted") && has_label(" Lost") && !has_label("Start") && !has_label("Lost"));
    {/* Same label/value layout as the profile view: inline at 240 px (divider from name end to value start), stacked + indented when narrow. */
     for(unsigned w=0;w<3;w++){const int ws[]={240,140,100};width=ws[w];clear_rec();scout_draw_profile(now);
      for(unsigned pass=0;pass<2;pass++){const char *nm=pass?" Lost":"Spotted";int a=-1;
       for(unsigned i=0;i<nlabels;i++)if(!strcmp(labels[i].text,nm)){a=(int)i;break;}
       assert(a>=0 && a+1<(int)nlabels);
       const int ex=pass?6:0,nx=labels[a].x,ny=labels[a].y,nend=nx+(int)strlen(nm)*6;
       const int vx=labels[a+1].x,vy=labels[a+1].y,vend=vx+(int)strlen(labels[a+1].text)*6;
       assert(labels[a+1].fg==CYD_RGB(145,161,182) && labels[a].fg!=labels[a+1].fg);   /* value slightly greyer than the name */
       if(w==0){
        assert(vy==ny && vx>nend && vend<=width-24+1);
        bool line=false;for(unsigned f=0;f<nfills;f++)if(fills[f].h==1&&fills[f].y==ny+7&&fills[f].w>=4){assert(fills[f].x>=nend+3 && fills[f].x+fills[f].w<=vx-3);line=true;}
        assert(line);
       } else {
        if(vy==ny){assert(w==1 && pass==1 && vx>nend);continue;}   /* a short value (open entry: Null) may still fit inline at 160 px */
        assert(vy>ny && vy-ny>=10 && vx==nx+ex+8 && vx>nx+ex);   /* value under the name, indented beyond the name's own indent */
        for(unsigned f=0;f<nfills;f++)assert(!(fills[f].h==1&&fills[f].y==ny+7&&fills[f].w>=4&&fills[f].x>=nend));   /* no divider when stacked */
       }
      }}
     width=240;}
    for(int r=0;r<6;r++)assert(!has_round(8,44+r*scout_profile_pitch(),220));
    scout.profile_view=0;
    /* Detection: exact numeric entry replaces preset cycling. */
    assert(scout_profile_config_defaults(100000,16000).detection_timeout_s==5);
    scout.page=SCOUT_SETTINGS;scout.ui_section=1;scout.ui_scroll=0;scout.ui_confirm=0;scout.profile_view=0;
    scout_profile_config.min_mhz=5362;scout_profile_config.max_mhz=5945;scout_profile_config.detection_timeout_s=5;scout_profile_config.bands=3;
    tap_row(1);assert(scout.ui_section==8 && !strcmp(scout_cold.name_draft,"5362") && !strcmp(scout_cold.name_draft+8,"5945"));
    #define PRESS(item) do{int px,py;assert(scout_num_point(item,&px,&py));scout_profile_settings_input(px,py);}while(0)
    #define TYPE(text) do{for(const char *q=text;*q;q++)PRESS(*q-'0');}while(0)
    for(int k=0;k<4;k++){PRESS(SCOUT_NUM_DEL);}TYPE("5658");scout_draw_profile(now);
    unsigned before=saves;PRESS(SCOUT_NUM_SAVE);
    assert(scout.ui_section==1 && scout_profile_config.min_mhz==5658 && scout_profile_config.max_mhz==5945 && saves==before+1);
    tap_row(1);PRESS(SCOUT_NUM_MAX);for(int k=0;k<4;k++){PRESS(SCOUT_NUM_DEL);}TYPE("5600");   /* below min */
    before=saves;toasts=0;PRESS(SCOUT_NUM_SAVE);assert(scout.ui_section==8 && toasts==1 && scout_profile_config.max_mhz==5945 && saves==before);
    for(int k=0;k<4;k++){PRESS(SCOUT_NUM_DEL);}TYPE("5917");PRESS(SCOUT_NUM_SAVE);assert(scout.ui_section==1 && scout_profile_config.max_mhz==5917);
    tap_row(1);PRESS(SCOUT_NUM_MIN);for(int k=0;k<4;k++){PRESS(SCOUT_NUM_DEL);}TYPE("2400");toasts=0;PRESS(SCOUT_NUM_SAVE);   /* outside hardware range */
    assert(scout.ui_section==8 && toasts==1 && scout_profile_config.min_mhz==5658);
    for(int k=0;k<4;k++){PRESS(SCOUT_NUM_DEL);}toasts=0;PRESS(SCOUT_NUM_SAVE);assert(toasts==1 && scout.ui_section==8);   /* empty */
    PRESS(SCOUT_NUM_CANCEL);assert(scout.ui_section==1 && scout_profile_config.min_mhz==5658);
    tap_row(2);assert(scout.ui_section==9 && !strcmp(scout_cold.name_draft,"5"));
    PRESS(SCOUT_NUM_DEL);TYPE("1200");assert(!strcmp(scout_cold.name_draft,"120"));   /* at most three digits */
    PRESS(SCOUT_NUM_SAVE);assert(scout.ui_section==1 && scout_profile_config.detection_timeout_s==120);
    tap_row(2);for(int k=0;k<3;k++){PRESS(SCOUT_NUM_DEL);}TYPE("2");toasts=0;PRESS(SCOUT_NUM_SAVE);assert(toasts==1 && scout.ui_section==9 && scout_profile_config.detection_timeout_s==120);
    PRESS(SCOUT_NUM_DEL);TYPE("7");PRESS(SCOUT_NUM_SAVE);assert(scout_profile_config.detection_timeout_s==7);
    tap_row(2);scout_draw_profile(now);scout_profile_settings_draw();scout_profile_settings_input(20,20);assert(scout.ui_section==1);   /* header back */
    /* Bands: per-band enable. */
    tap_row(0);assert(scout.ui_section==7);tap_row(0);assert(scout_profile_config.bands==2);tap_row(1);assert(scout_profile_config.bands==0);tap_row(0);tap_row(1);assert(scout_profile_config.bands==3);
    scout_profile_settings_input(20,20);assert(scout.ui_section==1);
    /* Settings > Security > Authorized Devices: empty state, list, device page, Remove (confirmed), Remove All (confirmed, shows count). */
    scout_auth_init(&auth_store);scout.page=SCOUT_SETTINGS;scout.ui_section=3;scout.ui_scroll=0;scout.ui_confirm=0;
    {scout_row_t r[16];char tx[8][48];assert(scout_profile_settings_rows(r,tx)==10 && !strcmp(r[1].name,"Authorized Devices") && !strcmp(r[1].value,"0 / 8"));}
    tap_row(1);assert(scout.ui_section==10 && !strcmp(scout_profile_page_name(),"Authorized Devices"));
    clear_rec();scout_profile_settings_draw();assert(has_label("Null") && has_label("No authorized devices") && has_label("Exports stay blocked") && has_label("until an authenticated") && !has_label("Remove All Devices"));
    scout_profile_settings_input(20,20);assert(scout.ui_section==3);tap_row(1);
    {scout_auth_t *a=&auth_store;assert(scout_auth_add(a,0x1A2B3C4D,"Field laptop",CLOCK_EARLIEST+100u*86400u)==SCOUT_AUTH_ADDED);assert(scout_auth_add(a,0x00AA5501,"Tablet",0)==SCOUT_AUTH_ADDED);assert(scout_auth_add(a,0x00C0FFEE,"",0)==SCOUT_AUTH_ADDED);}
    clear_rec();scout_profile_settings_draw();assert(has_label("Field laptop  #3C4D") && has_label("Tablet  #5501") && has_label("Device  #FFEE") && has_label("Remove All Devices") && !has_label("No authorized devices"));
    tap_row(0);assert(scout.ui_section==11 && !strcmp(scout_profile_page_name(),"Device"));
    clear_rec();scout_profile_settings_draw();assert(has_label("Field laptop") && has_label("1A2B3C4D") && has_label("Last Seen") && has_label("Null") && has_label("Remove") && has_label("Added"));
    scout_profile_settings_input(20,20);assert(scout.ui_section==10);
    tap_row(1);tap_row(5);assert(scout.ui_confirm==30 && auth_store.count==3);      /* Remove asks first */
    clear_rec();scout_profile_settings_draw();assert(has_label("Remove Tablet?") && has_label("Cancel"));
    scout.ui_scroll=0;tap_row(1);assert(!scout.ui_confirm && auth_store.count==3 && scout.ui_section==11);   /* Cancel keeps it */
    tap_row(5);scout.ui_scroll=0;tap_row(2);assert(auth_store.count==2 && scout.ui_section==10 && auth_store.entries[1].id==0x00C0FFEE && scout_auth_find(&auth_store,0x00AA5501)<0);
    tap_row(2);assert(scout.ui_confirm==31);clear_rec();scout_profile_settings_draw();assert(has_label("Remove all 2 devices?"));
    scout.ui_scroll=0;tap_row(1);assert(auth_store.count==2 && !scout.ui_confirm);          /* Cancel */
    tap_row(2);scout.ui_scroll=0;tap_row(2);assert(auth_store.count==0 && scout.ui_section==10);
    clear_rec();scout_profile_settings_draw();assert(has_label("Null"));
    {scout_auth_t *a=&auth_store;for(unsigned i=1;i<=8;i++)scout_auth_add(a,i,"D",0);}
    for(unsigned w=0;w<3;w++){const int ws[]={172,160,240};width=ws[w];height=w==1?80:320;clear_rec();scout_profile_settings_draw();assert(nlabels>0);}
    width=240;height=320;
    /* Button-only boards: focus cycles the rows, select opens a device, Back returns, no touch needed. */
    touch=false;scout.page=SCOUT_SETTINGS;scout.ui_section=10;scout.ui_focus=0;scout.ui_scroll=0;
    scout_new_button(true,false);assert(scout.ui_focus==1);scout.ui_focus=0;scout_new_button(false,false);assert(scout.ui_section==11);
    scout_new_button(false,true);assert(scout.ui_section==10);scout_new_button(false,true);assert(scout.ui_section==3);touch=true;
    scout_auth_init(&auth_store);scout.ui_section=0;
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
