"""Firmware integration contracts; behavioral C harnesses run in hosted CI."""
from pathlib import Path
import unittest
F=Path(__file__).resolve().parents[1]/'firmware-src/main/families/c5_c6_c61'
class Integration(unittest.TestCase):
    def test_scout_row_t_has_one_definition_with_plain(self):
        # Host harnesses stub scout_row_t; the real headers must define it exactly once, with the plain field,
        # or whichever typedef is included first wins and the rest fail to compile.
        import re
        found=[]
        for path in (F.parent.parent.parent).rglob('*'):
            if path.suffix in ('.h','.c','.cpp','.inc') and path.is_file():
                for m in re.finditer(r'typedef\s+struct\s*(?:\w+\s*)?\{([^}]*)\}\s*scout_row_t\s*;',path.read_text(errors='replace')):
                    found.append((path.name,m.group(1)))
        self.assertEqual(1,len(found),found)
        self.assertRegex(found[0][1],r'bool\s+on\s*,\s*plain\s*;')
        self.assertNotIn('SCOUT_ROW_T_DEFINED',''.join(p.read_text(errors='replace') for p in F.glob('*.h')))
    def test_auth_registry_has_no_static_ram(self):
        # The link is at the RF-dump BSS limit: the registry lives on the caller's stack, never in static storage.
        import re
        for name in ('scout_auth_devices.h',):
            for line in (F/name).read_text().splitlines():
                if re.match(r'\s*static\b',line) and '(' not in line.split('=')[0]:self.fail(name+': static data: '+line)
        ui=(F/'scout_profile_ui.h').read_text();st=(F/'scout_profile_storage.h').read_text()
        self.assertNotRegex(ui,r'static\s+scout_auth_t')
        self.assertNotRegex(st,r'static\s+scout_auth_t')
        self.assertIn('auth_dev_v1',st)
    def test_profile_preferences_and_selective_wipes(self):
        s=(F/'scout_signal_log.h').read_text()
        for token in ['scout_log_preferences_t','scout_log_set_name','scout_log_set_alarm','scout_log_forget','scout_log_wipe_names','scout_log_wipe_timelines']:
            self.assertIn(token,s)
        storage=(F/'scout_log_storage.h').read_text()
        self.assertIn('offsetof(scout_log_t, preferences)',storage)
    def test_timeline_buffer_stays_out_of_bss(self):
        # The C5 RF dump guard forbids BSS growth; the timeline row buffer must be transient heap.
        ui=(F/'scout_profile_ui.h').read_text()
        self.assertNotIn('static char stamps',ui)
        self.assertNotIn('static scout_row_t rows',ui)
        self.assertIn('Timeline unavailable: low memory',ui)
    def test_home_navigation_and_profile_alarm_gate(self):
        nav=(F/'scout_navigation.h').read_text()
        self.assertTrue('SCOUT_NAV_SIGNALS' in nav)
        alerts=(F/'scout_alerts.h').read_text()
        self.assertGreaterEqual(alerts.count('scout_log_alarm('),4)
    def test_integrated_firmware_screens(self):
        ui=(F/'cyd_ui.h').read_text()
        for token in ['scout_profiles_input','scout_draw_home','scout_profile_banner','scout_profile_storage_load','scout_profile_settings_draw','scout_new_button']:
            self.assertTrue(token in ui,token)
        header=F/'scout_profile_ui.h'
        self.assertTrue(header.exists())
        s=header.read_text()
        for token in ['Wipe Timelines','Wipe Names','Wipe Everything','Unauthorized connection alarm','Forget','Timeline','Highest Strength','Last Detect Lost','WIPE','scout_log_type_readings','scout_wifi_icon']:
            self.assertTrue(token in s,token)
    def test_refined_signal_closes_previous_type(self):
        s=(F/'cyd_ui.h').read_text()
        self.assertTrue('shown.kind != before.kind || shown.mhz != before.mhz' in s)
    def test_live_type_ranking(self):
        s=(F/'scout_signal_log.h').read_text()
        for token in ['scout_log_live_t','scout_log_type_readings','scout_log_expire','scout_log_strength_percent']:
            self.assertTrue(token in s, token)
    def test_capability_config_and_security_policy(self):
        p=F/'scout_profile_config.h'
        self.assertTrue(p.exists(), 'Missing capability configuration and explicit security policy')
        s=p.read_text()
        for token in ['SCOUT_POLICY_WIPE_TIMELINES','SCOUT_POLICY_WIPE_NAMES','SCOUT_POLICY_ALARM','SCOUT_POLICY_WIPE_EVERYTHING','scout_profile_config_valid','scout_policy_actions','scout_profile_config_defaults']:
            self.assertTrue(token in s,token)
        self.assertIn('policy = 0',s)

    def test_revised_ui_contracts(self):
        ui=(F/'scout_profile_ui.h').read_text(); cy=(F/'cyd_ui.h').read_text()
        self.assertNotIn('"No current signals"',ui)
        self.assertIn('scout_battery_icon',ui); self.assertIn('"USB"',ui)
        self.assertNotIn('scout_back_button(',cy+(F/'scout_alerts.h').read_text())
        self.assertNotIn('SCOUT_TITLE_X',cy+(F/'scout_alerts.h').read_text())
        for token in ['"Spotted"','" Lost"','scout_num_draw','scout_profile_parse_number','scout_wifi_icon_cw']:
            self.assertIn(token,ui+(F/'scout_profile_config.h').read_text(),token)
        self.assertNotIn('c->bands=(c->bands+1)%4',ui)
    def test_large_ui_state_stays_out_of_bss(self):
        # Hosted link guard: these were static arrays (1.3 KB, 1.3 KB, 576 B) and now live on the heap.
        sig=(F/'scout_signal_log.h').read_text(); cy=(F/'cyd_ui.h').read_text()
        self.assertIn('static scout_log_live_t *scout_log_live;',sig)
        self.assertNotIn('scout_log_live[SCOUT_LOG_PROFILE_CAP];\nstatic bool',sig)
        self.assertIn('scout_log_row_t *log_rows;',cy)
        self.assertNotIn('scout_log_row_t log_rows[',cy)
        self.assertIn('static scout_rid_entry_t *scout_rid_selected_buf;',cy)
        self.assertNotIn('SCOUT_ALERT_RAM scout_rid_entry_t scout_rid_selected;',cy)
    def test_scout_row_t_literals_have_all_four_initializers(self):
        # CI (GCC 15, -Werror=missing-field-initializers) rejects {name,value,on}: every scout_row_t literal needs
        # name, value, on and plain. Best effort: top-level commas are counted with parentheses, strings and braces skipped.
        import re
        def count(text,i):
            depth=0;n=1;j=i;quote=None;seen=False
            while j<len(text):
                c=text[j]
                if quote:
                    if c=='\\': j+=1
                    elif c==quote: quote=None
                elif c in '"\'': quote=c
                elif c in '({[': depth+=1
                elif c in ')}]':
                    depth-=1
                    if depth==0: return n
                elif c==',' and depth==1: n+=1
                j+=1
            return n
        root=F.parent.parent.parent;bad=[];checked=0
        for path in root.rglob('*'):
            if path.suffix not in ('.h','.c','.cpp','.inc') or not path.is_file(): continue
            text=path.read_text(errors='replace')
            for m in re.finditer(r'\(scout_row_t\)\s*\{|scout_row_t\s+\w+\s*=\s*\{',text):
                checked+=1;n=count(text,m.end()-1)
                if n<4: bad.append((path.name,text.count('\n',0,m.start())+1,n))
            for m in re.finditer(r'scout_row_t\s+\w+\[\]\s*=\s*\{',text):   # arrays of {..} literals
                i=m.end()-1;depth=0
                for j in range(i,len(text)):
                    if text[j]=='{':
                        depth+=1
                        if depth==2:
                            checked+=1;n=count(text,j)
                            if n<4: bad.append((path.name,text.count('\n',0,j)+1,n))
                    elif text[j]=='}':
                        depth-=1
                        if depth==0: break
        self.assertGreater(checked,50)
        self.assertEqual([],bad,'scout_row_t literal with fewer than 4 initializers')
    def test_timeline_defaults_migration_and_chrono_is_derived(self):
        cfg=(F/'scout_profile_config.h').read_text();log=(F/'scout_signal_log.h').read_text();cy=(F/'cyd_ui.h').read_text()
        self.assertIn('#define SCOUT_PROFILE_CONFIG_VERSION 3',cfg)
        self.assertNotIn('.timeline_limit=2',cfg);self.assertNotIn('c.timeline_limit=2',cfg)
        self.assertIn('SCOUT_TIMELINE_LIMIT_DEFAULT 16',cfg);self.assertIn('SCOUT_TIMELINE_LIMIT_LOW_MEMORY 8',cfg)
        # Chrono rows are rebuilt from the interval pool; nothing else may write the row buffer.
        import re
        for path in F.glob('*.h'):
            self.assertIsNone(re.search(r'log_rows\[[^\]]*\](\.\w+)?\s*=[^=]',path.read_text()),path.name+' writes Chrono rows directly')
        self.assertIn('scout_log_build_rows(scout.log_rows',cy)
        for bare in ('scout_log_lost(SCOUT_LOG_ELRS','scout_log_lost(SCOUT_LOG_DJI_CONTROL','scout_log_lost(SCOUT_LOG_ANALOG,scout_current_channel'):
            self.assertNotIn(bare,cy,'receiver hints must use scout_log_lost_timeout so the Detection Timeout is honored')

    def test_no_user_visible_chrono(self):
        """The mode is called Time everywhere a person can read it; SCOUT_LOG_MODE_CHRONO and the saved values stay."""
        import re
        root=F.parent.parent.parent.parent
        literal=re.compile(r'"(?:[^"\\\n]|\\.)*"')
        for path in F.glob('*.h'):
            for m in literal.finditer(path.read_text(errors='replace')):
                self.assertIsNone(re.search('chrono',m.group(0),re.I),f'{path.name}: user-visible string {m.group(0)}')
        cy=(F/'cyd_ui.h').read_text()
        self.assertIn('"Time", chrono ? teal : white',cy);self.assertIn('"Signal", !chrono ? teal : white',cy)
        self.assertIn('SCOUT_LOG_MODE_CHRONO',(F/'scout_signal_log.h').read_text())
        texts=[root/'README.md',*sorted((root/'docs').glob('*.md')),root/'tools/offline-simulator/SignalScout-Offline-Simulator.html',root/'tools/offline-simulator/README.md']
        for path in texts:
            if path.is_file():
                for n,line in enumerate(path.read_text(errors='replace').splitlines(),1):
                    self.assertIsNone(re.search(r'\bChrono(logical)?\b',line),f'{path.name}:{n} still says Chrono')
    def test_video_background_wiring_adds_no_static_data(self):
        import re
        cy=(F/'cyd_ui.h').read_text();vb=(F/'scout_video_bg.h').read_text();pu=(F/'scout_profile_ui.h').read_text();al=(F/'scout_alerts.h').read_text()
        # Static data: none in the new header (functions only); its flags live in the cold LP-SRAM struct.
        data=[l for l in vb.splitlines() if l.startswith('static') and '(' not in l]
        self.assertEqual([],data)
        cold=cy[cy.index('static SCOUT_ALERT_RAM struct {\n    scout_signal_cal_t cal;'):cy.index('} scout_cold;')]
        for field in ('body_colour','header_sig','video_bg_off','flash_step','video_bg_active','alert_on','live_shown'):self.assertIn(field,cold)
        # One text path: cyd_label is routed through scout_label once; no per-screen plaque copies.
        self.assertIn('#define cyd_label(',vb);self.assertEqual(1,vb.count('(cyd_label)('));self.assertEqual(1,vb.count('scout_round(px, py, pw, ph, 3, SCOUT_PLAQUE_COLOUR)'))
        for text in (cy,pu,al):self.assertNotIn('SCOUT_PLAQUE_COLOUR',text)
        self.assertLess(cy.index('#include "scout_video_bg.h"'),cy.index('static void scout_center('))
        # Body fills go through the shared helper; the header banner never does.
        self.assertIn('scout_body_fill(0,height,bg)',pu);self.assertGreaterEqual(pu.count('scout_body_fill(scout_profile_top()'),3)
        self.assertIn('scout_vbg_row(row, 0, width, y + r, bg)',cy);self.assertIn('scout_plaque_row(row',cy)
        self.assertNotIn('scout_body_fill',pu[pu.index('static void scout_profile_banner'):pu.index('static void scout_profile_footer')])
        # Gated to boards with a decoded picture buffer, switchable in Settings > Display, default On (0 = not off).
        self.assertIn('static bool scout_vbg_supported(void) { return sv_picture != NULL; }',vb)
        self.assertIn('if (scout_vbg_supported()) rows[n++] = SCOUT_DISP_VIDEO_BG;',al);self.assertIn('"Video background"',al)
        self.assertIn('scout_alert_save("vbg_off"',al);self.assertIn('nvs_get_u8(nvs, "vbg_off"',al)
        self.assertNotIn('sv_picture =',vb);self.assertNotIn('malloc',vb);self.assertNotIn('heap_caps',vb)
        # The RF/scan path is untouched: the tick runs in the UI step and only reads flags and counters.
        self.assertLess(cy.index('scout_ui_tick(esp_timer_get_time());'),cy.index('scout_page_step(esp_timer_get_time());'))
        # The header banner follows the page step (inside its board guard).
        self.assertRegex(cy,r'scout_page_step\(esp_timer_get_time\(\)\);\n(#if [^\n]*\n)? *scout_profile_banner\(')
        self.assertNotIn('sv_',pu[pu.index('static void scout_ui_tick'):pu.index('static void scout_draw_home')])
    def test_live_video_button_wiring(self):
        cy=(F/'cyd_ui.h').read_text();nav=(F/'scout_navigation.h').read_text();pu=(F/'scout_profile_ui.h').read_text()
        self.assertIn('SCOUT_NAV_LIVE_VIDEO',nav)
        action=cy[cy.index('case SCOUT_NAV_LIVE_VIDEO:'):cy.index('case SCOUT_NAV_SCAN:')]
        self.assertIn('scout_open_video_result(false)',action);self.assertIn('SCOUT_SPECTRUM',action)
        self.assertIn('case SCOUT_NAV_MENU:',cy)   # Back from the analog display returns to Home
        self.assertIn('scout_navigation_action(SCOUT_NAV_LIVE_VIDEO)',pu)   # the BOOT-only path
        self.assertIn('scout_log_row_at(',cy)

if __name__=='__main__': unittest.main()
