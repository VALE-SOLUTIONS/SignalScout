"""Firmware integration contracts; behavioral C harnesses run in hosted CI."""
from pathlib import Path
import unittest
F=Path(__file__).resolve().parents[1]/'firmware-src/main/families/c5_c6_c61'
class Integration(unittest.TestCase):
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
        for token in ['Spotted ',' Lost ','scout_num_draw','scout_profile_parse_number','scout_wifi_icon_cw']:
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

if __name__=='__main__': unittest.main()
