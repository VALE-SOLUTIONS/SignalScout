/* SPDX-License-Identifier: GPL-3.0-or-later
 * Shared firmware UI for home, supported signal types, profiles and storage/security.
 * Uses the existing RF scheduler, display primitives and dedicated scanner pages. */
#pragma once
static uint16_t scout_profile_scheme_bg(void) {return scout_profile_config.colour_scheme==1?CYD_RGB(28,19,9):scout_profile_config.colour_scheme==2?CYD_RGB(21,21,21):CYD_RGB(9,13,19);}
static uint16_t scout_profile_scheme_card(void) {return scout_profile_config.colour_scheme==1?CYD_RGB(62,43,19):scout_profile_config.colour_scheme==2?CYD_RGB(48,48,48):CYD_RGB(26,37,53);}
static int scout_profile_top(void) {return cyd_height()<120?26:44;}
static int scout_profile_pitch(void) {return cyd_width()<300?38:30;}
static unsigned scout_profile_visible(void) {int n=(cyd_height()-scout_profile_top()-32)/scout_profile_pitch();return n>0?(unsigned)n:1;}
static void scout_profile_limits(unsigned count) {
    unsigned visible=scout_profile_visible();
    if(scout.ui_scroll+visible>count) scout.ui_scroll=count>visible?count-visible:0;
    if(scout.ui_focus>=count)scout.ui_focus=count?count-1:0;
}
/* One shared curved Wi-Fi icon. Percent is a receiver display scale, not absolute RF power. */
static void scout_wifi_icon(int x,int y,int radius,unsigned percent,uint16_t fg,uint16_t bg) {
    const uint16_t off=CYD_RGB(69,78,88);
    if(radius<5)radius=5;
    for(int ring=1;ring<=3;ring++) {
        const int r=radius*ring/3;
        const uint16_t c=percent && percent>=(unsigned)((ring-1)*33+1)?fg:off;
        for(int dx=-r;dx<=r;dx++) {
            int yy=(int)sqrtf((float)(r*r-dx*dx));
            if(yy<r/2)continue;
            cyd_fill(x+dx,y-yy,1,2,c);
        }
    }
    scout_round(x-2,y-2,5,5,2,percent?fg:off);
    (void)bg;
}
/* The same icon turned 90 degrees clockwise (waves open to the right); (x,y) is the dot. */
static void scout_wifi_icon_cw(int x,int y,int radius,unsigned percent,uint16_t fg) {
    const uint16_t off=CYD_RGB(69,78,88);
    if(radius<5)radius=5;
    for(int ring=1;ring<=3;ring++) {
        const int r=radius*ring/3;
        const uint16_t c=percent && percent>=(unsigned)((ring-1)*33+1)?fg:off;
        for(int dy=-r;dy<=r;dy++) {
            int xx=(int)sqrtf((float)(r*r-dy*dy));
            if(xx<r/2)continue;
            cyd_fill(x+xx-1,y+dy,2,1,c);
        }
    }
    scout_round(x-2,y-2,5,5,2,percent?fg:off);
}
static const char *scout_profile_page_name(void) {
    if(scout.tuner_open)return "Tune channel";
    if(scout.page==SCOUT_SETTINGS) {
        static const char *const names[]={"Settings","Detection","Storage","Security","Signals","Signal Type Colors","Signal Types","Bands","Freq Range","Timeout Duration","Authorized Devices","Device"};
        return names[scout.ui_section<12?scout.ui_section:0];
    }
    if(scout.page==SCOUT_SIGNAL_LOG && scout.log_selection>=0) return scout.profile_view==1?"Timeline":scout.profile_view==2?"Edit name":"Signal Profile";
    static const char *const names[]={SCOUT_VERSION_LABEL,"Video Scan","Settings","Composite","Spectrum","Control Links","Remote ID","Logs","Signal Calibration","Alerts","Display","Signal Settings","Battery","Clock"};
    return scout.page<sizeof(names)/sizeof(names[0])?names[scout.page]:"SignalScout";
}
/* One raw-strength format shared by the profile view, the home readout and the Signals list. */
static void scout_profile_strength_text(char *out,size_t n,unsigned kind,int32_t strength) {
    if(strength==SCOUT_LOG_NO_LEVEL)snprintf(out,n,"Null");
    else snprintf(out,n,"%+ld %s",(long)strength,scout_log_strength_unit(kind));
}
/* Type label ladder, built on the stack from scout_log_names: the full name; each word cut to 3 letters
 * ("Analog video" -> "Ana Vid"); the first letter of each word ("AV"). The longest rung that fits max_px wins;
 * words split at space, '/' and '-'. All ten initials/3-letter forms are unique (checked by test and docs). */
/* One rung of the ladder: 1 = the full name, 2 = each word cut to 3 letters, 3 = the first letter of each word. */
static const char *scout_type_rung(char out[24],unsigned kind,int rung) {
    const char *name=scout_log_names[kind];
    if(rung<=1){snprintf(out,24,"%s",name);return out;}
    size_t n=0;const char *p=name;
    while(*p && n<16) {
        while(*p==' ' || *p=='/' || *p=='-')p++;
        if(!*p)break;
        const char *e=p;while(*e && *e!=' ' && *e!='/' && *e!='-')e++;
        if(rung==2 && n)out[n++]=' ';
        for(const char *c=p;c<e && (rung==2?c-p<3:c==p);c++)out[n++]=(c==p && *c>='a' && *c<='z')?(char)(*c-32):*c;
        p=e;
    }
    out[n]=0;
    return out;
}
static const char *scout_type_label(char out[24],unsigned kind,int max_px) {
    for(int rung=1;rung<=3;rung++) {
        scout_type_rung(out,kind,rung);
        if(rung==3 || cyd_label_width(out,CYD_FONT_SMALL)<=max_px)return out;
    }
    return out;
}
/* The band/channel name of a frequency on the analog scan page's channel table (R4, A6, ...); NULL when it has none. */
static const char *scout_channel_name(unsigned mhz) {
    for(unsigned i=0;i<SCOUT_COUNT;i++) {
        if(scout_channels[i].mhz==mhz){return scout_channels[i].name;}
    }
    return NULL;
}
/* Home label of a type: analog video carries its channel to the right ("Analog video: R4"). The ladder is applied to
 * the name part only, so the channel stays visible on every rung ("AV: R4"). */
static const char *scout_type_label_ch(char out[32],unsigned kind,unsigned mhz,int max_px) {
    char name[24],suffix[8];
    const char *ch=kind==SCOUT_LOG_ANALOG?scout_channel_name(mhz):NULL;
    if(!ch) {snprintf(out,32,"%s",scout_type_label(name,kind,max_px));return out;}
    snprintf(suffix,sizeof(suffix),": %.5s",ch);
    scout_type_label(name,kind,max_px-cyd_label_width(suffix,CYD_FONT_SMALL));
    snprintf(out,32,"%s%s",name,suffix);
    /* Not even "AV: R4" fits (a very narrow column): the plain ladder label rather than text over the icon. */
    if(cyd_label_width(out,CYD_FONT_SMALL)>max_px){snprintf(out,32,"%s",scout_type_label(name,kind,max_px));}
    return out;
}
/* Back arrow: a shaft and chevron head, 12 px wide and 13 tall, centred on cy. */
static void scout_back_arrow(int x,int cy,uint16_t fg) {
    cyd_fill(x,cy,12,2,fg);
    for(int d=-5;d<=5;d++)cyd_fill(x+(d<0?-d:d),cy+d,2,1,fg);
}
/* Battery: outline + fill level + percent, with a bolt while charging. Boards without a fuel gauge
 * (scout_battery() false, e.g. NM-CYD-C5) show a small "USB" text instead. Returns the icon's left edge. */
static int scout_battery_icon(int right,int y,int percent,bool charging,uint16_t fg,uint16_t bg) {
    const int w=22,h=10,x=right-w-3;
    if(percent<0)percent=0;
    if(percent>100)percent=100;
    const uint16_t level=percent<=15?CYD_RGB(235,72,60):percent<=30?CYD_RGB(255,176,32):CYD_RGB(64,218,120);
    cyd_fill(x,y,w,h,fg);cyd_fill(x+1,y+1,w-2,h-2,bg);cyd_fill(x+w,y+3,2,h-6,fg);
    const int inner=(w-4)*percent/100;
    if(inner>0)cyd_fill(x+2,y+2,inner,h-4,level);
    if(charging) {
        const int cx=x+w/2-1;
        cyd_fill(cx+1,y+1,2,3,fg);cyd_fill(cx-1,y+4,5,1,fg);cyd_fill(cx,y+5,2,4,fg);
    }
    char text[8];snprintf(text,sizeof(text),"%d%%",percent);
    const int tx=x-4-cyd_label_width(text,CYD_FONT_SMALL);
    cyd_label(tx,y-1,text,fg,bg,CYD_FONT_SMALL);
    return tx;
}
/* The shared header: date and time, battery, and under them the page/menu title (the version on the
 * main menu). Every other page shows a back arrow with the title in the small font; pages draw no title bar or
 * Back button of their own. The arrow's hit area is the top-left corner (x<66, y<34), handled by each page. */
