#!/usr/bin/env python3
"""Execute actual firmware routing and scroll checks across display geometries.

The former aggregate harness copied obsolete v1 log structs and platform stubs.
Routing is now compiled directly from scout_navigation.h. Stateful scanner/profile
navigation is exercised by test_profile_ui_runtime.py; RF algorithms remain in the
required Rust/C suite rather than being replaced with scripted detector results.
"""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile

R=Path(__file__).resolve().parents[1]
F=R/'firmware-src/main/families/c5_c6_c61'
MATRIX=r'''
#include <assert.h>
#include <stdio.h>
#include "scout_navigation.h"
bool cyd_landscape(void) {return false;}
int main(void) {
    for(unsigned rotation=0;rotation<2;rotation++) {
        const bool landscape=rotation!=0;
        const int w=landscape?CYD_H:CYD_W,h=landscape?CYD_W:CYD_H;
        const int button_h=h<150?16:32,menu_y=h-button_h*2-12;
#if CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169
        (void)button_h;
        /* Watch: one main screen. The same three buttons under the window on Home and on live video. */
        for(unsigned page=SCOUT_MENU;page<=SCOUT_SCAN_PAGE;page++) {
            assert(scout_navigation(page,w/6,h-20,landscape)==SCOUT_NAV_SIGNALS);
            assert(scout_navigation(page,w/2,h-20,landscape)==SCOUT_NAV_SIGNAL_LOG);
            assert(scout_navigation(page,5*w/6,h-20,landscape)==SCOUT_NAV_SETTINGS);
        }
        if(!landscape) {
            assert(scout_navigation(SCOUT_MENU,w/2,170,false)==SCOUT_NAV_LIVE_VIDEO);
            assert(scout_navigation(SCOUT_MENU,w/2,50,false)==SCOUT_NAV_SPECTRUM);
            assert(scout_navigation(SCOUT_SCAN_PAGE,w/2,20,false)==SCOUT_NAV_CHANNEL_CENTER);
        }
#else
        assert(scout_navigation(SCOUT_MENU,w/2,menu_y+1,landscape)==SCOUT_NAV_SIGNALS);
        assert(scout_navigation(SCOUT_MENU,8,menu_y+button_h-1,landscape)==SCOUT_NAV_SIGNALS);
        assert(scout_navigation(SCOUT_MENU,w/4,menu_y+button_h+5,landscape)==SCOUT_NAV_SIGNAL_LOG);
        assert(scout_navigation(SCOUT_MENU,3*w/4,menu_y+button_h+5,landscape)==SCOUT_NAV_SETTINGS);
        assert(scout_navigation(SCOUT_MENU,w/2,menu_y+button_h+1,landscape)==SCOUT_NAV_NONE);
#endif
        assert(scout_navigation(SCOUT_MENU,-1,menu_y,landscape)==SCOUT_NAV_NONE);
        assert(scout_navigation(SCOUT_MENU,w,menu_y,landscape)==SCOUT_NAV_NONE);
        assert(scout_navigation(SCOUT_MENU,w/2,h,landscape)==SCOUT_NAV_NONE);
        assert(scout_navigation(SCOUT_SCAN_PAGE,30,20,landscape)==SCOUT_NAV_MENU);
        assert(scout_navigation(SCOUT_REMOTE_ID,30,20,landscape)==SCOUT_NAV_MENU);
        assert(scout_navigation(SCOUT_CONTROL,30,20,landscape)==SCOUT_NAV_MENU);
        assert(scout_navigation(SCOUT_SIGNAL_LOG,30,20,landscape)==SCOUT_NAV_MENU);
        assert(scout_log_scroll(0,30,4,3,1)==3);
        assert(scout_log_scroll(26,30,4,100,1)==26);
        assert(scout_log_scroll(0,0,4,100,1)==0);
    }
    printf("PASS: %dx%d portrait/landscape home, scanner Back, bounds and log scroll\n",CYD_W,CYD_H);
}
'''
with tempfile.TemporaryDirectory(prefix='scout-navigation-') as temp:
    folder=Path(temp)
    cc=shutil.which('cc') or shutil.which('gcc') or shutil.which('clang')
    if not cc:raise SystemExit('Activate a host C compiler')
    includes=[F,R/'firmware-src/tests/scout/stubs',R/'firmware-src/components/cyd_c5/include']
    tests=[('navigation',R/'firmware-src/tests/scout/test_navigation.c',[])]
    matrix=folder/'matrix.c';matrix.write_text(MATRIX)
    for name,define in [('cyd',None),('lcd147','CONFIG_CYD_C5_BOARD_WAVESHARE_LCD147'),('touch169','CONFIG_CYD_C5_BOARD_WAVESHARE_TOUCH169'),('t_display','CONFIG_CYD_C5_BOARD_LILYGO_T_DISPLAY')]:
        tests.append((name,matrix,['-D'+define+'=1'] if define else []))
    for name,source,defines in tests:
        executable=folder/(name+('.exe' if os.name=='nt' else ''))
        subprocess.run([cc,'-std=c11','-O1','-UNDEBUG',*defines,*['-I'+str(p) for p in includes],str(source),'-o',str(executable)],check=True)
        if '--compile-only' not in sys.argv:
            subprocess.run([str(executable)],check=True)
        else:print('PASS: '+name+' navigation compiled (execution not attempted)')
