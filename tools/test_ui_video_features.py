"""Host C tests of the UI feature batch, against the real firmware headers and the counted display stubs of
test_profile_ui_runtime.py: analog channel label, header centre signals, Home alert marker, Live Video button,
video background (body only), text plaques, the Time list, capability gating.

Run: python tools/test_ui_video_features.py [--compile-only]"""
from pathlib import Path
import os, shutil, subprocess, tempfile, sys

R = Path(__file__).resolve().parents[1]
F = R / 'firmware-src/main/families/c5_c6_c61'
base = (R / 'tools/test_profile_ui_runtime.py').read_text()
ns = {'__file__': str(R / 'tools/test_profile_ui_runtime.py')}
exec(compile(base[:base.index('with tempfile.TemporaryDirectory')], 'harness', 'exec'), ns)   # builds ns['source'] only
prefix = ns['source'][:ns['source'].index('int main(void) {')]
ui = (F / 'cyd_ui.h').read_text()
rows_macros = ui[ui.index('#define SCOUT_LOG_LIST_Y 76'):ui.index('#include "scout_signal_log.h"')]

main = r'''
#undef SCOUT_LOG_LIST_ROWS
''' + rows_macros + r'''
#define BODY CYD_RGB(9,13,19)
#define WHITE CYD_RGB(238,243,250)
static unsigned plaque_px;
static void world(void) {
    now=1000000;clear_rec();scout_log=(scout_log_t){.run=1};scout_log_intervals_ready=false;scout_log_live_clear();
    memset(&scout_warning,0,sizeof(scout_warning));
    scout_cold.video_bg_active=false;scout_cold.video_bg_off=0;scout_cold.alert_on=scout_cold.live_shown=false;scout_cold.header_sig=0;
    scout_profile_config.detection_timeout_s=120;
    width=240;height=320;scout.page=SCOUT_MENU;scout.tuner_open=false;scout.video_full=false;scout_full_view=0;scout.ui_focus=0;
    sv_picture=NULL;memset(&sv_v,0,sizeof(sv_v));wallpaper_on=false;touch=true;last_nav=0;
    scout_clock=(wall_clock_t){0};clock_boot(&scout_clock,scout_log.run);clock_set(&scout_clock,CLOCK_EARLIEST+100u*86400u+9*3600u+5*60u,now/1000000);
}
/* A picture that stays "noisy/static": pseudo-random grey, so any text over it would be unreadable without a plaque. */
static void give_picture(int64_t at) {
    unsigned seed=12345;
    for(unsigned i=0;i<sizeof(video_picture);i++){seed=seed*1103515245u+12345u;video_picture[i]=(uint8_t)(seed>>16);}
    sv_picture=video_picture;sv_v.rows=SCOUT_VIDEO_H;sv_v.last_row_us=at;
    for(unsigned i=0;i<sizeof(sv_v.row_seen);i++){sv_v.row_seen[i]=0xFF;}
}
static bool is_dim_video(unsigned x,unsigned y,uint16_t c) {   /* the dimmed picture sample behind screen pixel (x,y) */
    const int top=scout_header_h(),span=height-top;
    int vy=(int)((int32_t)((int)y-top)*SCOUT_VIDEO_H/span);if(vy>=SCOUT_VIDEO_H){vy=SCOUT_VIDEO_H-1;}
    return c==sv_grey565(video_picture[vy*SCOUT_VIDEO_W+(int)((int32_t)x*SCOUT_VIDEO_W/width)]*SCOUT_VBG_DIM/100);
}
static bool in_plaque(int x,int y) {   /* inside the plaque of some drawn label whose background was the body */
    for(unsigned i=0;i<nlabels;i++){int px,py,pw,ph;
        if(labels[i].bg==SCOUT_PLAQUE_COLOUR && scout_plaque_rect(labels[i].x,labels[i].y,labels[i].text,labels[i].font,&px,&py,&pw,&ph) &&
           x>=px && x<px+pw && y>=py && y<py+ph)return true;}
    return false;
}
static uint16_t snap[320*320];
static void draw_home_body(void){clear_rec();scout_draw_home(now);}
static void draw_home(void){clear_rec();scout_title_painted=true;scout_draw_home(now);scout_title_painted=true;scout_profile_banner(now);}
static void draw_profile(void){clear_rec();scout_title_painted=true;scout_draw_profile(now);scout_profile_banner(now);}
static void draw_signals(void){clear_rec();scout_title_painted=true;scout_profile_signals_draw(now);scout_profile_banner(now);}
/* Video background contract for one page: header rows and every widget pixel are identical with and without the
 * video; only plain body pixels change, to the dimmed picture or to a plaque behind text. */
static void check_page(void (*draw)(void)) {
    const int hh=scout_header_h();
    scout_cold.video_bg_active=false;draw();memcpy(snap,px_map,sizeof(snap));
    const unsigned plain_labels=nlabels;(void)plain_labels;
    for(unsigned i=0;i<nrounds;i++){assert(rounds[i].c!=SCOUT_PLAQUE_COLOUR);}                  /* no plaque when off */
    for(unsigned i=0;i<nfills;i++){assert(fills[i].c!=SCOUT_PLAQUE_COLOUR);}
    for(unsigned i=0;i<nlabels;i++){assert(labels[i].bg!=SCOUT_PLAQUE_COLOUR);}
    give_picture(now);
    assert(scout_vbg_update(now) && scout_cold.video_bg_active);
    draw();
    unsigned changed=0,video=0,plaque=0;
    for(int y=0;y<height;y++)for(int x=0;x<width;x++) {
        const uint16_t a=snap[y*320+x],b=px_map[y*320+x];
        if(y<hh){assert(a==b);continue;}                                   /* the shared header is untouched */
        if(a!=BODY){assert(a==b);continue;}                                 /* buttons, rows, icons, text: untouched */
        if(a!=b){changed++;if(b==SCOUT_PLAQUE_COLOUR){plaque++;assert(in_plaque(x,y));}else{video++;assert(is_dim_video((unsigned)x,(unsigned)y,b));}}
    }
    assert(changed>200 && video>200);plaque_px+=plaque;
    for(unsigned i=0;i<nrounds;i++){if(rounds[i].c==SCOUT_PLAQUE_COLOUR){assert(rounds[i].x>=0 && rounds[i].y>=hh && rounds[i].x+rounds[i].w<=width && rounds[i].y+rounds[i].h<=height);}}
    for(unsigned i=0;i<nfills;i++){if(fills[i].c==SCOUT_PLAQUE_COLOUR){assert(fills[i].x>=0 && fills[i].y>=hh && fills[i].x+fills[i].w<=width && fills[i].y+fills[i].h<=height);}}
    scout_cold.video_bg_active=false;sv_picture=NULL;
}
static int icon_x(void){for(unsigned i=0;i<nrounds;i++){if(rounds[i].w==5 && rounds[i].h==5 && rounds[i].c==WHITE){return rounds[i].x+2;}}return -1;}
static unsigned header_labels(int *xs,const char **texts,uint16_t *fgs) {   /* centre labels of the header: not the date/time, not the battery */
    unsigned n=0;
    for(unsigned i=0;i<nlabels;i++){
        if(labels[i].y!=2 || labels[i].font!=CYD_FONT_SMALL || labels[i].x==8)continue;
        const size_t len=strlen(labels[i].text);
        if(!strcmp(labels[i].text,"USB") || labels[i].text[len-1]=='%')continue;
        xs[n]=labels[i].x;texts[n]=labels[i].text;fgs[n]=(uint16_t)labels[i].fg;n++;
    }
    return n;
}
static int excl_colour(int ex_w) {   /* the exclamation dot: ex_w x ex_w square right of the icon; -1 when none */
    for(unsigned i=0;i<nfills;i++){if(fills[i].w==ex_w && fills[i].h==ex_w && fills[i].x>width/2-30 && fills[i].c!=WHITE && fills[i].y>100)return fills[i].c;}
    return -1;
}
int main(void) {
    /* ---- 1. Home analog label: channel to the right, ladder on the name only, channel kept on every rung ---- */
    {
        char out[32];
        assert(!strcmp(scout_channel_name(5769),"R4") && !strcmp(scout_channel_name(5765),"A6") && !scout_channel_name(5800+1));
        assert(!strcmp(scout_type_label_ch(out,SCOUT_LOG_ANALOG,5769,500),"Analog video: R4"));
        assert(!strcmp(scout_type_label_ch(out,SCOUT_LOG_ANALOG,5765,500),"Analog video: A6"));
        assert(!strcmp(scout_type_label_ch(out,SCOUT_LOG_ANALOG,5769,70),"Ana Vid: R4"));
        assert(!strcmp(scout_type_label_ch(out,SCOUT_LOG_ANALOG,5769,42),"AV: R4"));
        for(int px=500;px>=36;px--){   /* the channel never disappears while the shortest form fits; widths never grow past the budget */
            scout_type_label_ch(out,SCOUT_LOG_ANALOG,5769,px);
            assert(strlen(out)>=4 && !strcmp(out+strlen(out)-4,": R4") && (int)strlen(out)*6<=px);
        }
        assert(strcmp(scout_type_label_ch(out,SCOUT_LOG_ANALOG,5769,20),"AV: R4"));          /* too narrow: plain ladder, never overlapping */
        assert(!strcmp(scout_type_label_ch(out,SCOUT_LOG_DIGITAL,5800,500),"Digital signal"));   /* other types carry no channel */
        assert(!strcmp(scout_type_label_ch(out,SCOUT_LOG_ANALOG,5801,500),"Analog video"));      /* a frequency with no channel name */
        world();scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);draw_home_body();
        assert(has_label("Ana Vid: R4") && !has_label("Analog video"));
        world();scout_log_record(SCOUT_LOG_ANALOG,5765,30,now);width=320;height=240;draw_home_body();
        assert(has_label("Analog video: A6"));   /* wide screen: the full name fits beside the icon */
    }
    /* ---- 2. Header centre: top two types, strongest first, no overlap at 100/160/240 ---- */
    {
        const int widths[]={100,160,240};
        for(unsigned w=0;w<3;w++) for(int batt=0;batt<2;batt++) {
            world();width=widths[w];battery_present=batt;battery_percent_value=55;
            int xs[4];const char *tx[4];uint16_t fg[4];
            clear_rec();scout_title_painted=true;scout_profile_banner(now);
            assert(header_labels(xs,tx,fg)==0);                                  /* idle: nothing in the centre */
            scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);scout_log_record(SCOUT_LOG_RID_WIFI,2412,-40,now);scout_log_record(SCOUT_LOG_ELRS,2440,-60,now);
            clear_rec();scout_title_painted=true;scout_profile_banner(now+1);
            const unsigned n=header_labels(xs,tx,fg);
            assert(n<=2);
            int stamp_w=0,batt_left=width-8;
            for(unsigned i=0;i<nlabels;i++){
                if(labels[i].y==2 && labels[i].x==8){stamp_w=(int)strlen(labels[i].text)*6;}
                if((labels[i].y==2 || labels[i].y==1) && (!strcmp(labels[i].text,"USB") || labels[i].text[strlen(labels[i].text)-1]=='%') && labels[i].x<batt_left){batt_left=labels[i].x;}
            }
            if(batt){assert(batt_left<width-8-25);}
            for(unsigned i=0;i<n;i++){
                const int x0=xs[i],x1=xs[i]+(int)strlen(tx[i])*6;
                assert(x0>=8+stamp_w && x1<=batt_left && x0>=0 && x1<=width);   /* between the date/time and the battery */
                for(unsigned j=i+1;j<n;j++){assert(x1<=xs[j] || xs[j]+(int)strlen(tx[j])*6<=x0);}
            }
            if(widths[w]==240) {
                assert(n==2 && type_of(tx[0])==SCOUT_LOG_RID_WIFI && type_of(tx[1])==SCOUT_LOG_ANALOG);   /* strongest first */
                assert(fg[0]==scout_log_kind_accent(SCOUT_LOG_RID_WIFI) && fg[1]==scout_log_kind_accent(SCOUT_LOG_ANALOG) && xs[0]<xs[1]);
                {const int end=xs[1]+(int)strlen(tx[1])*6;assert(abs((xs[0]+end)/2-width/2)<=1 || xs[0]==8+stamp_w+4 || end==batt_left-4);}   /* centred, unless the date/time or battery limit it */
            }
            if(widths[w]==100){assert(n==0);}   /* nothing fits between the date/time and the battery */
            if(widths[w]==160 && !batt){assert(n>=1 && type_of(tx[0])==SCOUT_LOG_RID_WIFI);}   /* the gap holds abbreviated types: the strongest first */
            if(widths[w]==160 && batt){assert(n==0 || type_of(tx[0])==SCOUT_LOG_RID_WIFI);}
            /* A change of the detected types repaints the header even in the same second and on the same page. */
            scout_log_live_clear();clear_rec();scout_profile_banner(now+2);assert(nfills>0 && header_labels(xs,tx,fg)==0);
            clear_rec();scout_profile_banner(now+3);assert(nfills==0);            /* unchanged: no repaint */
        }
        /* The same header on every page. */
        world();battery_present=false;scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);scout_log_record(SCOUT_LOG_DIGITAL,5800,20,now);
        for(unsigned pg=0;pg<14;pg++){int xs[4];const char *tx[4];uint16_t fg[4];scout.page=pg;scout.ui_section=0;clear_rec();scout_title_painted=true;scout_profile_banner(now+10+pg);
            assert(header_labels(xs,tx,fg)==2);}
    }
    /* ---- 3. Alert state on Home: icon shifts left, exclamation flashes through the detected colours at <= 2 Hz ---- */
    {
        world();scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);scout_log_record(SCOUT_LOG_DIGITAL,5800,20,now);
        draw_home();const int idle_x=icon_x();assert(idle_x>0 && excl_colour(7)<0);
        const uint16_t c0=scout_log_kind_accent(SCOUT_LOG_ANALOG),c1=scout_log_kind_accent(SCOUT_LOG_DIGITAL);assert(c0!=c1);
        scout_warning.at=now;
        const int64_t base=(now/SCOUT_UI_FLASH_US)*SCOUT_UI_FLASH_US;
        now=base;draw_home();const int alert_x=icon_x();
        assert(alert_x>0 && alert_x<idle_x && idle_x-alert_x<=14);                      /* shifted left "a bit" */
        const int col_a=excl_colour(7);assert(col_a==c0 || col_a==c1);
        for(int64_t dt=0;dt<SCOUT_UI_FLASH_US;dt+=100000){now=base+dt;draw_home();assert(excl_colour(7)==col_a);}   /* steady inside one step */
        now=base+SCOUT_UI_FLASH_US;draw_home();const int col_b=excl_colour(7);assert((col_b==c0 || col_b==c1) && col_b!=col_a);
        /* The exclamation sits right of the icon's waves and inside the screen. */
        {unsigned right_ok=0;for(unsigned i=0;i<nfills;i++){if(fills[i].w==7 && fills[i].c==col_b && fills[i].x>alert_x+26 && fills[i].x+7<=width){right_ok++;}}assert(right_ok==2);}
        /* Colour changes over 9 s of 10 ms steps: at most 2 per second. */
        {int changes=0,last=-2;for(int64_t t=0;t<9000000;t+=10000){now=base+t;scout_warning.at=now;draw_home();const int c=excl_colour(7);if(last!=-2 && c!=last){changes++;}last=c;}
         assert(changes<=18 && changes>=16);}
        /* Redraw requests: only on alert start/end and at each flash step, never in between. */
        now=base;scout_warning.at=0;scout_ui_tick(now);scout.dirty=false;scout_ui_tick(now);assert(!scout.dirty);
        scout_warning.at=now;scout_ui_tick(now);assert(scout.dirty);scout.dirty=false;
        scout_ui_tick(now+100000);assert(!scout.dirty);scout_ui_tick(now+SCOUT_UI_FLASH_US);assert(scout.dirty);scout.dirty=false;
        scout_ui_tick(now+SCOUT_UI_FLASH_US+100000);assert(!scout.dirty);
        /* The alert ends: recentred at once, no exclamation. */
        now=base+SCOUT_UI_ALERT_US+SCOUT_UI_FLASH_US;scout_ui_tick(now);assert(scout.dirty);draw_home();assert(icon_x()==idle_x && excl_colour(7)<0);
        /* One detected type: a steady colour. */
        world();scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);scout_warning.at=now;
        for(int k=0;k<8;k++){now=base+k*SCOUT_UI_FLASH_US;scout_warning.at=now;draw_home();assert(excl_colour(7)==c0);}
        scout_ui_tick(now);scout.dirty=false;scout_ui_tick(now+SCOUT_UI_FLASH_US);assert(!scout.dirty);   /* no flash redraws with one type */
        now=base;
    }
    /* ---- 4. Live Video button: only while analog is detected; fixed layout; tap and BOOT path; geometry kept ---- */
    {
        const int dims[][2]={{240,320},{172,320},{240,280},{160,320}};
        for(unsigned d=0;d<4;d++) {
            world();width=dims[d][0];height=dims[d][1];
            scout_log_record(SCOUT_LOG_DIGITAL,5800,20,now);
            draw_home_body();const unsigned fills_off=nfills,rounds_off=nrounds;const int icon_off=icon_x();
            assert(!has_label("Live Video") && !has_label("Live") && !scout_live_video_on(now));
            scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);
            draw_home();
            assert(scout_live_video_on(now) && (has_label("Live Video") || has_label("Live")));
            assert(icon_x()==icon_off);                                                    /* the icon does not move */
            const int menu_y=height-32*2-12,lw=SCOUT_LIVE_W(width),lx=(width-lw)/2,ly=menu_y-SCOUT_LIVE_SLOT_H+2;
            assert(has_round(lx,ly,lw) && ly+SCOUT_LIVE_BTN_H<=menu_y-2);                  /* between the icon area and the Signals button */
            assert(has_round(8,menu_y,width-16));                                           /* the Signals button, unchanged */
            for(int k=0;k<11;k++){assert(has_fill(width/2-37+k,menu_y+k,75-2*k,1) || width<240);}   /* the notch */
            /* Tap -> Live Video action; the empty slot of a non-analog Home -> the Spectrum like the area around it. */
            if(width==CYD_W && height==CYD_H) {   /* scout_navigation works in the compile-time panel size */
                assert(scout_navigation(SCOUT_MENU,width/2,ly+9,false)==SCOUT_NAV_LIVE_VIDEO);
                assert(scout_navigation(SCOUT_MENU,width/2,menu_y+5,false)==SCOUT_NAV_SIGNALS);
                assert(scout_navigation(SCOUT_MENU,lx-3,ly+9,false)==SCOUT_NAV_SPECTRUM);
            }
            /* Button-only: BOOT focus visits Signals, Logs, Settings, then Live Video; the long press opens it. */
            touch=false;scout.ui_focus=0;
            scout_new_button(true,false);scout_new_button(true,false);scout_new_button(true,false);assert(scout.ui_focus==3);
            clear_rec();scout_draw_home(now);assert(has_fill(lx,ly+SCOUT_LIVE_BTN_H,lw,2));  /* the focus underline */
            last_nav=0;scout_new_button(false,false);assert(last_nav==SCOUT_NAV_LIVE_VIDEO);
            scout_new_button(true,false);assert(scout.ui_focus==0);
            /* Analog gone: the button, its focus slot and its hit target go with it; the layout does not change. */
            scout.ui_focus=3;for(unsigned q=0;q<scout_log.profile_count;q++){if(scout_log.profiles[q].kind==SCOUT_LOG_ANALOG){scout_log_live[q].active=false;}}touch=true;draw_home_body();assert(!has_label("Live Video") && scout.ui_focus==0 && nrounds==rounds_off && nfills==fills_off);
            scout.ui_focus=2;scout_new_button(true,false);assert(scout.ui_focus==0);
            touch=true;
        }
        /* No room (short screen): no slot, no button, same navigation as before. */
        world();height=150;width=240;scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);draw_home();assert(!scout_live_slot() && !has_label("Live Video"));
        world();width=240;height=172;scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);assert(!scout_live_slot());
    }
    /* ---- 5. Video background: replaces only the body, plain text gets plaques, capability/flags gate it ---- */
    {
        world();
        scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);scout_log_record(SCOUT_LOG_RID_WIFI,2412,-40,now);battery_present=true;
        const int widths[]={240,172,160};
        for(unsigned w=0;w<3;w++){width=widths[w];height=320;check_page(draw_home);}
        width=240;height=320;
        scout_log_record(SCOUT_LOG_ANALOG,5800,10,now);scout.page=SCOUT_SIGNAL_LOG;scout.log_selection=0;scout.profile_kind=SCOUT_LOG_ANALOG;scout.profile_mhz=5800;
        scout.profile_view=0;scout.ui_scroll=0;scout.ui_confirm=0;check_page(draw_profile);
        scout.log_selection=-1;scout.page=SCOUT_SETTINGS;scout.ui_section=4;scout_profile_open_signals();
        scout.page=SCOUT_SETTINGS;scout.ui_section=4;check_page(draw_signals);
        assert(plaque_px>500);
        /* Capability: no decoded picture buffer (boards without PSRAM) -> nothing changes. */
        world();scout_log_record(SCOUT_LOG_ANALOG,5769,30,now);
        assert(!scout_vbg_supported());sv_v.rows=SCOUT_VIDEO_H;sv_v.last_row_us=now;assert(!scout_vbg_ready(now) && !scout_vbg_update(now));
        draw_home();memcpy(snap,px_map,sizeof(snap));{const unsigned f0=nfills;give_picture(now);sv_picture=NULL;draw_home();assert(nfills==f0 && !memcmp(snap,px_map,sizeof(snap)));}
        give_picture(now);assert(scout_vbg_supported() && scout_vbg_ready(now));
        /* Setting Off, stale or partial pictures, scanner pages, wallpaper and full-screen video all keep the plain look. */
        scout_cold.video_bg_off=1;assert(!scout_vbg_ready(now) && !scout_vbg_update(now));scout_cold.video_bg_off=0;
        assert(scout_vbg_ready(now) && scout_vbg_ready(now+SCOUT_VBG_AGE_US-1) && !scout_vbg_ready(now+SCOUT_VBG_AGE_US));
        sv_v.rows=SCOUT_VIDEO_H*9/10;assert(!scout_vbg_ready(now));sv_v.rows=SCOUT_VIDEO_H;
        const unsigned pages[]={SCOUT_SCAN_PAGE,SCOUT_BENCH,SCOUT_SPECTRUM,SCOUT_SIGNAL_CAL};
        for(unsigned i=0;i<4;i++){scout.page=pages[i];scout_cold.video_bg_active=false;assert(!scout_vbg_update(now) && !scout_cold.video_bg_active);}
        scout.page=SCOUT_MENU;wallpaper_on=true;assert(!scout_vbg_update(now));wallpaper_on=false;
        scout.video_full=true;assert(!scout_vbg_update(now));scout.video_full=false;scout.tuner_open=true;assert(!scout_vbg_update(now));scout.tuner_open=false;
        for(unsigned pg=SCOUT_SETTINGS;pg<=SCOUT_CLOCK;pg++){if(pg==SCOUT_BENCH||pg==SCOUT_SPECTRUM||pg==SCOUT_SIGNAL_CAL){continue;}scout.page=pg;scout_cold.video_bg_active=false;assert(scout_vbg_update(now) && scout_cold.video_bg_active);}   /* every menu */
        scout.page=SCOUT_MENU;scout_cold.video_bg_active=false;assert(scout_vbg_update(now) && !scout_vbg_update(now));
        scout_ui_tick(now);scout.dirty=false;sv_picture=NULL;scout_ui_tick(now);assert(scout.dirty && !scout_cold.video_bg_active);   /* leaving video redraws once */
        /* Plaque geometry: padded text rectangle, clipped to the screen and out of the header. */
        {int px,py,pw,ph;width=100;height=320;
         assert(scout_plaque_rect(-4,60,"Hello",CYD_FONT_SMALL,&px,&py,&pw,&ph) && px==0 && py==60-SCOUT_PLAQUE_PAD && pw==-4+30+SCOUT_PLAQUE_PAD && ph==15+2*SCOUT_PLAQUE_PAD);
         assert(scout_plaque_rect(90,60,"Hello",CYD_FONT_SMALL,&px,&py,&pw,&ph) && px+pw==100);
         assert(scout_plaque_rect(10,36,"Head",CYD_FONT_SMALL,&px,&py,&pw,&ph) && py==scout_header_h() && !scout_plaque_rect(10,2,"Head",CYD_FONT_SMALL,&px,&py,&pw,&ph));   /* header text never gets one */
         assert(!scout_plaque_rect(10,60,"",CYD_FONT_SMALL,&px,&py,&pw,&ph));width=240;}
        sv_picture=NULL;
    }
    /* ---- 6. Time list: every interval is reachable by scrolling and hit-tested correctly under scroll ---- */
    {
        world();
        for(unsigned k=0;k<8;k++){scout_log_record(k,k<2?5800+k:2440+k,30,now+k);}
        scout_log_record(SCOUT_LOG_ANALOG,5800,30,now+100);
        const unsigned profiles=scout_log.profile_count;assert(profiles>=6);
        for(unsigned i=0;i<SCOUT_LOG_INTERVAL_CAP;i++){
            scout_log.intervals[i].profile=(uint8_t)(i%profiles);
            scout_log.intervals[i].start=(scout_log_stamp_t){1,1000+i*10};scout_log.intervals[i].end=(scout_log_stamp_t){1,1005+i*10};
        }
        scout_log.mode=SCOUT_LOG_MODE_CHRONO;
        scout_log_row_t list[SCOUT_LOG_INTERVAL_CAP];
        const unsigned count=scout_log_build_rows(list,SCOUT_LOG_INTERVAL_CAP);
        assert(count==SCOUT_LOG_INTERVAL_CAP);                                     /* nothing is condensed: one row per interval */
        for(unsigned i=1;i<count;i++){assert(scout_log_stamp_key(list[i-1].start)>=scout_log_stamp_key(list[i].start));}
        for(unsigned i=0;i<count;i++){assert(list[i].interval!=SCOUT_LOG_NONE);for(unsigned j=i+1;j<count;j++){assert(list[i].interval!=list[j].interval);}}
        const int heights[]={320,280,240,172};
        for(unsigned h=0;h<4;h++){
            const int rows=(int)SCOUT_LOG_LIST_ROWS(heights[h]);assert(rows>=1);
            int first=0,steps=0;
            while(steps++<1000){const int next=scout_log_scroll(first,(int)count,rows,1,1);if(next==first)break;first=next;}
            assert(first==(int)count-rows);                                         /* the last page ends on the last entry */
            assert(scout_log_scroll(first,(int)count,rows,500,1)==first && scout_log_scroll(first,(int)count,rows,500,0)==0);
            for(int scroll=0;scroll<=first;scroll++){
                for(int r=0;r<rows;r++){
                    const int y=76+r*SCOUT_LOG_ROW_H;
                    assert(scout_log_row_at(y+3,76,SCOUT_LOG_ROW_H,rows,scroll,(int)count)==scroll+r);   /* inside the card */
                    assert(scout_log_row_at(y+31,76,SCOUT_LOG_ROW_H,rows,scroll,(int)count)==scroll+r);
                    assert(scout_log_row_at(y+33,76,SCOUT_LOG_ROW_H,rows,scroll,(int)count)==-1);        /* the gap between cards */
                }
                assert(scout_log_row_at(75,76,SCOUT_LOG_ROW_H,rows,scroll,(int)count)==-1);
                assert(scout_log_row_at(76+rows*SCOUT_LOG_ROW_H+2,76,SCOUT_LOG_ROW_H,rows,scroll,(int)count)==-1);
            }
            assert(scout_log_row_at(76+(rows-1)*SCOUT_LOG_ROW_H+4,76,SCOUT_LOG_ROW_H,rows,first,(int)count)==(int)count-1);   /* tap the last entry */
            assert(scout_log_row_at(76+4,76,SCOUT_LOG_ROW_H,rows,0,(int)count)==0);
            assert(scout_log_row_at(76+36*2+4,76,SCOUT_LOG_ROW_H,rows,0,2)==-1);    /* short lists: nothing past the end */
        }
    }
    puts("PASS: analog channel label ladder, header centre signals (100/160/240, battery/USB, order, no overlap), Home alert marker (shift, <=2 Hz colour steps, recentre), Live Video button (visibility, fixed layout, hit/BOOT paths), video background touches only the body on Home/profile/signals pages, plaques only on plain text and inside the screen, capability and page gating, Time list scrolls to the last entry with exact hit-testing");
    return 0;
}
'''
source = prefix + main

with tempfile.TemporaryDirectory(prefix='scout-uivid-') as temp:
    t = Path(temp)
    (t / 'test.c').write_text(source)
    (t / 'cyd_c5.h').write_text('#pragma once\n')
    cc = shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
    if not cc:
        raise SystemExit('Activate a host C compiler')
    exe = t / ('test.exe' if os.name == 'nt' else 'test')
    subprocess.run([cc, '-std=c11', '-UNDEBUG', '-O1', '-Wall', '-Werror=misleading-indentation', '-I' + str(t), '-I' + str(F),
                    str(t / 'test.c'), '-lm', '-o', str(exe)], check=True)
    if '--compile-only' not in sys.argv:
        subprocess.run([str(exe)], check=True)
    else:
        print('PASS: video-feature C harness compiled (execution not attempted)')