/* Header centre: the two strongest current signal types, strongest first. */
static unsigned scout_header_types(int64_t now,unsigned kinds[2]) {
    scout_type_reading_t t[10];scout_log_type_readings(now,t);
    unsigned n=0;
    for(unsigned i=0;i<10 && n<2;i++) {
        if(t[i].active){kinds[n++]=t[i].kind;}
    }
    return n;
}
/* Small coloured ladder text centred on the screen, kept inside [left+4, right-4] (the gap between the date/time and the
 * battery). Both types at the longest rung that fits, else the strongest alone, else nothing. */
static void scout_header_centre(int64_t now,int left,int right,int y,uint16_t bg) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    (void)now;(void)left;(void)right;(void)y;(void)bg;
    return;   /* signal names belong to the warning plate and the Home list */
#endif
    unsigned kinds[2];
    const unsigned n=scout_header_types(now,kinds);
    const int gap=6,avail=right-left-8;
    char a[24],b[24];
    for(unsigned use=n;use>=1;use--) {
        for(int rung=1;rung<=3;rung++) {
            scout_type_rung(a,kinds[0],rung);
            const int wa=cyd_label_width(a,CYD_FONT_SMALL);
            int total=wa;
            if(use==2){scout_type_rung(b,kinds[1],rung);total+=gap+cyd_label_width(b,CYD_FONT_SMALL);}
            if(total>avail){continue;}
            int x=cyd_width()/2-total/2;
            if(x+total>right-4){x=right-4-total;}
            if(x<left+4){x=left+4;}
            cyd_label(x,y,a,scout_log_kind_accent(kinds[0]),bg,CYD_FONT_SMALL);
            if(use==2){cyd_label(x+wa+gap,y,b,scout_log_kind_accent(kinds[1]),bg,CYD_FONT_SMALL);}
            return;
        }
    }
}
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* What the Home cycle is receiving right now. */
static void scout_scan_readout(char *out,size_t n) {
    const unsigned span=(SCOUT_BAND_HIGH-SCOUT_BAND_LOW+SCOUT_SWEEP_KEEP-1)/SCOUT_SWEEP_KEEP;
    switch(scout.all.phase) {
    case SCOUT_ALL_ANALOG: snprintf(out,n,"Scan: Analog %u MHz",(unsigned)scout_channels[scout.channel].mhz%10000u);break;
    case SCOUT_ALL_DIGITAL: snprintf(out,n,"Scan: Digital %u MHz",(SCOUT_BAND_LOW+SCOUT_SWEEP_KEEP/2+(scout.spectrum_step%span)*SCOUT_SWEEP_KEEP)%10000u);break;
    case SCOUT_ALL_CONTROL: snprintf(out,n,"Scan: Control 2.4 GHz");break;
    case SCOUT_ALL_RID: snprintf(out,n,"Listen: Remote ID");break;
    default: snprintf(out,n,"Radio resting");break;
    }
}
#endif
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
static bool scout_header_in_frame;   /* the header is being drawn into a page's own frame */
static void scout_header_overlay(void) {
    scout_header_in_frame=true;scout_title_painted=true;
    scout_profile_banner(esp_timer_get_time());
    scout_header_in_frame=false;
    scout_nerv_paint(esp_timer_get_time());   /* the warning plate stays on top of every frame */
}
#endif
static void scout_profile_banner(int64_t now) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    cyd_frame_overlay(scout_header_overlay);
#endif
    static int64_t second=-1; static unsigned old_page=UINT32_MAX, old_section=UINT32_MAX;
    if(scout_dark || scout_full_view || scout.video_full)return;
    unsigned sig_kinds[2];const unsigned sig_n=scout_header_types(now,sig_kinds);
    const uint16_t sig=(uint16_t)((sig_n>0?sig_kinds[0]+1:0)|((sig_n>1?sig_kinds[1]+1:0)<<5));
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    static char painted[32];
    char readout[32]="";
    const bool main_screen=scout.page==SCOUT_MENU || (scout.page==SCOUT_SCAN_PAGE && !scout.manual);
    if(scout.page==SCOUT_MENU)scout_scan_readout(readout,sizeof(readout));
    else if(main_screen)snprintf(readout,sizeof(readout),"%s: %u MHz",scout.scan.mode==FPV_LOCK?"Video":"Scan",
                                 (unsigned)scout_current_channel().mhz%10000u);
    if(strcmp(readout,painted)){strcpy(painted,readout);scout_title_painted=true;}
#endif
    if(!scout_title_painted && second==now/1000000 && old_page==scout.page && old_section==scout.ui_section && sig==scout_cold.header_sig)return;
    second=now/1000000;old_page=scout.page;old_section=scout.ui_section;scout_title_painted=false;scout_cold.header_sig=sig;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    const uint16_t bg=CYD_RGB(211,139,53),fg=CYD_RGB(8,11,9);   /* Apostle header */
    const uint16_t chip=CYD_RGB(16,26,18),title_bg=chip,title_fg=CYD_RGB(255,184,46);
#else
    const uint16_t bg=CYD_RGB(40,42,46),fg=CYD_RGB(238,243,250);
    const uint16_t chip=bg,title_bg=bg,title_fg=fg;
#endif
    const int width=cyd_width(),h=scout_profile_top()-4;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    const bool own_frame=!scout_header_in_frame && cyd_frame_begin();
#endif
    cyd_fill(0,0,width,h,bg);
    char stamp[32]="Clock not set";
    if(scout_clock_now(now)) {
        const clock_date_t d=clock_date(clock_local(&scout_clock,scout_clock_now(now)));
        snprintf(stamp,sizeof(stamp),"%02u-%02u %02u:%02u",(unsigned)d.month%100,(unsigned)d.day%100,(unsigned)d.hour%100,(unsigned)d.minute%100);
    }
    int percent=0;bool charging=false;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    const int side=26,top_y=6;   /* clear of the 43 px panel corners */
#else
    const int side=8,top_y=2;
#endif
    cyd_label(side,top_y,stamp,fg,bg,CYD_FONT_SMALL);
    int centre_right=width-side-cyd_label_width("USB",CYD_FONT_SMALL);
    if(scout_battery(&percent,&charging))centre_right=scout_battery_icon(width-side,top_y,percent,charging,fg,bg);
    else cyd_label(centre_right,top_y,"USB",fg,bg,CYD_FONT_SMALL);
    scout_header_centre(now,side+cyd_label_width(stamp,CYD_FONT_SMALL),centre_right,top_y,chip);
    if(title_bg!=bg)cyd_fill(0,h<30?11:20,width,h-(h<30?11:20),title_bg);
    const char *name=scout_profile_page_name();
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if(main_screen && !scout.tuner_open)cyd_label((width-cyd_label_width(readout,CYD_FONT_UI))/2,21,readout,title_fg,title_bg,CYD_FONT_UI);
#else
    if(scout.page==SCOUT_MENU && !scout.tuner_open)cyd_label(8,h<30?14:22,name,title_fg,title_bg,scout_fit_font(name,width-16));
#endif
    else {   /* every other page: a visible back arrow, then the title in the small font */
        const int ty=h<30?12:22;
        scout_back_arrow(10,ty+5,title_fg);
        cyd_label(30,ty,name,title_fg,title_bg,CYD_FONT_SMALL);
    }
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    if(own_frame) {
        cyd_frame_overlay(NULL);
        cyd_frame_end(h,cyd_height());
        cyd_frame_overlay(scout_header_overlay);
    }
