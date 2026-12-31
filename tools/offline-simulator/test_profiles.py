"""Browser acceptance for the feature-branch UI (source or built offline HTML)."""
import argparse
from pathlib import Path
import unittest
from playwright.sync_api import sync_playwright, expect

HTML = Path(__file__).with_name('SignalScout-Offline-Simulator.html')

class ProfileUI(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.p = sync_playwright().start()
        cls.browser = cls.p.chromium.launch(channel='chrome', headless=True)

    @classmethod
    def tearDownClass(cls):
        cls.browser.close()
        cls.p.stop()

    def setUp(self):
        self.context = self.browser.new_context(viewport={'width':1200,'height':1000})
        self.page = self.context.new_page()
        self.errors = []
        self.page.on('pageerror', lambda e:self.errors.append(str(e)))
        self.page.goto(HTML.resolve().as_uri())

    def tearDown(self):
        self.assertEqual(self.errors, [])
        self.context.close()

    def click(self, action):
        self.page.locator(f'#screen [data-action="{action}"]').click()

    def test_home_signals_dedicated_scanners(self):
        p=self.page
        expect(p.locator('#screen .device-clock')).to_be_visible()
        expect(p.locator('#screen .device-battery .battery-pct')).to_have_text('76%')
        p.locator('#gauge').uncheck()
        expect(p.locator('#screen .device-battery')).to_have_text('USB')
        p.locator('#gauge').check()
        self.click('open-signals')
        expect(p.locator('[data-type]')).to_have_count(10)
        expect(p.locator('[data-type="analog"]')).to_contain_text('Analog')
        self.click('type-analog')
        expect(p.locator('#screen')).to_have_attribute('data-page','scan')
        self.click('back')
        expect(p.locator('#screen')).to_have_attribute('data-page','signals')
        self.click('type-elrs')
        expect(p.locator('#screen')).to_have_attribute('data-page','control')
        self.click('back')
        self.click('type-ble')
        expect(p.locator('#screen')).to_have_attribute('data-page','rid')

    def test_profile_name_alarm_intervals_and_forget(self):
        p=self.page
        p.evaluate('observe("r4");observe("r4")')
        self.click('open-log')
        self.click('log-r4')
        expect(p.locator('#screen')).to_contain_text('Highest Strength')
        expect(p.locator('[data-action="profile-alarm"]')).to_contain_text('Enabled')
        self.click('profile-name')
        p.locator('#profile-name').fill('My receiver')
        self.click('profile-save')
        expect(p.locator('.profile-title')).to_have_text('My receiver')
        self.click('profile-alarm')
        expect(p.locator('[data-action="profile-alarm"]')).to_contain_text('Muted')
        self.assertEqual(p.evaluate('log[0].timeline.length'),1)
        first=p.evaluate('log[0].timeline[0].start')
        p.evaluate('observe("r4")')
        self.assertEqual(p.evaluate('log[0].timeline[0].start'),first)
        self.click('profile-timeline')
        expect(p.locator('#screen h2')).to_have_text('Timeline')
        self.click('back')
        p.once('dialog',lambda d:d.dismiss())
        self.click('profile-forget')
        self.assertEqual(p.evaluate('log.length'),1)
        p.locator('[data-signal=analog]').uncheck()
        p.once('dialog',lambda d:d.accept())
        self.click('profile-forget')
        self.assertEqual(p.evaluate('log.length'),0)

    def test_nested_settings_security_save_is_not_wipe(self):
        p=self.page
        p.evaluate('observe("r4");log[0].name="Keep me";persist()')
        self.click('open-settings')
        for section in ['Display','Detection','Storage','Security']:
            expect(p.locator('#screen')).to_contain_text(section)
        self.click('open-security')
        expect(p.locator('#screen')).to_contain_text('No authenticated')
        for bit in [1,2,4,8]:
            expect(p.locator(f'[data-action="policy-{bit}"]')).to_contain_text('Off')
        p.once('dialog',lambda d:d.dismiss())
        self.click('policy-1')
        self.assertEqual(p.evaluate('settings.profile.policy'),0)
        p.once('dialog',lambda d:d.accept())
        self.click('policy-1')
        self.assertEqual(p.evaluate('log[0].timeline.length'),1)
        self.assertEqual(p.evaluate('log[0].name'),'Keep me')
        p.locator('[data-signal=analog]').uncheck()
        p.once('dialog',lambda d:d.accept())
        p.locator('#demo-unauthorized').click()
        self.assertEqual(p.evaluate('log[0].timeline.length'),0)
        self.assertEqual(p.evaluate('log[0].name'),'Keep me')
        self.assertTrue(p.evaluate('log[0].alarm'))
        self.click('policy-1')
        p.once('dialog',lambda d:d.accept())
        self.click('policy-2')
        p.evaluate('log[0].timeline=[{start:Date.now(),end:Date.now()}]')
        p.once('dialog',lambda d:d.accept())
        p.locator('#demo-unauthorized').click()
        self.assertEqual(p.evaluate('log[0].name'),'')
        self.assertEqual(p.evaluate('log[0].timeline.length'),1)
        p.reload()
        self.assertEqual(p.evaluate('settings.profile.policy'),2)
        self.click('open-settings')
        p.once('dialog',lambda d:d.dismiss())
        self.click('factory-reset')
        self.assertEqual(p.evaluate('settings.profile.policy'),2)
        p.once('dialog',lambda d:d.accept())
        self.click('factory-reset')
        self.assertEqual(p.evaluate('settings.profile.policy'),0)
        self.assertEqual(p.evaluate('log.length'),0)

    def test_current_ranking_settings_effects_and_limits(self):
        p=self.page
        self.click('open-signals')
        p.locator('[data-signal=control]').check()
        p.locator('#rssi-control').fill('-35')
        expect(p.locator('[data-type]').first).to_have_attribute('data-type','elrs')
        p.locator('#rssi-control').fill('-90')
        expect(p.locator('[data-type]').first).to_have_attribute('data-type','analog')
        p.locator('[data-signal=analog]').uncheck()
        expect(p.locator('[data-type="analog"]')).to_have_attribute('data-active','false')
        expect(p.locator('[data-type]').first).to_have_attribute('data-type','elrs')
        self.click('back')
        self.click('open-settings')
        self.click('open-detection')
        self.click('open-types')
        self.click('enable-control')
        self.assertIsNone(p.evaluate('activeId("control")'))
        self.click('back')
        self.click('open-colours')
        self.click('colour-elrs')
        self.assertEqual(p.evaluate('typeColor("elrs","control")'),'#ffd200')
        self.click('back')
        self.click('open-ignored')
        self.click('cfg-ignore')
        self.click('back')
        self.click('back')
        self.click('open-display')
        self.click('cfg-dim')
        self.assertEqual(p.locator('#screen').evaluate('(e)=>e.style.filter'),'brightness(0.45)')
        self.click('cfg-scheme')
        expect(p.locator('#screen')).to_have_attribute('data-scheme','amber')
        p.reload()
        self.assertTrue(p.evaluate('settings.profile.dim'))
        self.assertEqual(p.evaluate('settings.profile.colours.elrs'),1)
        p.evaluate('settings.profile.profileLimit=6;settings.profile.timelineLimit=2;for(const id of ["r1","r2","r3","r4","r5","r6","r7","r8"])observe(id)')
        self.assertLessEqual(p.evaluate('log.length'),6)
        p.evaluate('for(let n=0;n<60;n++){log[0].timeline.forEach(iv=>iv.end=Date.now());observe(log[0].id)}')
        self.assertLessEqual(p.evaluate('log[0].timeline.length'),2)

    def test_classifications_keys_timeout_and_date_format(self):
        p=self.page
        p.locator('[data-signal=digital]').check()
        p.locator('[data-classification=digital]').select_option('o4')
        self.click('open-signals')
        expect(p.locator('[data-type=o4]')).to_have_attribute('data-active','true')
        self.click('type-o4')
        expect(p.locator('#screen')).to_have_attribute('data-page','scan')
        p.locator('[data-classification=digital]').select_option('avatar')
        p.evaluate('observe("avatar");observe("o4")')
        self.assertEqual(p.evaluate('new Set(log.filter(e=>["o4","avatar"].includes(e.id)).map(e=>e.profileKey)).size'),2)
        p.evaluate('settings.profile.timeout=3')
        self.assertEqual(p.evaluate('profileDefaults().timeout'),5)
        p.locator('[data-signal=digital]').uncheck()
        p.wait_for_timeout(3400)
        self.assertTrue(p.evaluate('log.filter(e=>["o4","avatar"].includes(e.id)).every(e=>e.lost>0)'))
        p.evaluate('observe("r4");state.analogId="a6";observe("a6")')
        self.assertEqual(p.evaluate('log.filter(e=>e.profileKey===profileKey("r4")).length'),1)
        self.assertNotIn('/',p.evaluate('dateTime(Date.now())'))
        self.assertNotEqual(p.evaluate('dateTime(Date.now()-86400000)'),p.evaluate('time(Date.now()-86400000)'))

    def test_narrow_button_navigation_and_scrolling(self):
        p=self.page
        p.locator('#board').select_option('lcd147')
        p.locator('#boot-press').click(delay=900)
        expect(p.locator('#screen')).to_have_attribute('data-page','signals')
        for _ in range(9): p.locator('#boot-press').click(delay=60)
        self.assertGreater(p.locator('#screen .content').evaluate('(e)=>e.scrollTop'),0)
        p.locator('#boot-press').click(delay=2100)
        expect(p.locator('#screen')).to_have_attribute('data-page','menu')
        p.locator('#boot-press').click(delay=60)
        p.locator('#boot-press').click(delay=60)
        p.locator('#boot-press').click(delay=900)
        expect(p.locator('#screen')).to_have_attribute('data-page','settings')
        p.locator('#boot-press').click(delay=900)
        expect(p.locator('#screen')).to_have_attribute('data-page','display')
        p.locator('#boot-press').click(delay=900)
        self.assertTrue(p.evaluate('settings.profile.dim'))
        p.set_viewport_size({'width':390,'height':844})
        self.assertTrue(p.evaluate('document.documentElement.scrollWidth<=innerWidth'))

    def test_security_everything_precedence_and_alarm(self):
        p=self.page
        p.evaluate('observe("r4");log[0].name="Named";settings.profile.policy=15;state.on.analog=false')
        p.once('dialog',lambda d:d.accept())
        p.locator('#demo-unauthorized').click()
        self.assertEqual(p.evaluate('log.length'),0)
        self.assertEqual(p.evaluate('settings.profile.policy'),0)
        expect(p.locator('#toast')).to_contain_text('SIMULATED unauthorized connection alarm')

    def test_reload_preserves_classified_profiles_and_empty_timelines(self):
        p=self.page
        p.locator('[data-signal=digital]').check()
        p.locator('[data-classification=digital]').select_option('o4')
        p.evaluate('observe("o4");log.find(e=>e.id==="o4").name="Named O4";log.find(e=>e.id==="o4").timeline=[];persist()')
        p.reload()
        self.assertEqual(p.evaluate('log.find(e=>e.id==="o4")?.name'),'Named O4')
        self.assertEqual(p.evaluate('log.find(e=>e.id==="o4")?.timeline.length'),0)
        p.evaluate('settings.profile={version:99};persist()')
        p.reload()
        self.assertTrue(p.evaluate('validProfile(settings.profile)'))
        self.assertEqual(p.evaluate('log.find(e=>e.id==="o4")?.name'),'Named O4')

if __name__ == '__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--html',type=Path)
    args,remaining=parser.parse_known_args()
    if args.html: HTML=args.html
    unittest.main(argv=['test_profiles.py']+remaining)
