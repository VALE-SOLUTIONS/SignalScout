/* SPDX-License-Identifier: GPL-3.0-or-later
 * Shared firmware UI for home, supported signal types, profiles and storage/security.
 * Uses the existing RF scheduler, display primitives and dedicated scanner pages. */
#pragma once
static uint16_t scout_profile_scheme_bg(void) {return scout_profile_config.colour_scheme==1?CYD_RGB(28,19,9):scout_profile_config.colour_scheme==2?CYD_RGB(21,21,21):CYD_RGB(9,13,19);}
static uint16_t scout_profile_scheme_card(void) {return scout_profile_config.colour_scheme==1?CYD_RGB(62,43,19):scout_profile_config.colour_scheme==2?CYD_RGB(48,48,48):CYD_RGB(26,37,53);}
static const char *const scout_type_short[]={"Analog","Digital","DJI O4","Avatar","ELRS","DJI ctl","Wi-Fi RID","BLE RID","DJI link","Name match"};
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
static const char *scout_profile_page_name(void) {
    if(scout.tuner_open)return "Tune channel";
    if(scout.page==SCOUT_SETTINGS) {
        static const char *const names[]={"Settings","Detection","Storage","Security","Signals","Signal Type Colors","Signal Types"};
        return names[scout.ui_section<7?scout.ui_section:0];
    }
    if(scout.page==SCOUT_SIGNAL_LOG && scout.log_selection>=0) return scout.profile_view==1?"Timeline":scout.profile_view==2?"Edit name":"Signal Profile";
    static const char *const names[]={SCOUT_VERSION_LABEL,"Video Scan","Settings","Composite","Spectrum","Control Links","Remote ID","Logs","Signal Calibration","Alerts","Display","Signal Settings","Battery","Clock"};
    return scout.page<sizeof(names)/sizeof(names[0])?names[scout.page]:"SignalScout";
}
static void scout_profile_banner(int64_t now) {
    static int64_t second=-1; static unsigned old_page=UINT32_MAX, old_section=UINT32_MAX;
    if(scout_dark || scout_full_view || scout.video_full)return;
    if(!scout_title_painted && second==now/1000000 && old_page==scout.page && old_section==scout.ui_section)return;
    second=now/1000000;old_page=scout.page;old_section=scout.ui_section;scout_title_painted=false;
    const uint16_t bg=scout_profile_scheme_bg(),fg=CYD_RGB(238,243,250),dim=CYD_RGB(145,161,182);
    const int width=cyd_width(),h=scout_profile_top()-4;
    cyd_fill(0,0,width,h,bg);
    char stamp[32]="Clock not set",battery[12]="USB";
    if(scout_clock_now(now)) {
        const clock_date_t d=clock_date(clock_local(&scout_clock,scout_clock_now(now)));
        snprintf(stamp,sizeof(stamp),"%02u-%02u %02u:%02u",(unsigned)d.month%100,(unsigned)d.day%100,(unsigned)d.hour%100,(unsigned)d.minute%100);
    }
    int percent=0;bool charging=false;
    if(scout_battery(&percent,&charging))snprintf(battery,sizeof(battery),"%d%%%s",percent,charging?"+":"");
    cyd_label(8,2,stamp,fg,bg,CYD_FONT_SMALL);
    cyd_label(width-8-cyd_label_width(battery,CYD_FONT_SMALL),2,battery,fg,bg,CYD_FONT_SMALL);
    const char *name=scout_profile_page_name();
    cyd_label(8,h<30?14:22,scout.page==SCOUT_MENU?name:"<",dim,bg,CYD_FONT_SMALL);
    if(scout.page!=SCOUT_MENU)cyd_label(26,h<30?14:22,name,fg,bg,scout_fit_font(name,width-34));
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
    cyd_fill(0,scout_profile_top(),cyd_width(),cyd_height()-scout_profile_top(),bg);
    const int pitch=scout_profile_pitch(),top=scout_profile_top();
    for(unsigned r=0;r<scout_profile_visible() && scout.ui_scroll+r<count;r++) {
        const unsigned i=scout.ui_scroll+r; const int y=top+r*pitch;
        const uint16_t card=!SCOUT_TOUCH && scout.ui_focus==i?CYD_RGB(17,58,53):button;
        scout_round(8,y,cyd_width()-20,pitch-4,5,card);
        const char *value=rows[i].value;
        if(!value) {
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
        if(lw+vw+60>cyd_width())cyd_label(16,y+18,value,rows[i].on?CYD_RGB(64,218,190):dim,card,CYD_FONT_SMALL);
        else {
            const int vx=cyd_width()-24-vw;
            if(vx>lw+34)cyd_fill(lw+24,y+10,vx-lw-32,1,dim);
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
static void scout_draw_home(int64_t now) {
    const int width=cyd_width(),height=cyd_height(),top=scout_profile_top();
    const uint16_t bg=scout_profile_scheme_bg(),button=scout_profile_scheme_card(),white=CYD_RGB(238,243,250),dim=CYD_RGB(100,110,120);
    const bool buffered=cyd_frame_begin();cyd_fill(0,0,width,height,bg);
    int button_h=height<150?16:32,menu_y=height-button_h*2-12;
    int spectrum_h=(menu_y-top)/3;if(spectrum_h<8)spectrum_h=8;if(spectrum_h>64)spectrum_h=64;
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
    const int center_y=(top+spectrum_h+menu_y)/2+8;
    int radius=(menu_y-top-spectrum_h)/2-8;if(radius>26)radius=26;
    scout_wifi_icon(width/2,center_y,radius,types[0].active?types[0].percent:0,types[0].active?scout_log_kind_accent(types[0].kind):dim,bg);
    unsigned shown=0;
    for(unsigned i=0;i<10;i++)if(types[i].active) {
        const unsigned k=types[i].kind,col=shown%2,row=shown/2;
        const int x=col?width*2/3+4:8,y=top+spectrum_h+8+row*14;
        if(y+12>=menu_y)break;
        const uint16_t c=scout_log_kind_accent(k);
        scout_round(x,y+3,4,4,2,c);cyd_label(x+7,y,scout_type_short[k],c,bg,CYD_FONT_SMALL);shown++;
    }
    if(!shown)cyd_label(8,top+spectrum_h+6,"No current signals",dim,bg,CYD_FONT_SMALL);
    scout_round(8,menu_y,width-16,button_h,6,button);
    /* Inverted triangle cut out of the full-width Signals button. */
    for(int y=0;y<7 && y<button_h/2;y++)cyd_fill(width/2-7+y,menu_y+y,15-y*2,1,bg);
    scout_center(8,menu_y+9,width-16,"Signals",white,button);
    scout_round(8,menu_y+button_h+4,width/2-12,button_h,6,button);
    scout_center(8,menu_y+button_h+9,width/2-12,"Logs",white,button);
    scout_round(width/2+4,menu_y+button_h+4,width/2-12,button_h,6,button);
    scout_center(width/2+4,menu_y+button_h+9,width/2-12,"Settings",white,button);
    if(!SCOUT_TOUCH) {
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
static uint8_t scout_profile_actions[16];
static unsigned scout_profile_detail_rows(scout_row_t rows[16],char text[8][40]) {
    const unsigned index=scout_selected_profile();if(index>=scout_log.profile_count)return 0;
    const scout_log_profile_t *p=&scout_log.profiles[index];const scout_log_preferences_t *pref=&scout_log.preferences[index];
    unsigned n=0;memset(scout_profile_actions,0,sizeof(scout_profile_actions));
    if(pref->name[0])rows[n++]=(scout_row_t){pref->name,NULL,true};
    snprintf(text[0],40,"%s : %u MHz",scout_log_band(p->kind,p->mhz),p->mhz);
    rows[n++]=(scout_row_t){text[0],NULL,true};rows[n++]=(scout_row_t){scout_log_names[p->kind],NULL,true};
    rows[n++]=(scout_row_t){"----------------",NULL,false};
    scout_log_datetime(text[1],40,p->last_start);scout_log_datetime(text[2],40,p->last_end);
    scout_log_datetime(text[3],40,p->first);
    snprintf(text[4],40,"%+ld %s",(long)p->strength,scout_log_strength_unit(p->kind));
    if(p->strength==SCOUT_LOG_NO_LEVEL)strcpy(text[4],"Unavailable");
    rows[n++]=(scout_row_t){"Last Detect Start",text[1],false};rows[n++]=(scout_row_t){"Last Detect Lost",text[2],false};
    rows[n++]=(scout_row_t){"Highest Strength",text[4],false};rows[n++]=(scout_row_t){"First Detected",text[3],false};
    rows[n++]=(scout_row_t){"----------------",NULL,false};
    scout_profile_actions[n]=1;rows[n++]=(scout_row_t){"Alarm",pref->muted?"Muted":"Enabled",!pref->muted};
    scout_profile_actions[n]=2;rows[n++]=(scout_row_t){"Name",pref->name[0]?pref->name:"(blank)",false};
    scout_profile_actions[n]=3;rows[n++]=(scout_row_t){"Timeline",NULL,false};
    scout_profile_actions[n]=4;rows[n++]=(scout_row_t){"Forget",NULL,false};return n;
}
static void scout_draw_profile(int64_t now) {
    scout.last_draw=now;
    unsigned index=scout_selected_profile();
    if(index>=scout_log.profile_count){scout.log_selection=-1;scout.dirty=true;return;}
    if(scout.ui_confirm==1) {
        const scout_row_t rows[]={{"Forget this profile?",NULL,false},{"Cancel",NULL,false},{"Confirm Forget",NULL,false}};
        scout_profile_rows(rows,3);return;
    }
    if(scout.profile_view==2) {
        const uint16_t bg=scout_profile_scheme_bg(),fg=CYD_RGB(238,243,250),button=scout_profile_scheme_card();
        cyd_fill(0,scout_profile_top(),cyd_width(),cyd_height()-scout_profile_top(),bg);
        cyd_label(8,scout_profile_top(),scout.name_draft,fg,bg,CYD_FONT_SMALL);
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
        if(!rows||!stamps){free(rows);free(stamps);scout_row_t low={"Timeline unavailable: low memory",NULL,false};scout_profile_rows(&low,1);return;}
        for(unsigned i=0;i<n;i++) {
            scout_log_datetime(stamps[2*i],40,scout_log.intervals[ivs[i]].start);
            scout_log_datetime(stamps[2*i+1],40,scout_log.intervals[ivs[i]].end);
            rows[2*i]=(scout_row_t){"Start",stamps[2*i],false};rows[2*i+1]=(scout_row_t){"Lost",stamps[2*i+1],false};
        }
        if(!n){rows[0]=(scout_row_t){"No timeline entries",NULL,false};n=1;scout_profile_rows(rows,n);}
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
            const int action=(x-8)*3/(cyd_width()-16);size_t n=strlen(scout.name_draft);
            if(action==0 && n)scout.name_draft[n-1]=0;
            if(action==1){scout_log_set_name(index,scout.name_draft);scout_log_checkpoint(esp_timer_get_time());scout.profile_view=0;}
            if(action==2)scout.profile_view=0;
        } else {
            const int top=scout_profile_top()+22,kh=(cyd_height()-top-36)/5,kw=(cyd_width()-16)/8;
            if(kh>0 && y>=top && x>=8 && x<cyd_width()-8) {
                const unsigned key=(y-top)/kh*8+(x-8)/kw;size_t n=strlen(scout.name_draft);
                if(key<sizeof(keys)-1 && n<24){scout.name_draft[n]=keys[key];scout.name_draft[n+1]=0;}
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
    case 2:scout.profile_view=2;strcpy(scout.name_draft,scout_log.preferences[index].name);break;
    case 3:scout.profile_view=1;break;
    case 4:scout.ui_confirm=1;break;
    }
    if(scout_profile_actions[row]>1)scout.ui_scroll=scout.ui_focus=0;
    scout.dirty=true;return true;
}
static unsigned scout_profile_settings_rows(scout_row_t rows[16],char text[8][48]) {
    const scout_profile_config_t *c=&scout_profile_config;
    if(scout.ui_confirm) {
        rows[0]=(scout_row_t){scout.ui_confirm==2?"Reset ALL onboard data?":"Enable destructive policy?",NULL,false};
        rows[1]=(scout_row_t){"Cancel",NULL,false};rows[2]=(scout_row_t){"Confirm",NULL,false};return 3;
    }
    if(scout.ui_section==0) {
        const char *names[]={"Display","Detection","Storage","Security","WIPE"};for(unsigned i=0;i<5;i++)rows[i]=(scout_row_t){names[i],NULL,false};return 5;
    }
    if(scout.ui_section==1) {
        snprintf(text[0],48,"%u-%u MHz",c->min_mhz,c->max_mhz);snprintf(text[1],48,"%u s",c->detection_timeout_s);
        rows[0]=(scout_row_t){"Bands",c->bands==3?"5.8 + 2.4 GHz":c->bands==1?"5.8 GHz":c->bands==2?"2.4 GHz":"Off",true};
        rows[1]=(scout_row_t){"Freq Range",text[0],true};rows[2]=(scout_row_t){"Timeout Duration",text[1],true};
        rows[3]=(scout_row_t){"Sensitivity",scout_sensitivity==0?"Low":scout_sensitivity==1?"Normal":"High",true};
        rows[4]=(scout_row_t){"Signal Types",NULL,false};rows[5]=(scout_row_t){"Signal Type Colors",NULL,false};
        rows[6]=(scout_row_t){"Alerts",NULL,false};rows[7]=(scout_row_t){"Calibration",NULL,false};
        rows[8]=(scout_row_t){"Ignore frequency ranges",NULL,false};rows[9]=(scout_row_t){"Analog options",NULL,false};return 10;
    }
    if(scout.ui_section==2) {
        nvs_stats_t stats={0};const bool known=nvs_get_stats(NULL,&stats)==ESP_OK;
        snprintf(text[0],48,"%u / %u",scout_log.profile_count,c->profile_limit);snprintf(text[1],48,"%u entries / profile",c->timeline_limit);
        if(known)snprintf(text[2],48,"%u / %u bytes",(unsigned)stats.used_entries*32,(unsigned)stats.total_entries*32);else strcpy(text[2],"Unavailable");
        snprintf(text[3],48,"%u / %u events",scout_log_interval_used(),SCOUT_LOG_INTERVAL_CAP);
        rows[0]=(scout_row_t){"Max Signal Profiles",text[0],true};rows[1]=(scout_row_t){"Max Profile Log Size",text[1],true};
        rows[2]=(scout_row_t){"Device Storage Usage / Total",text[2],false};rows[3]=(scout_row_t){"Shared timeline pool",text[3],false};
        rows[4]=(scout_row_t){scout_profile_config_fault?"Config save pending":"Limits within hardware pool",NULL,false};return 5;
    }
    if(scout.ui_section==3) {
        snprintf(text[0],48,c->retention_days?"%u days":"Off",c->retention_days);
        rows[0]=(scout_row_t){"Delete old profiles after",text[0],c->retention_days!=0};
        rows[1]=(scout_row_t){"Authorized export devices","Unavailable",false};
        rows[2]=(scout_row_t){"USB cannot identify its host",NULL,false};
        rows[3]=(scout_row_t){"Remote export blocked",NULL,false};
        const char *names[]={"Wipe Timelines","Wipe Names","Unauthorized connection alarm","Wipe Everything"};
        const unsigned bits[]={1,2,4,8};for(unsigned i=0;i<4;i++)rows[4+i]=(scout_row_t){names[i],c->policy&bits[i]?"On (inactive)":"Off",(c->policy&bits[i])!=0};
        rows[8]=(scout_row_t){"Policies inactive: no auth transport",NULL,false};
        rows[9]=(scout_row_t){"SD export requires local touch",NULL,false};return 10;
    }
    if(scout.ui_section==5) {
        static const char *const colours[]={"Default","Yellow","Orange","Green","Blue","Magenta"};
        for(unsigned i=0;i<10;i++)rows[i]=(scout_row_t){scout_log_names[i],colours[c->colours[i]%6],true};
        return 10;
    }
    if(scout.ui_section==6) {
        const char *names[]={"Analog Video","Digital Video","Control Links","Remote ID"};
        for(unsigned i=0;i<4;i++)rows[i]=(scout_row_t){names[i],c->enabled_types&(1u<<i)?"On":"Off",(c->enabled_types&(1u<<i))!=0};
        return 4;
    }
    return 0;
}
static void scout_profile_signals_draw(int64_t now) {
    scout_type_reading_t types[10];scout_log_type_readings(now,types);scout_profile_limits(10);
    const uint16_t bg=scout_profile_scheme_bg(),card=scout_profile_scheme_card(),grey=CYD_RGB(100,108,116);
    cyd_fill(0,scout_profile_top(),cyd_width(),cyd_height()-scout_profile_top(),bg);
    for(unsigned r=0;r<scout_profile_visible() && scout.ui_scroll+r<10;r++) {
        const unsigned i=scout.ui_scroll+r,k=types[i].kind;scout.signals_drawn[i]=k;
        const int y=scout_profile_top()+r*scout_profile_pitch();
        const uint16_t c=types[i].active?scout_log_kind_accent(k):grey;
        scout_round(8,y,cyd_width()-20,scout_profile_pitch()-4,5,card);cyd_fill(8,y+3,4,scout_profile_pitch()-10,c);
        const char *name=cyd_width()<210?scout_type_short[k]:scout_log_names[k];
        cyd_label(18,y+7,name,c,card,scout_fit_font(name,cyd_width()-70));
        scout_wifi_icon(cyd_width()-32,y+23,11,types[i].active?types[i].percent:0,c,card);
        if(!SCOUT_TOUCH && scout.ui_focus==i)cyd_fill(14,y+scout_profile_pitch()-6,cyd_width()-32,2,grey);
    }
    scout_draw_scrollbar(cyd_width()-6,scout_profile_top(),cyd_height()-scout_profile_top()-34,scout.ui_scroll,scout_profile_visible(),10);
    scout_profile_footer();scout.last_draw=now;scout.dirty=false;
}
static void scout_profile_settings_draw(void) {
    if(scout.ui_section==4){scout_profile_signals_draw(esp_timer_get_time());return;}
    scout_row_t rows[16];char text[8][48];const unsigned n=scout_profile_settings_rows(rows,text);scout_profile_rows(rows,n);
}
static void scout_profile_open_signals(void) {scout.ui_section=4;scout.ui_scroll=scout.ui_focus=0;scout_open_page(SCOUT_SETTINGS);scout.dirty=true;}
static void scout_profile_settings_input(int x,int y) {
    if(x<66 && y<34) {
        if(scout.ui_confirm)scout.ui_confirm=0;
        else if(scout.ui_section==4 || !scout.ui_section){scout.ui_section=0;scout_open_page(SCOUT_MENU);}
        else scout.ui_section=0;
        scout.ui_scroll=scout.ui_focus=0;scout.dirty=true;return;
    }
    if(scout.ui_section==4) {
        if(scout_profile_paging(x,y,10))return;
        const int row=scout_profile_hit(x,y,10);if(row<0)return;
        const unsigned k=scout.signals_drawn[row];scout.return_signals=true;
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
        if(row==2) {
            if(confirm==2) {if(!scout_profile_factory_reset())scout_toast("Factory reset failed",CYD_RED,esp_timer_get_time());}
            else {scout_profile_config.policy|=(confirm-10);scout_profile_config_save();}
        }
        scout.ui_scroll=scout.ui_focus=0;scout.dirty=true;return;
    }
    scout_profile_config_t *c=&scout_profile_config;
    if(!scout.ui_section) {
        if(row==0)scout_open_page(SCOUT_DISPLAY);
        else if(row==4)scout.ui_confirm=2;
        else scout.ui_section=row;
        scout.ui_scroll=scout.ui_focus=0;
    } else if(scout.ui_section==1) {
        if(row==0)c->bands=(c->bands+1)%4;
        if(row==1){if(c->min_mhz==5362){c->min_mhz=5658;c->max_mhz=5917;}else if(c->min_mhz==5658){c->min_mhz=5725;c->max_mhz=5875;}else {c->min_mhz=5362;c->max_mhz=5945;}}
        if(row==2)c->detection_timeout_s=c->detection_timeout_s==16?30:c->detection_timeout_s==30?60:16;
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
    } else if(scout.ui_section==3) {
        if(row==0)c->retention_days=c->retention_days==0?7:c->retention_days==7?30:c->retention_days==30?90:0;
        if(row>=4 && row<=7) {const unsigned bits[]={1,2,4,8},bit=bits[row-4];
            if(c->policy&bit)c->policy&=~bit;
            else if(bit==SCOUT_POLICY_ALARM)c->policy|=bit;
            else {scout.ui_confirm=10+bit;scout.ui_scroll=scout.ui_focus=0;}}
        if(row==1)scout_toast("No authenticated export transport",CYD_RGB(255,192,96),esp_timer_get_time());
    } else if(scout.ui_section==5) {c->colours[row]=(c->colours[row]+1)%6;}
    else if(scout.ui_section==6)c->enabled_types^=1u<<row;
    scout_profile_config_save();scout.dirty=true;
}
static bool scout_new_button(bool next,bool right) {
    if(scout.page==SCOUT_MENU) {
        if(next)scout.ui_focus=(scout.ui_focus+1)%3;
        else if(right){scout.ui_section=0;scout.ui_scroll=scout.ui_focus=0;scout_open_page(SCOUT_SETTINGS);}
        else if(scout.ui_focus==0)scout_profile_open_signals();
        else if(scout.ui_focus==1){scout_log_set_mode(SCOUT_LOG_MODE_SIGNAL);scout_open_page(SCOUT_SIGNAL_LOG);}
        else {scout.ui_section=0;scout.ui_scroll=scout.ui_focus=0;scout_open_page(SCOUT_SETTINGS);}
        scout.dirty=true;return true;
    }
    if(scout.page==SCOUT_SETTINGS) {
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