#endif
}
static void scout_profile_footer(void) {
    const uint16_t bg=scout_profile_scheme_card(),fg=CYD_RGB(238,243,250);
    const int y=cyd_height()-28;
    scout_round(8,y,cyd_width()/2-12,24,5,bg);scout_center(8,y+3,cyd_width()/2-12,"Previous",fg,bg);
    scout_round(cyd_width()/2+4,y,cyd_width()/2-12,24,5,bg);scout_center(cyd_width()/2+4,y+3,cyd_width()/2-12,"Next",fg,bg);
}
static bool scout_profile_paging(int x,int y,unsigned count) {
    if(y<cyd_height()-30)return false;
    const unsigned visible=scout_profile_visible();
    if(x<cyd_width()/2)scout.ui_scroll=scout.ui_scroll>visible?scout.ui_scroll-visible:0;
    else if(scout.ui_scroll+visible<count)scout.ui_scroll+=visible;
    scout.dirty=true;return true;
}
static void scout_profile_rows(const scout_row_t *rows,unsigned count) {
    scout.ui_count=count;scout_title_painted=true;
    const uint16_t bg=scout_profile_scheme_bg(),button=scout_profile_scheme_card(),fg=CYD_RGB(238,243,250),dim=CYD_RGB(145,161,182);
    scout_profile_limits(count);
    scout_body_fill(scout_profile_top(),cyd_height(),bg);
    const int pitch=scout_profile_pitch(),top=scout_profile_top();
    for(unsigned r=0;r<scout_profile_visible() && scout.ui_scroll+r<count;r++) {
        const unsigned i=scout.ui_scroll+r; const int y=top+r*pitch;
        const bool plain=rows[i].plain,focused=!SCOUT_TOUCH && scout.ui_focus==i;
        /* Plain rows are text on the page background; only actionable rows are buttons. */
        const uint16_t card=plain?bg:focused?CYD_RGB(17,58,53):button;
        if(!plain)scout_round(8,y,cyd_width()-20,pitch-4,5,card);
        else if(focused)cyd_fill(14,y+pitch-6,cyd_width()-32,2,CYD_RGB(64,218,190));
        const char *value=rows[i].value;
        if(!value) {
            if(plain && rows[i].name[0]=='-'){cyd_fill(16,y+(pitch-4)/2,cyd_width()-40,1,dim);continue;}
            uint16_t label_fg=fg;
            for(unsigned k=0;k<10;k++)if(!strcmp(rows[i].name,scout_log_names[k]))label_fg=scout_log_kind_accent(k);
            cyd_label(16,y+7,rows[i].name,label_fg,card,scout_fit_font(rows[i].name,cyd_width()-40));continue;
        }
        const int lw=cyd_label_width(rows[i].name,CYD_FONT_SMALL),vw=cyd_label_width(value,CYD_FONT_SMALL);
        uint16_t label_fg=fg;
        for(unsigned k=0;k<10;k++)if(!strcmp(rows[i].name,scout_log_names[k])) {
            label_fg=scout_log_kind_accent(k);
            cyd_fill(8,y+3,4,pitch-10,label_fg);
        }
        cyd_label(16,y+3,rows[i].name,label_fg,card,CYD_FONT_SMALL);
        /* Stacked fallback: value on its own line under the name, indented 8 px beyond the name's own indent (a Lost row's leading space). */
        int ind=0;for(const char *q=rows[i].name;*q==' ';q++)ind+=cyd_label_width(" ",CYD_FONT_SMALL);
        if(lw+vw+60>cyd_width())cyd_label(16+ind+8,y+18,value,rows[i].on?CYD_RGB(64,218,190):dim,card,CYD_FONT_SMALL);
        else {
            /* Divider: from just after the label to just before the value, across the free space. */
            const int gap=5,vx=cyd_width()-24-vw,line_x=16+lw+gap,line_end=vx-gap;
            if(line_end-line_x>=4)cyd_fill(line_x,y+10,line_end-line_x,1,dim);
            cyd_label(vx,y+3,value,rows[i].on?CYD_RGB(64,218,190):dim,card,CYD_FONT_SMALL);
        }
    }
    scout_draw_scrollbar(cyd_width()-6,top,cyd_height()-top-34,scout.ui_scroll,scout_profile_visible(),count);
    scout_profile_footer();scout.dirty=false;
}
static int scout_profile_hit(int x,int y,unsigned count) {
    if(x<8 || x>=cyd_width()-8 || y<scout_profile_top() || y>=cyd_height()-32)return -1;
    const unsigned row=scout.ui_scroll+(y-scout_profile_top())/scout_profile_pitch();
    return row<count?(int)row:-1;
}
/* Home slot for the Live Video button (0 = this screen has no room for it). Reserved whether or not the button is shown. */
static int scout_live_slot(void) {
    const int height=cyd_height(),button_h=height<150?16:32,menu_y=height-button_h*2-12;
    return SCOUT_LIVE_ROOM(button_h,menu_y)?SCOUT_LIVE_SLOT_H:0;
}
/* Live Video is offered only while analog video is currently detected. */
static bool scout_live_video_on(int64_t now) {
    if(!scout_live_slot())return false;
    scout_type_reading_t t[10];scout_log_type_readings(now,t);
    for(unsigned i=0;i<10;i++) {
        if(t[i].active && t[i].kind==SCOUT_LOG_ANALOG){return true;}
    }
    return false;
}
/* An alert is "active" for SCOUT_UI_ALERT_US after its last hit (a continuing detection keeps refreshing it). */
static bool scout_ui_alert_active(int64_t now) {
    return scout_warning.at && now>=scout_warning.at && now-scout_warning.at<SCOUT_UI_ALERT_US;
}
/* The exclamation point's colour: it steps through the colours of the detected types, SCOUT_UI_FLASH_US each (at most
 * 2 colour changes a second); one type (or none: amber) stays steady. act[] lists the active kinds, strongest first. */
static uint16_t scout_alert_colour(const unsigned *act,unsigned n,int64_t now) {
    if(!n)return CYD_RGB(255,176,32);
    return scout_log_kind_accent(act[(unsigned)((now/SCOUT_UI_FLASH_US)%n)]);
}
/* Called every UI step before the page draws: recomputes the video background flag and the Home alert / Live Video /
 * flash state, and asks for a redraw only when one of them changed (the flash at most every SCOUT_UI_FLASH_US). */
static void scout_ui_tick(int64_t now) {
    bool redraw=scout_vbg_update(now);
    if(scout.page==SCOUT_MENU && !scout.tuner_open) {
        const bool alert=scout_ui_alert_active(now),live=scout_live_video_on(now);
        scout_type_reading_t t[10];scout_log_type_readings(now,t);
        unsigned n=0;for(unsigned i=0;i<10;i++){if(t[i].active){n++;}}
        const uint8_t step=(uint8_t)(now/SCOUT_UI_FLASH_US);
        if(alert!=scout_cold.alert_on || live!=scout_cold.live_shown || (alert && n>=2 && step!=scout_cold.flash_step)){redraw=true;}
        scout_cold.alert_on=alert;scout_cold.live_shown=live;scout_cold.flash_step=step;
    }
    if(redraw){scout.dirty=true;}
}
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
/* Five signal bars for the strongest thing being received; tap them for the numbers. */
static void scout_watch_signal_bars(int64_t now, uint16_t bg) {
    scout_type_reading_t t[10];scout_log_type_readings(now,t);
    const int bars=t[0].active?(t[0].percent+19)/20<1?1:(t[0].percent+19)/20:0;
    const int x=cyd_width()/2-21,base=SCOUT_WATCH_BARS_Y+16;
    cyd_fill(cyd_width()/2-40,SCOUT_WATCH_BARS_Y,80,17,bg);
    for(int i=0;i<5;i++)cyd_fill(x+i*9,base-(4+i*3),6,4+i*3,i<bars?CYD_RGB(255,184,46):CYD_RGB(60,52,32));
}
static void scout_watch_signal_detail(void) {
    const int64_t now=esp_timer_get_time();
    char text[40]="No signal";
    if(scout.page==SCOUT_SCAN_PAGE && scout.scan.mode==FPV_LOCK) {
        char rssi[12],lq[8];scout_signal_labels(now,rssi,lq);
        snprintf(text,sizeof(text),"RSSI %s  LQ %s",rssi,lq);
    } else {
        scout_type_reading_t t[10];scout_log_type_readings(now,t);
        if(t[0].active) {
            char level[24];scout_profile_strength_text(level,sizeof(level),t[0].kind,t[0].strength);
            snprintf(text,sizeof(text),"%.14s %.20s",scout_log_names[t[0].kind],level);
        }
    }
    scout_toast(text,CYD_RGB(64,218,190),now);
    scout_toast_until=scout_nerv_popup.until=now+4000000;
}
/* Home shares the video screen's layout: bars, warning strip, window, buttons. The window lists what is being
 * received until analog video is found, then the same screen shows the picture. */
static void scout_draw_home_watch(int64_t now) {
    const int width=cyd_width(),height=cyd_height();
    const uint16_t bg=scout_profile_scheme_bg(),white=CYD_RGB(238,243,250),muted=CYD_RGB(145,161,182);
    const bool buffered=cyd_frame_begin();
    scout_body_fill(0,height,bg);
    scout_waterfall_draw_at(SCOUT_SPEC_X,SCOUT_SPEC_Y,width-2*SCOUT_SPEC_X,SCOUT_WATCH_PLOT_H,NULL);
    const int scale_y=SCOUT_WATCH_BARS_Y;
    cyd_label(12,scale_y,scout.spectrum_24?"2.400":"5.362",muted,bg,CYD_FONT_SMALL);
    cyd_label(width-12-cyd_label_width(scout.spectrum_24?"2.490":"5.945",CYD_FONT_SMALL),scale_y,
              scout.spectrum_24?"2.490":"5.945",muted,bg,CYD_FONT_SMALL);
    const int wx=SCOUT_VIDEO_X,wy=SCOUT_VIDEO_Y,ww=SCOUT_VIDEO_W,wh=SCOUT_VIDEO_H;
    const uint16_t window=CYD_RGB(13,19,28);
    cyd_fill(wx,wy,ww,wh,window);
    scout_type_reading_t types[10];scout_log_type_readings(now,types);
    unsigned rows=0;
    for(unsigned i=0;i<10 && rows<5;i++)if(types[i].active) {
        char full[32];
        const char *label=scout_type_label_ch(full,types[i].kind,types[i].mhz,ww-8);
        cyd_label(wx+(ww-cyd_label_width(label,CYD_FONT_UI))/2,wy+8+(int)rows*24,label,
                  scout_log_kind_accent(types[i].kind),window,CYD_FONT_UI);
        rows++;
    }
    if(!rows) {
        scout_wifi_icon_cw(width/2-14,wy+wh/2-14,28,0,white);
        cyd_label((width-cyd_label_width("Scanning",CYD_FONT_UI))/2,wy+wh-32,"Scanning",muted,window,CYD_FONT_UI);
    }
    scout_watch_signal_bars(now,bg);
    scout_watch_buttons();
    scout_title_painted=true;
    if(buffered)cyd_frame_end(0,0);
    scout.last_draw=now;
    scout.dirty=false;
}
#endif
static void scout_draw_home(int64_t now) {
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    scout_draw_home_watch(now);
    return;
#endif
    const int width=cyd_width(),height=cyd_height(),top=scout_profile_top();
    const uint16_t bg=scout_profile_scheme_bg(),button=scout_profile_scheme_card(),white=CYD_RGB(238,243,250),dim=CYD_RGB(100,110,120);
    const bool buffered=cyd_frame_begin();scout_body_fill(0,height,bg);
    int button_h=height<150?16:32,menu_y=height-button_h*2-12;
    /* The icon area ends above the reserved Live Video slot, whether or not the button is shown, so nothing jumps. */
    const int live_slot=scout_live_slot(),area_end=menu_y-live_slot;
    if(scout.ui_focus>=3 && !scout_live_video_on(now)){scout.ui_focus=0;}
    int spectrum_h=(menu_y-top)/3;if(spectrum_h<8){spectrum_h=8;}if(spectrum_h>64)spectrum_h=64;
    scout_spectrum_draw_at(8,top,width-16,spectrum_h,NULL);
    /* The actual configured alert-ignore ranges, projected onto the active scan band. */
    const unsigned low=scout.spectrum_24?2400:SCOUT_BAND_LOW,high=scout.spectrum_24?2490:SCOUT_BAND_HIGH;
    for(unsigned i=0;i<scout_mute_ranges.count;i++) {
        unsigned a=scout_mute_ranges.range[i].start_mhz,b=scout_mute_ranges.range[i].stop_mhz;
        if(b<low || a>high)continue;
        if(a<low)a=low;
        if(b>high)b=high;
        int x=8+(a-low)*(width-16)/(high-low),end=8+(b-low)*(width-16)/(high-low);
        for(int y=top;y<top+spectrum_h;y+=3)cyd_fill(x,y,end-x+1,1,dim);
        cyd_fill(x,top,1,spectrum_h,dim);cyd_fill(end,top,1,spectrum_h,dim);
        cyd_fill(x,top,end-x+1,2,dim);cyd_fill(x,top+spectrum_h-2,end-x+1,2,dim);
    }
    scout_type_reading_t types[10];scout_log_type_readings(now,types);
    int center_y=(top+spectrum_h+area_end)/2+8;
    int radius=(area_end-top-spectrum_h)/2-8;if(radius>26){radius=26;}if(radius<5)radius=5;
    /* White, centred, turned 90 degrees clockwise; the arcs reach right of the dot, so shift left by half. */
    /* While an alert is active the icon moves left to make room for the flashing exclamation point on its right. */
    const bool alert=scout_ui_alert_active(now);
    const int ex_w=radius/6+3,ex_gap=8,shift=alert?(ex_w+ex_gap+1)/2:0;
    const int icon_x=width/2-radius/2-shift;
    /* Room under the icon for the raw strength of the strongest current signal (idle: nothing). */
    int over=center_y+radius+2+10-(area_end-2);
    if(over>0){radius-=(over+1)/2;if(radius<5){radius=5;}center_y-=over/2;}
    /* Drawn vertical extent of the icon: the outer ring skips its +/-radius tips, so it spans centre +/- ext. */
    int ext=0;while((ext+1)*(ext+1)<=radius*radius-(radius/2)*(radius/2))ext++;
    scout_wifi_icon_cw(icon_x,center_y,radius,types[0].active?types[0].percent:0,white);
    unsigned act[10],active_n=0;
    for(unsigned i=0;i<10;i++) {
        if(types[i].active){act[active_n++]=types[i].kind;}
    }
    if(types[0].active && center_y+ext+3+10<=area_end) {
        char level[24];scout_profile_strength_text(level,sizeof(level),types[0].kind,types[0].strength);
        cyd_label(width/2-shift-cyd_label_width(level,CYD_FONT_SMALL)/2,center_y+ext+3,level,white,bg,CYD_FONT_SMALL);
    }
    if(alert) {
        const int ex_x=icon_x+radius+ex_gap,ex_top=center_y-ext,ex_h=2*ext+1;
        const uint16_t ex_c=scout_alert_colour(act,active_n,now);
        if(ex_x+ex_w<=width-2) {
            cyd_fill(ex_x,ex_top,ex_w,ex_h-ex_w-3,ex_c);
            cyd_fill(ex_x,ex_top+ex_h-ex_w,ex_w,ex_w,ex_c);
        }
    }
    /* Type labels hug the icon's vertical extent (centre +/- ext): a tight column on the left, then the right,
     * each vertically centred on the icon. More labels than fit are not drawn (the Signals menu lists them all). */
    const int line_h=12,rows_per=(2*ext+2)/line_h>0?(2*ext+2)/line_h:1;
    const int right_x=icon_x+radius+8+(alert?ex_w+ex_gap:0);
    unsigned shown=0;
    const unsigned left_n=active_n<(unsigned)rows_per?active_n:(unsigned)rows_per;
    const unsigned right_n=active_n-left_n<(unsigned)rows_per?active_n-left_n:(unsigned)rows_per;
    for(unsigned i=0;i<10;i++)if(types[i].active) {
        const unsigned k=types[i].kind;
        const bool overflow=shown>=(unsigned)rows_per;
        if(shown>=left_n+right_n)break;
        const int row=overflow?(int)shown-rows_per:(int)shown,col_n=(int)(overflow?right_n:left_n);
        const int x=overflow?right_x:8,y=center_y-(col_n*line_h-2)/2+row*line_h;
        const uint16_t c=scout_log_kind_accent(k);
        /* The type name beside its dot, cut to the room left before the icon (left) or the screen edge (right). */
        const int room=overflow?width-8-(x+7):icon_x-4-(x+7);
        char full[32];
        scout_round(x,y+3,4,4,2,c);cyd_label(x+7,y,scout_type_label_ch(full,k,types[i].mhz,room),c,bg,CYD_FONT_SMALL);shown++;
    }
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
    const bool live_button=live_slot;
#else
    const bool live_button=live_slot && scout_live_video_on(now);
#endif
    if(live_button) {
        const int lw=SCOUT_LIVE_W(width),lx=(width-lw)/2,ly=menu_y-live_slot+2;
        const char *live_text=scout_live_video_on(now)?"Live Video":"Analog Video";
        scout_round(lx,ly,lw,SCOUT_LIVE_BTN_H,6,button);
        cyd_label(lx+(lw-cyd_label_width(live_text,CYD_FONT_SMALL))/2,ly+1,live_text,white,button,CYD_FONT_SMALL);
        if(!SCOUT_TOUCH && scout.ui_focus==3){cyd_fill(lx,ly+SCOUT_LIVE_BTN_H,lw,2,white);}
    }
    scout_round(8,menu_y,width-16,button_h,6,button);
    /* Upside-down trapezoid cut from the top of the Signals button: 11 px deep (was 7) and 75 px wide at
     * the top (was 15), narrowing 1 px per side per row; clamped on narrow screens and short buttons. */
    int notch_w=15*5,max_w=width-16-36;
    if(notch_w>max_w)notch_w=max_w;
    if(notch_w<15)notch_w=15;
    int notch_depth=button_h>=32?11:button_h/2;
    if(notch_depth>(notch_w-3)/2+1)notch_depth=(notch_w-3)/2+1;
    for(int y=0;y<notch_depth;y++){scout_body_rect(width/2-notch_w/2+y,menu_y+y,notch_w-y*2,1,bg);}
    scout_center(8,button_h>=32?menu_y+notch_depth+3:menu_y+9,width-16,"Signals",white,button);
    scout_round(8,menu_y+button_h+4,width/2-12,button_h,6,button);
    scout_center(8,menu_y+button_h+9,width/2-12,"Logs",white,button);
    scout_round(width/2+4,menu_y+button_h+4,width/2-12,button_h,6,button);
    scout_center(width/2+4,menu_y+button_h+9,width/2-12,"Settings",white,button);
    if(!SCOUT_TOUCH && scout.ui_focus<3) {
        const int x=scout.ui_focus==2?width/2+4:8;
        const int y=scout.ui_focus==0?menu_y+button_h-3:menu_y+button_h*2+1;
        cyd_fill(x,y,scout.ui_focus==0?width-16:width/2-12,2,white);
    }
    scout_title_painted=true;
    if(buffered)cyd_frame_end(0,0);
    scout.last_draw=now;
    scout.dirty=false;
}
static unsigned scout_selected_profile(void) {return scout_log_find_profile(scout.profile_kind,scout.profile_mhz);}
static SCOUT_ALERT_RAM uint8_t scout_profile_actions[16];
static unsigned scout_profile_detail_rows(scout_row_t rows[16],char text[8][40]) {
    const unsigned index=scout_selected_profile();if(index>=scout_log.profile_count)return 0;
    const scout_log_profile_t *p=&scout_log.profiles[index];const scout_log_preferences_t *pref=&scout_log.preferences[index];
    unsigned n=0;memset(scout_profile_actions,0,sizeof(scout_profile_actions));
    if(pref->name[0])rows[n++]=(scout_row_t){pref->name,NULL,true,true};
    snprintf(text[0],40,"%s : %u MHz",scout_log_band(p->kind,p->mhz),p->mhz);
    rows[n++]=(scout_row_t){text[0],NULL,true,true};
    rows[n++]=(scout_row_t){"----------------",NULL,false,true};
    scout_log_datetime(text[1],40,p->last_start);scout_log_datetime(text[2],40,p->last_end);
    scout_log_datetime(text[3],40,p->first);
    scout_profile_strength_text(text[4],40,p->kind,p->strength);
    /* Read-only values: plain text, no button box. Unset values read "Null". */
    rows[n++]=(scout_row_t){"Signal Type",scout_log_names[p->kind],false,true};
    rows[n++]=(scout_row_t){"First Detected",text[3],false,true};
    rows[n++]=(scout_row_t){"Last Detect Start",text[1],false,true};rows[n++]=(scout_row_t){"Last Detect Lost",text[2],false,true};
    rows[n++]=(scout_row_t){"Highest Strength",text[4],false,true};
    rows[n++]=(scout_row_t){"----------------",NULL,false,true};
    scout_profile_actions[n]=1;rows[n++]=(scout_row_t){"Alarm",pref->muted?"Muted":"Enabled",!pref->muted,false};
    scout_profile_actions[n]=2;rows[n++]=(scout_row_t){"Name",pref->name[0]?pref->name:"(blank)",false,false};
    scout_profile_actions[n]=3;rows[n++]=(scout_row_t){"Timeline",NULL,false,false};
    scout_profile_actions[n]=4;rows[n++]=(scout_row_t){"Forget",NULL,false,false};return n;
}
static void scout_draw_profile(int64_t now) {
    scout.last_draw=now;
    unsigned index=scout_selected_profile();
    if(index>=scout_log.profile_count){scout.log_selection=-1;scout.dirty=true;return;}
    if(scout.ui_confirm==1) {
        const scout_row_t rows[]={{"Forget this profile?",NULL,false,false},{"Cancel",NULL,false,false},{"Confirm Forget",NULL,false,false}};
        scout_profile_rows(rows,3);return;
    }
    if(scout.profile_view==2) {
        const uint16_t bg=scout_profile_scheme_bg(),fg=CYD_RGB(238,243,250),button=scout_profile_scheme_card();
        scout_body_fill(scout_profile_top(),cyd_height(),bg);
        cyd_label(8,scout_profile_top(),scout_cold.name_draft,fg,bg,CYD_FONT_SMALL);
        static const char keys[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -";
        const int top=scout_profile_top()+22,kh=(cyd_height()-top-36)/5,kw=(cyd_width()-16)/8;
        for(unsigned i=0;i<sizeof(keys)-1;i++) {
            int x=8+(i%8)*kw,y=top+(i/8)*kh;char letter[2]={keys[i],0};
            scout_round(x,y,kw-2,kh-2,3,!SCOUT_TOUCH && scout.ui_focus==i?CYD_RGB(17,58,53):button);cyd_label(x+3,y+2,letter,fg,button,CYD_FONT_SMALL);
        }
        const char *labels[]={"Del","Save","Cancel"};
        for(unsigned i=0;i<3;i++){int x=8+i*(cyd_width()-16)/3;scout_round(x,cyd_height()-30,(cyd_width()-16)/3-2,26,4,button);cyd_label(x+3,cyd_height()-24,labels[i],fg,button,CYD_FONT_SMALL);}
        scout.dirty=false;return;
    }
    if(scout.profile_view==1) {
        uint8_t ivs[SCOUT_LOG_INTERVAL_CAP];unsigned n=scout_log_profile_intervals(index,ivs,SCOUT_LOG_INTERVAL_CAP);
        /* Transient heap buffer (~5 KiB): a static one would sit in BSS, which the C5 RF dump guard forbids growing. */
        const unsigned cells=n?n*2:1;
        scout_row_t *rows=malloc(cells*sizeof(*rows));char (*stamps)[40]=malloc(cells*sizeof(*stamps));
        if(!rows||!stamps){free(rows);free(stamps);scout_row_t low={"Timeline unavailable: low memory",NULL,false,false};scout_profile_rows(&low,1);return;}
        for(unsigned i=0;i<n;i++) {
            /* Plain label/value rows drawn by scout_profile_rows (same helper as the profile view): name left,
             * time right with a divider between, or stacked when narrow. "Lost" keeps its one-character name indent. */
            scout_log_datetime(stamps[2*i],40,scout_log.intervals[ivs[i]].start);
            scout_log_datetime(stamps[2*i+1],40,scout_log.intervals[ivs[i]].end);
            rows[2*i]=(scout_row_t){"Spotted",stamps[2*i],false,true};rows[2*i+1]=(scout_row_t){" Lost",stamps[2*i+1],false,true};
        }
        if(!n){rows[0]=(scout_row_t){"No timeline entries",NULL,false,true};n=1;scout_profile_rows(rows,n);}
        else scout_profile_rows(rows,n*2);
        free(rows);free(stamps);
        return;
    }
    scout_row_t rows[16];char text[8][40];unsigned n=scout_profile_detail_rows(rows,text);scout_profile_rows(rows,n);
    (void)now;
}
static bool scout_profiles_input(int x,int y) {
    if(scout.log_selection<0)return false;
    const unsigned index=scout_selected_profile();if(index>=scout_log.profile_count){scout.log_selection=-1;return true;}
    if(x<66 && y<34) {
        if(scout.ui_confirm){scout.ui_confirm=0;}
        else if(scout.profile_view)scout.profile_view=0;
        else scout.log_selection=-1;
        scout.ui_scroll=scout.ui_focus=0;scout.dirty=true;return true;
    }
    if(scout.ui_confirm==1) {
        const int row=scout_profile_hit(x,y,3);
        if(row==1)scout.ui_confirm=0;
        if(row==2){scout_log_forget(index);scout.log_selection=-1;scout.ui_confirm=0;scout_log_checkpoint(esp_timer_get_time());}
        scout.dirty=true;return true;
    }
    if(scout.profile_view==2) {
        static const char keys[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -";
        if(y>=cyd_height()-32) {
            const int action=(x-8)*3/(cyd_width()-16);size_t n=strlen(scout_cold.name_draft);
            if(action==0 && n)scout_cold.name_draft[n-1]=0;
            if(action==1){scout_log_set_name(index,scout_cold.name_draft);scout_log_checkpoint(esp_timer_get_time());scout.profile_view=0;}
            if(action==2)scout.profile_view=0;
        } else {
            const int top=scout_profile_top()+22,kh=(cyd_height()-top-36)/5,kw=(cyd_width()-16)/8;
            if(kh>0 && y>=top && x>=8 && x<cyd_width()-8) {
                const unsigned key=(y-top)/kh*8+(x-8)/kw;size_t n=strlen(scout_cold.name_draft);
                if(key<sizeof(keys)-1 && n<24){scout_cold.name_draft[n]=keys[key];scout_cold.name_draft[n+1]=0;}
            }
        }
        scout.dirty=true;return true;
    }
    if(scout.profile_view==1) {uint8_t ivs[SCOUT_LOG_INTERVAL_CAP];scout_profile_paging(x,y,scout_log_profile_intervals(index,ivs,SCOUT_LOG_INTERVAL_CAP)*2);return true;}
    scout_row_t rows[16];char text[8][40];const unsigned count=scout_profile_detail_rows(rows,text);
    if(scout_profile_paging(x,y,count))return true;
    const int row=scout_profile_hit(x,y,count);if(row<0)return true;
    switch(scout_profile_actions[row]) {
    case 1:scout_log_set_alarm(index,scout_log.preferences[index].muted);scout_log_checkpoint(esp_timer_get_time());break;
    case 2:scout.profile_view=2;strcpy(scout_cold.name_draft,scout_log.preferences[index].name);break;
    case 3:scout.profile_view=1;break;
    case 4:scout.ui_confirm=1;break;
    }
    if(scout_profile_actions[row]>1)scout.ui_scroll=scout.ui_focus=0;
    scout.dirty=true;return true;
}
/* A UTC time as the header formats it; Null when the clock was not set / the event never happened. */
static void scout_profile_utc_text(char *out,size_t n,uint32_t utc) {
    if(!utc){snprintf(out,n,"Null");return;}
    char compact[24];clock_short_text(&scout_clock,utc,scout_clock_now(esp_timer_get_time()),compact);
    snprintf(out,n,"%s",compact);
}
/* Settings > Security > Authorized Devices (section 10) and one device (section 11). The registry is read
 * from NVS into a stack copy on every draw/tap: no static storage. Nothing here pairs or enforces anything. */
static unsigned scout_profile_auth_rows(scout_row_t rows[16],char text[8][48]) {
    scout_auth_t reg;scout_auth_load(&reg);
    if(scout.ui_section==11 && scout.profile_kind>=reg.count){scout.ui_section=10;scout.ui_confirm=0;}   /* it was removed */
    const bool one=scout.ui_section==11;
    const scout_auth_entry_t *e=one?&reg.entries[scout.profile_kind]:NULL;
    if(scout.ui_confirm) {
        if(scout.ui_confirm==31)snprintf(text[0],48,"Remove all %u devices?",(unsigned)reg.count);
        else snprintf(text[0],48,"Remove %s?",e && e->label[0]?e->label:"this device");
        rows[0]=(scout_row_t){text[0],NULL,false,true};rows[1]=(scout_row_t){"Cancel",NULL,false,false};rows[2]=(scout_row_t){"Remove",NULL,false,false};return 3;
    }
    unsigned n=0;
    if(one) {
        snprintf(text[0],48,"%s",e->label[0]?e->label:"Unnamed device");snprintf(text[1],48,"%08X",(unsigned)e->id);
        scout_profile_utc_text(text[2],48,e->added);scout_profile_utc_text(text[3],48,e->last_seen);
        rows[n++]=(scout_row_t){text[0],NULL,true,true};rows[n++]=(scout_row_t){"Device ID",text[1],false,true};
        rows[n++]=(scout_row_t){"Added",text[2],false,true};rows[n++]=(scout_row_t){"Last Seen",text[3],false,true};
        rows[n++]=(scout_row_t){"----------------",NULL,false,true};rows[n++]=(scout_row_t){"Remove",NULL,false,false};   /* row 5 */
        return n;
    }
    for(unsigned i=0;i<reg.count;i++) {
        snprintf(text[i],48,"%s  #%04X",reg.entries[i].label[0]?reg.entries[i].label:"Device",(unsigned)(reg.entries[i].id&0xFFFFu));
        rows[n++]=(scout_row_t){text[i],NULL,false,false};
    }
    if(reg.count)rows[n++]=(scout_row_t){"Remove All Devices",NULL,false,false};
    else {rows[n++]=(scout_row_t){"Null",NULL,false,true};rows[n++]=(scout_row_t){"No authorized devices",NULL,false,true};}
    rows[n++]=(scout_row_t){"----------------",NULL,false,true};
    rows[n++]=(scout_row_t){"Exports stay blocked",NULL,false,true};rows[n++]=(scout_row_t){"until an authenticated",NULL,false,true};
    rows[n++]=(scout_row_t){"transport exists.",NULL,false,true};
    return n;
}
static unsigned scout_profile_settings_rows(scout_row_t rows[16],char text[8][48]) {
    const scout_profile_config_t *c=&scout_profile_config;
    if(scout.ui_section>=10)return scout_profile_auth_rows(rows,text);
    if(scout.ui_confirm) {
        rows[0]=(scout_row_t){scout.ui_confirm==2?"Reset ALL onboard data?":"Enable destructive policy?",NULL,false,false};
        rows[1]=(scout_row_t){"Cancel",NULL,false,false};rows[2]=(scout_row_t){"Confirm",NULL,false,false};return 3;
    }
    if(scout.ui_section==0) {
        const char *names[]={"Display","Detection","Storage","Security","WIPE"};for(unsigned i=0;i<5;i++){rows[i]=(scout_row_t){names[i],NULL,false,false};}return 5;
    }
    if(scout.ui_section==1) {
        snprintf(text[0],48,"%u-%u MHz",c->min_mhz,c->max_mhz);snprintf(text[1],48,"%u s",c->detection_timeout_s);   /* rows 0-2 open exact-entry editors */
        rows[0]=(scout_row_t){"Bands",c->bands==3?"5.8 + 2.4 GHz":c->bands==1?"5.8 GHz":c->bands==2?"2.4 GHz":"Off",true,false};
        rows[1]=(scout_row_t){"Freq Range",text[0],true,false};rows[2]=(scout_row_t){"Timeout Duration",text[1],true,false};
        rows[3]=(scout_row_t){"Sensitivity",scout_sensitivity==0?"Low":scout_sensitivity==1?"Normal":"High",true,false};
        rows[4]=(scout_row_t){"Signal Types",NULL,false,false};rows[5]=(scout_row_t){"Signal Type Colors",NULL,false,false};
        rows[6]=(scout_row_t){"Alerts",NULL,false,false};rows[7]=(scout_row_t){"Calibration",NULL,false,false};
        rows[8]=(scout_row_t){"Ignore frequency ranges",NULL,false,false};rows[9]=(scout_row_t){"Analog options",NULL,false,false};return 10;
    }
    if(scout.ui_section==7) {
        rows[0]=(scout_row_t){"5.8 GHz",c->bands&1?"On":"Off",(c->bands&1)!=0,false};
        rows[1]=(scout_row_t){"2.4 GHz",c->bands&2?"On":"Off",(c->bands&2)!=0,false};
        rows[2]=(scout_row_t){"Freq Range applies to 5.8 GHz",NULL,false,true};return 3;
    }
    if(scout.ui_section==2) {
        nvs_stats_t stats={0};const bool known=nvs_get_stats(NULL,&stats)==ESP_OK;
        snprintf(text[0],48,"%u / %u",scout_log.profile_count,c->profile_limit);snprintf(text[1],48,"%u entries / profile",c->timeline_limit);
        if(known)snprintf(text[2],48,"%u / %u bytes",(unsigned)stats.used_entries*32,(unsigned)stats.total_entries*32);else strcpy(text[2],"Unavailable");
        {const unsigned want=(unsigned)c->profile_limit*c->timeline_limit;snprintf(text[3],48,"%u / %u events",scout_log_interval_used(),want<SCOUT_LOG_INTERVAL_CAP?want:(unsigned)SCOUT_LOG_INTERVAL_CAP);}
        rows[0]=(scout_row_t){"Max Signal Profiles",text[0],true,false};rows[1]=(scout_row_t){"Max Profile Log Size",text[1],true,false};
        rows[2]=(scout_row_t){"Device Storage Usage / Total",text[2],false,false};rows[3]=(scout_row_t){"Timeline entries (max pool 48)",text[3],false,false};
        rows[4]=(scout_row_t){scout_profile_config_fault?"Config save pending":"Limits within hardware pool",NULL,false,false};return 5;
    }
    if(scout.ui_section==3) {
        snprintf(text[0],48,c->retention_days?"%u days":"Off",c->retention_days);
        rows[0]=(scout_row_t){"Delete old profiles after",text[0],c->retention_days!=0,false};
        scout_auth_t reg;scout_auth_load(&reg);snprintf(text[1],48,"%u / %u",(unsigned)reg.count,SCOUT_AUTH_CAP);
        rows[1]=(scout_row_t){"Authorized Devices",text[1],true,false};
        rows[2]=(scout_row_t){"USB cannot identify its host",NULL,false,false};
        rows[3]=(scout_row_t){"Remote export blocked",NULL,false,false};
        const char *names[]={"Wipe Timelines","Wipe Names","Unauthorized connection alarm","Wipe Everything"};
        const unsigned bits[]={1,2,4,8};for(unsigned i=0;i<4;i++)rows[4+i]=(scout_row_t){names[i],c->policy&bits[i]?"On (inactive)":"Off",(c->policy&bits[i])!=0,false};
        rows[8]=(scout_row_t){"Policies inactive: no auth transport",NULL,false,false};
        rows[9]=(scout_row_t){"SD export requires local touch",NULL,false,false};return 10;
    }
    if(scout.ui_section==5) {
        static const char *const colours[]={"Default","Yellow","Orange","Green","Blue","Magenta"};
        for(unsigned i=0;i<10;i++)rows[i]=(scout_row_t){scout_log_names[i],colours[c->colours[i]%6],true,false};
        return 10;
    }
    if(scout.ui_section==6) {
        const char *names[]={"Analog Video","Digital Video","Control Links","Remote ID"};
        for(unsigned i=0;i<4;i++)rows[i]=(scout_row_t){names[i],c->enabled_types&(1u<<i)?"On":"Off",(c->enabled_types&(1u<<i))!=0,false};
        return 4;
    }
    return 0;
}
/* Exact-entry numeric popup for Detection > Freq Range (section 8: min and max MHz) and Timeout Duration
 * (section 9: seconds). Nothing here is static: the typed digits reuse scout_cold.name_draft (min at [0], max
 * at [8]) and scout.profile_view picks the field. Items: 0-9 digits, 10 Del, 11 Save, 12 Cancel, 13/14 field. */
enum { SCOUT_NUM_DEL=10, SCOUT_NUM_SAVE, SCOUT_NUM_CANCEL, SCOUT_NUM_MIN, SCOUT_NUM_MAX };
static unsigned scout_num_items(void) {return scout.ui_section==8?15:13;}
static char *scout_num_field(void) {return scout_cold.name_draft+(scout.ui_section==8 && scout.profile_view?8:0);}
static int scout_num_key_top(void) {return scout_profile_top()+26;}
static int scout_num_key_h(void) {const int h=(cyd_height()-scout_num_key_top()-36)/2;return h>12?h:12;}
static int scout_num_key_w(void) {return (cyd_width()-16)/5;}
static bool scout_num_point(unsigned item,int *x,int *y) {
    const int bw=(cyd_width()-16)/3;
    if(item<10){*x=8+(int)(item%5)*scout_num_key_w()+3;*y=scout_num_key_top()+(int)(item/5)*scout_num_key_h()+3;return true;}
    if(item<13){*x=8+(int)(item-10)*bw+3;*y=cyd_height()-24;return true;}
    if(item<15){*x=item==SCOUT_NUM_MIN?12:cyd_width()/2+8;*y=scout_profile_top()+3;return true;}
    return false;
}
static void scout_num_draw(void) {
    const uint16_t bg=scout_profile_scheme_bg(),button=scout_profile_scheme_card(),fg=CYD_RGB(238,243,250),lit=CYD_RGB(17,58,53);
    const int top=scout_profile_top(),width=cyd_width(),height=cyd_height();
    scout.ui_count=scout_num_items();scout_title_painted=true;
    cyd_fill(0,top,width,height-top,bg);
    char text[32];
    const bool range=scout.ui_section==8;
    for(unsigned f=0;f<(range?2u:1u);f++) {
        const int x=range?(f?width/2+4:8):8,w=range?width/2-12:width-16;
        const bool active=(scout.profile_view&1)==f || !range;
        const bool focus=!SCOUT_TOUCH && scout.ui_focus==SCOUT_NUM_MIN+f && range;
        const uint16_t card=active||focus?lit:button;
        scout_round(x,top,w,22,4,card);
        if(range)snprintf(text,sizeof(text),"%s %.24s%s",f?"Max":"Min",scout_cold.name_draft+(f?8:0),active?"_":"");
        else snprintf(text,sizeof(text),"Timeout s %.20s%s",scout_cold.name_draft,active?"_":"");
        cyd_label(x+4,top+5,text,fg,card,CYD_FONT_SMALL);
    }
    const int kt=scout_num_key_top(),kh=scout_num_key_h(),kw=scout_num_key_w();
    for(unsigned i=0;i<10;i++) {
        char digit[2]={(char)('0'+i),0};const int x=8+(int)(i%5)*kw,y=kt+(int)(i/5)*kh;
        const uint16_t card=!SCOUT_TOUCH && scout.ui_focus==i?lit:button;
        scout_round(x,y,kw-2,kh-2,3,card);cyd_label(x+3,y+2,digit,fg,card,CYD_FONT_SMALL);
    }
    static const char *const labels[]={"Del","Save","Cancel"};
    for(unsigned i=0;i<3;i++) {
        const int x=8+(int)i*(width-16)/3;const uint16_t card=!SCOUT_TOUCH && scout.ui_focus==SCOUT_NUM_DEL+i?lit:button;
        scout_round(x,height-30,(width-16)/3-2,26,4,card);cyd_label(x+3,height-24,labels[i],fg,card,CYD_FONT_SMALL);
    }
    scout.dirty=false;
}
static void scout_num_input(int x,int y) {
    const int top=scout_profile_top(),width=cyd_width();
    scout_profile_config_t *c=&scout_profile_config;
    if(y>=cyd_height()-32) {
        int action=(x-8)*3/(width-16);if(action<0){action=0;}if(action>2)action=2;
        char *field=scout_num_field();const size_t n=strlen(field);
        if(action==0 && n)field[n-1]=0;
        else if(action==2){scout.ui_section=1;scout.profile_view=0;scout.ui_scroll=scout.ui_focus=0;}
        else if(action==1) {
            unsigned a=0,b=0;const char *error=NULL;
            if(scout.ui_section==8) {
                if(!scout_profile_parse_number(scout_cold.name_draft,&a) || !scout_profile_parse_number(scout_cold.name_draft+8,&b))error="Enter min and max MHz";
                else if(a>=b)error="Min must be below max";
                else if(!scout_profile_range_ok(a,b))error="Range 5362-5945 MHz";
            } else if(!scout_profile_parse_number(scout_cold.name_draft,&a) || !scout_profile_timeout_ok(a))error="Timeout 3-120 s";
            if(error)scout_toast(error,CYD_RGB(255,192,96),esp_timer_get_time());
            else {
                if(scout.ui_section==8){c->min_mhz=(uint16_t)a;c->max_mhz=(uint16_t)b;}
                else c->detection_timeout_s=(uint16_t)a;
                scout_profile_config_save();
                scout.ui_section=1;scout.profile_view=0;scout.ui_scroll=scout.ui_focus=0;
            }
        }
    } else if(y>=top && y<top+24) {
        if(scout.ui_section==8)scout.profile_view=x<width/2?0:1;
    } else if(y>=scout_num_key_top() && x>=8 && x<width-8) {
        const int row=(y-scout_num_key_top())/scout_num_key_h(),col=(x-8)/scout_num_key_w();
        char *field=scout_num_field();const size_t n=strlen(field);
        if(row<2 && col<5 && n<(scout.ui_section==8?4u:3u)){field[n]=(char)('0'+row*5+col);field[n+1]=0;}
    }
    scout.dirty=true;
}
static void scout_profile_signals_draw(int64_t now) {
    scout_type_reading_t types[10];scout_log_type_readings(now,types);scout_profile_limits(10);
    const uint16_t bg=scout_profile_scheme_bg(),card=scout_profile_scheme_card(),grey=CYD_RGB(100,108,116);
    scout_body_fill(scout_profile_top(),cyd_height(),bg);
    for(unsigned r=0;r<scout_profile_visible() && scout.ui_scroll+r<10;r++) {
        const unsigned i=scout.ui_scroll+r,k=types[i].kind;scout_cold.signals_drawn[i]=k;
        const int y=scout_profile_top()+r*scout_profile_pitch();
        const uint16_t c=types[i].active?scout_log_kind_accent(k):grey;
        scout_round(8,y,cyd_width()-20,scout_profile_pitch()-4,5,card);cyd_fill(8,y+3,4,scout_profile_pitch()-10,c);
        char level[24];scout_profile_strength_text(level,sizeof(level),k,types[i].active?types[i].strength:SCOUT_LOG_NO_LEVEL);
        /* Rotated (clockwise, like the home icon) strength icon at the right with its raw strength directly under it. */
        const int card_h=scout_profile_pitch()-4,rad=card_h>=34?9:5;
        int ext=0;while((ext+1)*(ext+1)<=rad*rad-(rad/2)*(rad/2))ext++;
        const int icx=cyd_width()-43,icy=y+(card_h-(2*ext+1+2+10))/2+ext;
        {char *unit=strstr(level," dB");if(unit && cyd_label_width(level,CYD_FONT_SMALL)>cyd_width()-60)unit[3]=0;}   /* narrow rows: "+30 dB" */
        const int lw=cyd_label_width(level,CYD_FONT_SMALL);
        int lx=icx-lw/2;if(lx+lw>cyd_width()-14)lx=cyd_width()-14-lw;
        const int avail=icx-rad/2-2-6-18;
        char cut[24];const char *name=scout_type_label(cut,k,avail);
        cyd_label(18,y+(card_h-10)/2,name,c,card,scout_fit_font(name,avail));
        scout_wifi_icon_cw(icx-rad/2,icy,rad,types[i].active?types[i].percent:0,c);
        cyd_label(lx,icy+ext+3,level,c,card,CYD_FONT_SMALL);
        if(!SCOUT_TOUCH && scout.ui_focus==i)cyd_fill(14,y+scout_profile_pitch()-6,cyd_width()-32,2,grey);
    }
    scout_draw_scrollbar(cyd_width()-6,scout_profile_top(),cyd_height()-scout_profile_top()-34,scout.ui_scroll,scout_profile_visible(),10);
    scout_profile_footer();scout.last_draw=now;scout.dirty=false;
}
static void scout_profile_settings_draw(void) {
    if(scout.ui_section==4){scout_profile_signals_draw(esp_timer_get_time());return;}
    if(scout.ui_section==8 || scout.ui_section==9){scout_num_draw();return;}
    scout_row_t rows[16];char text[8][48];const unsigned n=scout_profile_settings_rows(rows,text);scout_profile_rows(rows,n);
}
static void scout_profile_open_signals(void) {scout.ui_section=4;scout.ui_scroll=scout.ui_focus=0;scout_open_page(SCOUT_SETTINGS);scout.dirty=true;}
static void scout_profile_settings_input(int x,int y) {
    if(x<66 && y<34) {
        if(scout.ui_confirm)scout.ui_confirm=0;
        else if(scout.ui_section==4 || !scout.ui_section){scout.ui_section=0;scout_open_page(SCOUT_MENU);}
        else if(scout.ui_section==11)scout.ui_section=10;   /* device -> list -> Security */
        else if(scout.ui_section==10)scout.ui_section=3;
        else if(scout.ui_section>=7){scout.ui_section=1;scout.profile_view=0;}
        else scout.ui_section=0;
        scout.ui_scroll=scout.ui_focus=0;scout.dirty=true;return;
    }
    if(scout.ui_section==8 || scout.ui_section==9){scout_num_input(x,y);return;}
    if(scout.ui_section==4) {
        if(scout_profile_paging(x,y,10))return;
        const int row=scout_profile_hit(x,y,10);if(row<0)return;
        const unsigned k=scout_cold.signals_drawn[row];scout.return_signals=true;
        scout.return_signals_page=k==SCOUT_LOG_ANALOG || scout_log_video_digital(k)?SCOUT_SCAN_PAGE:scout_log_remote_id(k)?SCOUT_REMOTE_ID:SCOUT_CONTROL;
        if(k==SCOUT_LOG_ANALOG)scout_open_video_result(false);
        else if(scout_log_video_digital(k))scout_open_video_result(true);
        else scout_open_page(scout_log_remote_id(k)?SCOUT_REMOTE_ID:SCOUT_CONTROL);
        scout.dirty=true;return;
    }
    scout_row_t rows[16];char text[8][48];unsigned n=scout_profile_settings_rows(rows,text);
    if(scout_profile_paging(x,y,n))return;
    const int row=scout_profile_hit(x,y,n);if(row<0)return;
    if(scout.ui_confirm) {
        const unsigned confirm=scout.ui_confirm;scout.ui_confirm=0;
        if(row==2 && confirm>=30) {   /* remove one device / all devices */
            scout_auth_t reg;scout_auth_load(&reg);
            if(confirm==31)scout_auth_remove_all(&reg);else scout_auth_remove(&reg,scout.profile_kind);
            if(!scout_auth_save(&reg))scout_toast("Save failed",CYD_RED,esp_timer_get_time());
            scout.ui_section=10;
        } else if(row==2) {
            if(confirm==2) {if(!scout_profile_factory_reset())scout_toast("Factory reset failed",CYD_RED,esp_timer_get_time());}
            else {scout_profile_config.policy|=(confirm-10);scout_profile_config_save();}
        }
        scout.ui_scroll=scout.ui_focus=0;scout.dirty=true;return;
    }
    scout_profile_config_t *c=&scout_profile_config;
    if(scout.ui_section==10) {   /* a device -> its page; Remove All -> confirmation */
        scout_auth_t reg;scout_auth_load(&reg);
        if((unsigned)row<reg.count){scout.profile_kind=row;scout.ui_section=11;}
        else if(reg.count && (unsigned)row==reg.count)scout.ui_confirm=31;
        scout.ui_scroll=scout.ui_focus=0;scout.dirty=true;return;
    }
    if(scout.ui_section==11) {if(row==5){scout.ui_confirm=30;scout.ui_scroll=scout.ui_focus=0;}scout.dirty=true;return;}
    if(!scout.ui_section) {
        if(row==0)scout_open_page(SCOUT_DISPLAY);
        else if(row==4)scout.ui_confirm=2;
        else scout.ui_section=row;
        scout.ui_scroll=scout.ui_focus=0;
    } else if(scout.ui_section==1) {
        if(row==0)scout.ui_section=7;   /* per-band enable */
        if(row==1){scout.ui_section=8;scout.profile_view=0;snprintf(scout_cold.name_draft,8,"%u",c->min_mhz);snprintf(scout_cold.name_draft+8,8,"%u",c->max_mhz);}
        if(row==2){scout.ui_section=9;scout.profile_view=0;snprintf(scout_cold.name_draft,8,"%u",c->detection_timeout_s);}
        if(row<3)scout.ui_scroll=scout.ui_focus=0;
        if(row==3){scout_sensitivity=(scout_sensitivity+1)%3;scout_alert_save("sensitivity",scout_sensitivity);}
        if(row==4)scout.ui_section=6;
        if(row==5)scout.ui_section=5;
        if(row==6)scout_open_page(SCOUT_ALERTS);
        if(row==7)scout_open_page(SCOUT_SIGNAL_CAL);
        if(row==8){scout_open_page(SCOUT_ALERTS);scout_alert_advanced=true;}
        if(row==9){scout_settings_kind=CYD_SIGNAL_ANALOG;scout_open_page(SCOUT_SIGNAL_SETTINGS);}
        if(row>=4)scout.ui_scroll=scout.ui_focus=0;
    } else if(scout.ui_section==2) {
        if(row==0){const unsigned values[]={6,12,24};unsigned next=c->profile_limit==6?12:c->profile_limit==12?24:6;
            if(scout_log.profile_count>next)scout_toast("Forget profiles before lowering",CYD_RGB(255,192,96),esp_timer_get_time());else c->profile_limit=next;(void)values;}
        if(row==1)c->timeline_limit=c->timeline_limit==2?4:c->timeline_limit==4?8:c->timeline_limit==8?16:c->timeline_limit==16?48:2;
        if(row==1 && (unsigned)c->profile_limit*c->timeline_limit>SCOUT_LOG_INTERVAL_CAP)scout_toast("Shared pool holds 48 entries total",CYD_RGB(255,192,96),esp_timer_get_time());
    } else if(scout.ui_section==3) {
        if(row==0)c->retention_days=c->retention_days==0?7:c->retention_days==7?30:c->retention_days==30?90:0;
        if(row>=4 && row<=7) {const unsigned bits[]={1,2,4,8},bit=bits[row-4];
            if(c->policy&bit)c->policy&=~bit;
            else if(bit==SCOUT_POLICY_ALARM)c->policy|=bit;
            else {scout.ui_confirm=10+bit;scout.ui_scroll=scout.ui_focus=0;}}
        if(row==1){scout.ui_section=10;scout.ui_scroll=scout.ui_focus=0;scout.dirty=true;return;}
    } else if(scout.ui_section==7) {if(row<2)c->bands^=1u<<row;}
    else if(scout.ui_section==5) {c->colours[row]=(c->colours[row]+1)%6;}
    else if(scout.ui_section==6)c->enabled_types^=1u<<row;
    scout_profile_config_save();scout.dirty=true;
}
static bool scout_new_button(bool next,bool right) {
    if(scout.page==SCOUT_MENU) {
        if(next)scout.ui_focus=(scout.ui_focus+1)%(scout_live_video_on(esp_timer_get_time())?4:3);
        else if(right){scout.ui_section=0;scout.ui_scroll=scout.ui_focus=0;scout_open_page(SCOUT_SETTINGS);}
        else if(scout.ui_focus==3 && scout_live_video_on(esp_timer_get_time()))scout_navigation_action(SCOUT_NAV_LIVE_VIDEO);
        else if(scout.ui_focus==0)scout_profile_open_signals();
        else if(scout.ui_focus==1){scout_log_set_mode(SCOUT_LOG_MODE_SIGNAL);scout_open_page(SCOUT_SIGNAL_LOG);}
        else {scout.ui_section=0;scout.ui_scroll=scout.ui_focus=0;scout_open_page(SCOUT_SETTINGS);}
        scout.dirty=true;return true;
    }
    if(scout.page==SCOUT_SETTINGS) {
        if(scout.ui_section==8 || scout.ui_section==9) {   /* numeric popup: digits, Del/Save/Cancel, field select */
            if(next)scout.ui_focus=(scout.ui_focus+1)%scout_num_items();
            else if(right)scout_profile_settings_input(20,20);
            else {int px,py;if(scout_num_point(scout.ui_focus,&px,&py))scout_profile_settings_input(px,py);}
            scout.dirty=true;return true;
        }
        scout_row_t rows[16];char text[8][48];unsigned count=scout.ui_section==4?10:scout_profile_settings_rows(rows,text);
        if(next){scout.ui_focus=count?(scout.ui_focus+1)%count:0;scout.ui_scroll=scout.ui_focus/scout_profile_visible()*scout_profile_visible();}
        else if(right)scout_profile_settings_input(20,20);
        else scout_profile_settings_input(cyd_width()/2,scout_profile_top()+(scout.ui_focus-scout.ui_scroll)*scout_profile_pitch()+5);
        scout.dirty=true;return true;
    }
    if(scout.page==SCOUT_DISPLAY || scout.page==SCOUT_SIGNAL_SETTINGS || scout.page==SCOUT_CLOCK || scout.page==SCOUT_BATTERY || scout.page==SCOUT_ALERTS) {
        const unsigned count=scout.ui_count;
        if(next && count) {scout.ui_focus=(scout.ui_focus+1)%count;scout.ui_scroll=scout.ui_focus/scout_profile_visible()*scout_profile_visible();}
        else if(right)scout_settings_input(20,20);
        else {
            const int y=scout_profile_top()+(scout.ui_focus-scout.ui_scroll)*scout_profile_pitch()+5;
            if(scout.page==SCOUT_ALERTS)scout_alerts_input(cyd_width()/2,y);
            else scout_settings_input(cyd_width()/2,y);
        }
        scout.dirty=true;return true;
    }
    if(scout.page==SCOUT_SIGNAL_LOG && scout.log_selection<0) {
        scout_log_refresh_rows();
        const unsigned count=scout.log_row_count;
        if(next) {
            scout.ui_focus=(scout.ui_focus+1)%(count+2);
            if(scout.ui_focus<count)scout.log_page=scout.ui_focus/SCOUT_LOG_LIST_ROWS(cyd_height())*SCOUT_LOG_LIST_ROWS(cyd_height());
        } else if(right)scout_navigation_action(SCOUT_NAV_MENU);
        else if(scout.ui_focus<count) {
            const scout_log_row_t *r=&scout.log_rows[scout.ui_focus];
            scout.log_selection=scout.ui_focus;scout.profile_kind=r->kind;scout.profile_mhz=r->mhz;
            scout.profile_view=scout.ui_scroll=scout.ui_focus=scout.ui_confirm=0;
        } else scout_log_button(scout.ui_focus>count);
        scout.dirty=true;return true;
    }
    if(scout.page==SCOUT_SIGNAL_LOG && scout.log_selection>=0 && scout.profile_view==2) {
        if(next)scout.ui_focus=(scout.ui_focus+1)%41;
        else if(right)scout_profiles_input(20,20);
        else {
            const unsigned key=scout.ui_focus;
            const int top=scout_profile_top()+22,kh=(cyd_height()-top-36)/5,kw=(cyd_width()-16)/8;
            if(key<38)scout_profiles_input(8+(key%8)*kw+3,top+(key/8)*kh+3);
            else scout_profiles_input(8+(key-38)*(cyd_width()-16)/3+3,cyd_height()-24);
        }
        scout.dirty=true;return true;
    }
    if(scout.page==SCOUT_SIGNAL_LOG && scout.log_selection>=0) {
        scout_row_t rows[16];char text[8][40];unsigned count=scout.ui_confirm?3:scout.profile_view==1?scout.ui_count:scout_profile_detail_rows(rows,text);
        if(!count)count=1;
        if(next){scout.ui_focus=(scout.ui_focus+1)%count;scout.ui_scroll=scout.ui_focus/scout_profile_visible()*scout_profile_visible();}
        else if(right)scout_profiles_input(20,20);
        else scout_profiles_input(cyd_width()/2,scout_profile_top()+(scout.ui_focus-scout.ui_scroll)*scout_profile_pitch()+5);
        scout.dirty=true;return true;
    }
    return false;
}
