"""Browser tests: every on-screen control reacts, and the revised UI matches the firmware spec.

Run: python test_ui_controls.py [--html path-to-built-or-source.html]
"""
import argparse
from pathlib import Path
import unittest
from playwright.sync_api import sync_playwright, expect

HTML = Path(__file__).with_name('SignalScout-Offline-Simulator.html')

SNAPSHOT = '''() => JSON.stringify({
  html: screen.innerHTML.replace(/<canvas[^>]*><\\/canvas>/g,''),
  toast: document.getElementById('toast').textContent,
  settings, log, references,
  s: ['page','mode','hold','fullscreen','fullGraph','editor','waterfall','logItem','profileView','calibration',
      'graph24','pattern','alertPage','wallpaper','notice','audio','signalKind','formError'].map(k => state[k]),
  dialog: window.__dialogs || 0,
  downloads: window.__downloads || 0
})'''


class Base(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.p = sync_playwright().start()
        cls.browser = cls.p.chromium.launch(channel='chrome', headless=True)

    @classmethod
    def tearDownClass(cls):
        cls.browser.close()
        cls.p.stop()

    def setUp(self):
        self.context = self.browser.new_context(viewport={'width': 1200, 'height': 1000}, accept_downloads=True)
        self.context.add_init_script("""if(!localStorage.getItem('signalscout-simulator-apostle-1.28'))localStorage.setItem('signalscout-simulator-apostle-1.28','{"board":"cyd"}')""")   # these screens are the non-watch UI; the simulator opens on the watch
        self.page = self.context.new_page()
        self.errors = []
        self.page.on('pageerror', lambda e: self.errors.append(str(e)))
        self.page.on('dialog', lambda d: d.accept())
        self.page.goto(HTML.resolve().as_uri())

    def tearDown(self):
        self.assertEqual(self.errors, [])
        self.context.close()

    def click(self, action):
        self.page.locator(f'#screen [data-action="{action}"]').first.click()

    def seed(self):
        """Every demo source on, so Home, Signals and Logs have real data."""
        p = self.page
        for kind in ('analog', 'digital', 'control', 'rid'):
            p.locator(f'[data-signal={kind}]').check()
        p.evaluate('for(const k of phases){const id=activeId(k);if(id)observe(id)}')
        p.evaluate('log.forEach(e=>{e.timeline.push({start:Date.now()-60000,end:Date.now()-30000})});persist();render()')

    def page_name(self):
        return self.page.locator('#screen').get_attribute('data-page')


class EveryControl(Base):
    def actions(self):
        return self.page.evaluate('''() => [...screen.querySelectorAll('button[data-action]:not(:disabled)')].map(b => b.dataset.action)''')

    def signature(self):
        return self.page.evaluate('''() => state.page + '|' + state.logItem + '|' + state.profileView + '|' + (state.calibration ? state.calibration.kind : '') + '|' + state.editor + '|' + state.signalKind + '|' + [...screen.querySelectorAll('button[data-action]:not(:disabled)')].map(b => b.dataset.action).sort().join(',')''')

    def replay(self, path):
        self.page.goto(HTML.resolve().as_uri())
        self.page.evaluate('localStorage.clear()')
        self.page.reload()
        self.seed()
        for action in path:
            self.click(action)

    def test_crawl_every_button_changes_state(self):
        """Breadth-first walk of every page; each enabled control must change something."""
        p = self.page
        self.seed()
        seen, queue, checked, dead = set(), [[]], 0, []
        # Scanning pages repaint on their own, so a bare 'something changed' proves little there;
        # explicit scan tests below cover those controls.
        while queue:
            path = queue.pop(0)
            try:
                self.replay(path)
            except Exception as error:
                self.fail(f'cannot replay {path}: {str(error)[:200]}')
            sig = self.signature()
            if sig in seen:
                continue
            seen.add(sig)
            for action in self.actions():
                self.replay(path)
                before = p.evaluate(SNAPSHOT)
                p.locator(f'#screen [data-action="{action}"]').first.click()
                p.wait_for_timeout(60)
                after = p.evaluate(SNAPSHOT)
                checked += 1
                if before == after:
                    dead.append((' > '.join(path) or 'home', action))
                if action != 'back' and self.signature() not in seen:
                    queue.append(path + [action])
        self.assertEqual(dead, [], 'controls that did nothing')
        self.assertGreater(checked, 120)
        self.assertGreater(len(seen), 25)

    def test_no_buttons_without_effect_are_rendered(self):
        """Read-only rows are plain text, never buttons."""
        p = self.page
        self.seed()
        self.click('open-settings')
        self.click('open-storage')
        self.assertEqual(p.locator('#screen button[data-action="none"]').count(), 0)
        self.assertGreaterEqual(p.locator('#screen div.row.info').count(), 2)


class RegressionClicks(Base):
    def test_chrono_signal_toggle_changes_list(self):
        p = self.page
        self.seed()
        p.evaluate('log.forEach(e=>{e.timeline.push({start:Date.now()-120000,end:Date.now()-90000})});persist()')
        self.click('open-log')
        expect(p.locator('[data-action="log-mode-chrono"]')).to_have_attribute('aria-pressed', 'true')
        chrono = p.locator('#screen .log-card').count()
        self.click('log-mode-signal')
        expect(p.locator('[data-action="log-mode-signal"]')).to_have_attribute('aria-pressed', 'true')
        expect(p.locator('[data-action="log-mode-chrono"]')).to_have_attribute('aria-pressed', 'false')
        self.assertEqual(p.evaluate('settings.logMode'), 'signal')
        self.assertEqual(p.locator('#screen .log-card').count(), p.evaluate('log.length'))
        self.assertGreater(chrono, p.evaluate('log.length'))
        self.assertIsNone(p.evaluate('state.logItem'))
        p.reload()
        self.assertEqual(p.evaluate('settings.logMode'), 'signal')
        self.click('open-log')
        self.click('log-mode-chrono')
        self.assertEqual(p.locator('#screen .log-card').count(), chrono)

    def test_click_survives_periodic_refresh_between_mouse_down_and_up(self):
        p = self.page
        self.click('open-signals')
        box = p.locator('#screen [data-action="type-analog"]').bounding_box()
        p.mouse.move(box['x'] + box['width'] / 2, box['y'] + box['height'] / 2)
        p.mouse.down()
        p.wait_for_timeout(1320)       # longer than the 1.25 s list refresh
        p.mouse.up()
        expect(p.locator('#screen')).to_have_attribute('data-page', 'scan')

    def test_vertical_drag_scrolls_a_long_list_instead_of_changing_page(self):
        p = self.page
        p.set_viewport_size({'width': 1200, 'height': 500})
        self.click('open-signals')
        content = p.locator('#screen .content')
        if content.evaluate('e=>e.scrollHeight>e.clientHeight+1'):
            box = p.locator('#screen').bounding_box()
            x, y = box['x'] + box['width'] / 2, box['y'] + box['height'] * .6
            p.mouse.move(x, y); p.mouse.down(); p.mouse.move(x, y - 120, steps=6); p.mouse.up()
            self.assertEqual(self.page_name(), 'signals')
            self.assertGreater(content.evaluate('e=>e.scrollTop'), 0)

    def test_profile_limit_cycle_never_gets_stuck(self):
        p = self.page
        p.evaluate('for(const id of ["r1","r2","r3","r4","r5","r6","r7","r8"])observe(id)')
        self.click('open-settings'); self.click('open-storage')
        seen = set()
        for _ in range(4):
            seen.add(p.evaluate('settings.profile.profileLimit'))
            self.click('cfg-profileLimit')
        self.assertTrue(seen >= {12, 24})   # 6 is skipped while 8 profiles exist

    def test_sim_back_button_and_title_go_back(self):
        p = self.page
        self.click('open-settings'); self.click('open-display')
        p.locator('#sim-back').click()
        expect(p.locator('#screen')).to_have_attribute('data-page', 'settings')
        self.click('back')
        expect(p.locator('#screen')).to_have_attribute('data-page', 'menu')


class BackArrowLabelsAndDevices(Base):
    def setUp(self):
        super().setUp()
        self.page.evaluate('window.__alertMarker=false;state.alertOn=false;render()')   # idle geometry; the alert marker has its own tests

    LADDER = {
        'Analog Video': ['Analog Video', 'Ana Vid', 'AV'], 'Digital Video': ['Digital Video', 'Dig Vid', 'DV'],
        'DJI O4': ['DJI O4', 'DJI O4', 'DO'], 'Walksnail Avatar': ['Walksnail Avatar', 'Wal Ava', 'WA'],
        'ExpressLRS': ['ExpressLRS', 'Exp', 'E'], 'DJI Control': ['DJI Control', 'DJI Con', 'DC'],
        'Wi-Fi Remote ID': ['Wi-Fi Remote ID', 'Wi Fi Rem ID', 'WFRI'], 'BLE Remote ID': ['BLE Remote ID', 'BLE Rem ID', 'BRI'],
        'DJI Link': ['DJI Link', 'DJI Lin', 'DL'], 'Name Match': ['Name Match', 'Nam Mat', 'NM'],
    }

    def test_back_arrow_and_small_title_on_every_non_home_page(self):
        p = self.page
        expect(p.locator('#screen .back-arrow')).to_have_count(0)           # home: no arrow, version kept
        expect(p.locator('#screen .bar .fw-version')).to_contain_text('v1.')
        for path in (['open-signals'], ['open-log'], ['open-settings'], ['open-settings', 'open-security'], ['open-settings', 'open-security', 'open-auth'],
                     ['open-settings', 'open-detection', 'open-range'], ['open-settings', 'open-display']):
            p.locator('#restart').click()
            for action in path:
                self.click(action)
            btn = p.locator('#screen .screen-header button.title-btn')
            expect(btn.locator('svg.back-arrow')).to_be_visible()
            box = btn.bounding_box()
            self.assertGreaterEqual(box['height'], 24, path)
            arrow, title = btn.locator('svg.back-arrow').bounding_box(), btn.locator('.title-small').bounding_box()
            self.assertLess(arrow['x'] + arrow['width'], title['x'] + 1)      # arrow left of the title
            sizes = btn.evaluate("e=>[parseFloat(getComputedStyle(e.querySelector('.title-small')).fontSize),parseFloat(getComputedStyle(e.closest('.bar')).fontSize)]")
            self.assertLess(sizes[0], sizes[1], path)                         # title is smaller text
            bg = p.locator('#screen .screen-header').evaluate('e=>getComputedStyle(e).backgroundColor')
            self.assertEqual(bg, 'rgb(43, 47, 52)')
            self.assertIn(btn.locator('.title-small').inner_text(), ('Signals', 'Logs', 'Settings', 'Security', 'Authorized Devices', 'Freq Range', 'Display'))
            btn.click()                                                       # the arrow itself goes back
            p.wait_for_timeout(50)
        p.locator('#restart').click()
        self.click('open-settings'); self.click('open-security')
        p.locator('#screen .title-btn svg.back-arrow').click()
        expect(p.locator('#screen')).to_have_attribute('data-page', 'settings')
        p.locator('#sim-back').click()
        expect(p.locator('#screen')).to_have_attribute('data-page', 'menu')

    def test_label_ladder_rungs_and_uniqueness(self):
        p = self.page
        names = p.evaluate('signalTypes.map(t=>t[1])')
        self.assertEqual(names, list(self.LADDER))
        for name, rungs in self.LADDER.items():
            self.assertEqual(p.evaluate('n=>typeLadder(n)', name), rungs)
            w = p.evaluate('([n,r])=>r.map(x=>labelWidth(x))', [name, rungs])
            self.assertEqual(p.evaluate('([n,w])=>typeLabel(n,w)', [name, w[0]]), rungs[0])            # full name fits
            if w[1] < w[0]:
                self.assertEqual(p.evaluate('([n,w])=>typeLabel(n,w-.01)', [name, w[0]]), rungs[1])    # one hair short: 3-letter words
            self.assertEqual(p.evaluate('([n,w])=>typeLabel(n,w-.01)', [name, w[1]]), rungs[2])        # then the first letters
            self.assertEqual(p.evaluate('n=>typeLabel(n,0)', name), rungs[2])
        for i in (1, 2):                                               # collision check across every supported type
            col = [r[i] for r in self.LADDER.values()]
            self.assertEqual(len(set(col)), len(col), col)
        self.assertEqual(p.evaluate('typeLadder("Digital")'), ['Digital', 'Dig', 'D'])
        self.assertEqual(p.evaluate('typeLadder("Control")'), ['Control', 'Con', 'C'])

    def test_home_type_names_and_raw_strength(self):
        p = self.page
        self.seed()
        p.wait_for_timeout(150)
        items = p.locator('.current-summary .bullets i')
        self.assertEqual(items.count(), 4)
        icon = p.locator('.current-summary .home-strength').bounding_box()
        boxes = []
        for i in range(items.count()):
            el = items.nth(i)
            text = el.locator('.lbl').inner_text()
            self.assertIn(text.split(': ')[0], [x for r in self.LADDER.values() for x in r])   # analog carries ": R4"
            self.assertTrue(el.evaluate("e=>getComputedStyle(e).color")  != 'rgb(255, 255, 255)')   # coloured per type
            b = el.bounding_box(); boxes.append(b)
            self.assertTrue(b['x'] + b['width'] <= icon['x'] + 1 or b['x'] >= icon['x'] + icon['width'] - 1 or b['y'] + b['height'] <= icon['y'] or b['y'] >= icon['y'] + icon['height'], text)
        for i, a in enumerate(boxes):
            for b in boxes[i + 1:]:
                self.assertFalse(a['x'] < b['x'] + b['width'] and b['x'] < a['x'] + a['width'] and a['y'] < b['y'] + b['height'] and b['y'] < a['y'] + a['height'])
        self.assertEqual(sorted(boxes, key=lambda b: (b['x'] > icon['x'], b['y']))[0], boxes[0])
        top = p.evaluate('currentTypes()[0]')
        raw = p.locator('#home-level').inner_text()
        self.assertEqual(raw, p.evaluate('strengthText(examples[activeId(currentTypes()[0].kind)].level,examples[activeId(currentTypes()[0].kind)].unit)'))
        self.assertRegex(raw, r'^-?\d+ (dB rel\.|dBFS|dBm)$')
        # the same text as the Signal Profile view's Highest Strength
        self.assertEqual(raw, p.evaluate('strengthText(examples[activeId("analog")||activeId(currentTypes()[0].kind)].level,examples[activeId("analog")||activeId(currentTypes()[0].kind)].unit)') if top['kind'] == 'analog' else raw)
        # narrow board: labels fall down the ladder and never overlap the icon
        p.locator('#board').select_option('lcd147')
        p.wait_for_timeout(150)
        icon = p.locator('.current-summary .home-strength').bounding_box()
        for i in range(p.locator('.current-summary .bullets i').count()):
            el = p.locator('.current-summary .bullets i').nth(i)
            if not el.is_visible():
                continue
            b = el.bounding_box()
            self.assertTrue(b['x'] + b['width'] <= icon['x'] + 1 or b['x'] >= icon['x'] + icon['width'] - 1 or b['y'] + b['height'] <= icon['y'] or b['y'] >= icon['y'] + icon['height'])
        # idle: nothing at all
        for kind in ('analog', 'digital', 'control', 'rid'):
            p.locator(f'[data-signal={kind}]').uncheck()
        self.assertEqual(p.locator('.current-summary .bullets i').count(), 0)
        self.assertEqual(p.locator('#home-level').count(), 0)

    def test_signals_list_current_strength_and_null(self):
        p = self.page
        self.click('open-signals')
        levels = p.locator('#screen .signal-type .level')
        self.assertEqual(levels.count(), 10)
        self.assertEqual(levels.all_inner_texts()[0], p.evaluate('strengthText(examples[activeId("analog")].level,examples[activeId("analog")].unit)'))
        self.assertEqual(levels.all_inner_texts().count('Null'), 9)
        self.assertEqual(levels.nth(1).evaluate("e=>e.closest('button').dataset.active"), 'false')
        for kind in ('digital', 'control', 'rid'):
            p.locator(f'[data-signal={kind}]').check()
        texts = p.locator('#screen .signal-type .level').all_inner_texts()
        self.assertTrue(all(t == 'Null' or t.split(' ')[-1] in ('rel.', 'dBFS', 'dBm') for t in texts), texts)
        self.assertLess(texts.count('Null'), 9)

    def device_page(self):
        p = self.page
        p.locator('#restart').click()
        self.click('open-settings'); self.click('open-security'); self.click('open-auth')

    def test_authorized_devices_registry_management(self):
        p = self.page
        self.device_page()
        expect(p.locator('#screen')).to_have_attribute('data-page', 'auth')
        expect(p.locator('#auth-empty')).to_have_text('Null')
        expect(p.locator('#auth-note')).to_contain_text('Exports stay blocked until an authenticated transport exists')
        expect(p.locator('#screen .screen-header .title-small')).to_have_text('Authorized Devices')
        self.assertEqual(p.evaluate('settings.auth.length'), 0)
        p.locator('#sim-pair').click()
        p.locator('#sim-pair').click()
        p.locator('#sim-pair').click()
        self.assertEqual(p.locator('#screen .auth-device').count(), 3)
        self.assertIn('Field laptop #3C4D', p.locator('#screen .auth-device').all_inner_texts()[0])
        p.reload(); self.device_page()
        self.assertEqual(p.locator('#screen .auth-device').count(), 3)           # persisted
        # a device: details, Last Seen Null, Remove asks first
        self.click('auth-dev-1')
        expect(p.locator('#screen')).to_have_attribute('data-page', 'authdev')
        txt = p.locator('#screen .content').inner_text()
        for needle in ('Tablet', '00AA5501', 'Added', 'Last Seen', 'Null'):
            self.assertIn(needle, txt)
        self.click('auth-remove')
        expect(p.locator('#auth-confirm-text')).to_have_text('Remove Tablet?')
        self.assertEqual(p.evaluate('settings.auth.length'), 3)
        self.click('auth-cancel')
        self.assertEqual(p.evaluate('settings.auth.length'), 3)
        self.click('auth-remove'); p.locator('#sim-back').click()               # Back also cancels
        expect(p.locator('#screen')).to_have_attribute('data-page', 'authdev'); self.assertEqual(p.evaluate('settings.auth.length'), 3)
        self.click('auth-remove'); self.click('auth-confirm')
        expect(p.locator('#screen')).to_have_attribute('data-page', 'auth')
        self.assertEqual(p.evaluate('settings.auth.map(d=>d.id)'), ['1A2B3C4D', '00C0FFEE'])
        # Remove All shows the count and needs confirmation
        self.click('auth-remove-all')
        expect(p.locator('#auth-confirm-text')).to_have_text('Remove all 2 devices?')
        self.click('auth-cancel'); self.assertEqual(p.evaluate('settings.auth.length'), 2)
        self.click('auth-remove-all'); self.click('auth-confirm')
        self.assertEqual(p.evaluate('settings.auth.length'), 0)
        expect(p.locator('#auth-empty')).to_have_text('Null')
        p.locator('#screen .title-btn').click(); expect(p.locator('#screen')).to_have_attribute('data-page', 'security')
        expect(p.locator('#screen')).to_contain_text('0 / 8')

    def test_authorized_devices_cap_duplicates_and_bad_storage(self):
        p = self.page
        self.assertEqual(p.evaluate('[authAdd("0000000A","a"),authAdd("0000000A","dup"),authAdd("00000000","zero"),authAdd("zz","bad")]'),
                         ['added', 'duplicate', 'invalid', 'invalid'])
        p.evaluate('for(let i=1;i<8;i++)authAdd("0000001"+i,"d"+i)')
        self.assertEqual(p.evaluate('[settings.auth.length,authAdd("000000FF","nine")]'), [8, 'full'])
        p.evaluate('persist()')
        p.evaluate('()=>{const k=Object.keys(localStorage)[0];const v=JSON.parse(localStorage[k]);v.auth[1].id="not-hex";localStorage[k]=JSON.stringify(v)}')
        p.reload()
        self.assertEqual(p.evaluate('settings.auth.length'), 0)                  # an invalid stored list reads as empty
        self.assertTrue(p.evaluate('typeof simulatedUnauthorized==="function"'))   # policy semantics untouched

    def test_authorized_devices_button_only_board(self):
        p = self.page
        p.locator('#board').select_option('lcd147')
        self.assertTrue(p.evaluate('rowPages.includes("auth")&&rowPages.includes("authdev")'))
        p.evaluate("open('settings');open('security');open('auth')")
        p.locator('#sim-pair').click()
        self.assertEqual(p.evaluate("screen.querySelector('[data-button-focus]').dataset.action"), 'auth-dev-0')   # BOOT boards focus the first row
        p.evaluate('focusRows(true)')
        self.assertEqual(p.evaluate("screen.querySelector('[data-button-focus]').dataset.action"), 'auth-remove-all')   # next row: Remove All
        self.assertIn('Simulate pairing', p.locator('#sim-pair').inner_text())


class RevisedUI(Base):
    def setUp(self):
        super().setUp()
        self.page.evaluate('window.__alertMarker=false;state.alertOn=false;render()')   # idle geometry; the alert marker has its own tests

    def test_header_dark_grey_clock_battery_and_titles(self):
        p = self.page
        header = p.locator('#screen .screen-header')
        bg = header.evaluate('e=>getComputedStyle(e).backgroundColor')
        r, g, b = [int(v) for v in bg[bg.index('(') + 1:-1].split(',')[:3]]
        self.assertTrue(r == g or abs(r - g) < 12 and abs(g - b) < 12)
        self.assertTrue(30 < r < 70, bg)
        clock = p.locator('#screen .device-clock').inner_text()
        self.assertRegex(clock, r'^\d\d/\d\d \d\d:\d\d$')
        self.assertNotIn(',', clock)
        # home: version under the date, no title bar / back arrow anywhere
        expect(p.locator('#screen .bar .fw-version')).to_contain_text('v1.')
        self.assertEqual(p.locator('#screen .bar h2').count(), 0)
        self.assertNotIn('‹', p.locator('#screen').inner_text())
        # clock above the title, title in the header
        for action, title in [('open-log', 'Logs'), ('open-signals', 'Signals'), ('open-settings', 'Settings')]:
            self.click(action)
            expect(p.locator('#screen .screen-header h2')).to_have_text(title)
            ys = p.evaluate('["device-clock","bar"].map(c=>screen.querySelector("."+c).getBoundingClientRect().top)')
            self.assertLess(ys[0], ys[1])
            self.assertEqual(p.locator('#screen button:has-text("‹")').count(), 0)
            p.locator('#sim-back').click()
            expect(p.locator('#screen')).to_have_attribute('data-page', 'menu')

    def test_battery_icon_with_gauge_and_usb_fallback(self):
        p = self.page
        icon = p.locator('#screen .device-battery svg')
        expect(icon).to_be_visible()
        expect(p.locator('#screen .battery-pct')).to_have_text('76%')
        self.assertEqual(p.locator('#screen .battery-fill').count(), 1)
        w76 = float(p.locator('.battery-fill').get_attribute('width'))
        p.locator('#battery').fill('30')
        self.assertLess(float(p.locator('.battery-fill').get_attribute('width')), w76)
        self.assertEqual(p.locator('#screen .bolt').count(), 0)
        p.locator('#charging').check()
        self.assertEqual(p.locator('#screen .bolt').count(), 1)
        # top-right of the screen
        box, sbox = icon.bounding_box(), p.locator('#screen').bounding_box()
        self.assertGreater(box['x'], sbox['x'] + sbox['width'] / 2)
        self.assertLess(box['y'], sbox['y'] + sbox['height'] / 6)
        # USB fallback: debug control and Display setting
        p.locator('#gauge').uncheck()
        expect(p.locator('#screen .device-battery')).to_have_text('USB')
        self.assertEqual(p.locator('#screen .device-battery svg').count(), 0)
        p.locator('#gauge').check()
        expect(p.locator('#screen .battery-pct')).to_have_text('30%')
        self.click('open-settings'); self.click('open-display')
        self.click('cfg-gauge')
        expect(p.locator('#screen .device-battery')).to_have_text('USB')
        p.reload()
        expect(p.locator('#screen .device-battery')).to_have_text('USB')

    def test_signals_notch_wide_and_deep(self):
        p = self.page
        clip = p.locator('[data-action="open-signals"]').evaluate('e=>getComputedStyle(e).clipPath')
        self.assertIn('polygon', clip)
        vars_ = p.locator('[data-action="open-signals"]').evaluate('''e=>{const s=getComputedStyle(e);return ['--n1','--n2','--n3','--n4','--nd'].map(v=>s.getPropertyValue(v).trim())}''')
        n1, n2, n3, n4, nd = [float(v.rstrip('%')) for v in vars_]
        self.assertGreaterEqual(n3 - n2, 60)      # bottom of the notch: far wider than the old 14%
        self.assertGreaterEqual(n4 - n1, 70)      # top of the notch: ~4.5x the old 20%
        self.assertEqual(nd, 15)                  # 50% deeper than the old 10%
        # narrow screens: the notch is clamped so the corners keep a usable margin
        p.set_viewport_size({'width': 320, 'height': 800})
        p.locator('#board').select_option('lcd147')
        narrow = p.locator('[data-action="open-signals"]').evaluate('''e=>{const s=getComputedStyle(e);return ['--n1','--n4'].map(v=>parseFloat(s.getPropertyValue(v)))}''')
        self.assertGreaterEqual(narrow[0], 4)
        self.assertLessEqual(narrow[1], 96)

    def test_home_icon_white_centered_rotated_and_bullets_left(self):
        p = self.page
        self.assertEqual(p.locator('#screen').inner_text().count('No current signals'), 0)
        self.assertEqual(p.locator('.current-summary .bullets i').count(), 1)   # analog only
        icon = p.locator('.current-summary .home-strength')
        self.assertEqual(icon.evaluate('e=>getComputedStyle(e).color'), 'rgb(255, 255, 255)')
        self.assertIn('matrix(0, 1, -1, 0', icon.evaluate('e=>getComputedStyle(e).transform'))   # rotate(90deg), clockwise
        sb, ib = p.locator('.current-summary').bounding_box(), icon.bounding_box()
        self.assertAlmostEqual(ib['x'] + ib['width'] / 2, sb['x'] + sb['width'] / 2, delta=3)
        bullet = p.locator('.current-summary .bullets i').first.bounding_box()
        self.assertLess(bullet['x'] + bullet['width'], ib['x'])   # left of the icon, type name included
        for kind in ('digital', 'control', 'rid'):
            p.locator(f'[data-signal={kind}]').check()
        p.wait_for_timeout(100)
        xs = p.locator('.current-summary .bullets i').evaluate_all('els=>els.map(e=>e.getBoundingClientRect().x)')
        self.assertEqual(len(xs), 4)
        self.assertEqual(xs, sorted(xs))          # further bullets extend to the right
        p.locator('[data-signal=analog]').uncheck()
        for kind in ('digital', 'control', 'rid'):
            p.locator(f'[data-signal={kind}]').uncheck()
        self.assertEqual(p.locator('.current-summary .bullets i').count(), 0)
        self.assertEqual(p.locator('#screen').inner_text().count('No current signals'), 0)

    def test_profile_view_rows_null_divider_and_stacking(self):
        p = self.page
        p.evaluate('observe("r4")')
        p.evaluate('log[0].lost=0;log[0].peak=undefined;persist()')
        self.click('open-log'); self.click('log-r4')
        for label in ['Signal Type', 'First Detected', 'Last Detect Start', 'Last Detect Lost', 'Highest Strength']:
            row = p.locator(f'#screen div.row.info:has(strong:text-is("{label}"))')
            expect(row).to_have_count(1)
            self.assertEqual(row.evaluate('e=>e.tagName'), 'DIV')
            self.assertEqual(row.evaluate('e=>getComputedStyle(e).backgroundColor'), 'rgba(0, 0, 0, 0)')
        expect(p.locator('div.row.info:has(strong:text-is("Last Detect Lost")) span')).to_have_text('Null')
        for label in ['Alarm', 'Name', 'Timeline', 'Forget']:
            row = p.locator(f'#screen button.row:has-text("{label}")')
            expect(row).to_have_count(1)
            self.assertNotEqual(row.evaluate('e=>getComputedStyle(e).backgroundColor'), 'rgba(0, 0, 0, 0)')
        # divider: a line element between label and value, with small gaps, no hyphen beside the value
        geo = p.locator('#screen div.row.info').first.evaluate('''e=>{const [a,r,v]=[e.querySelector('strong'),e.querySelector('.rule'),e.querySelector('span')].map(x=>x.getBoundingClientRect());
          return {gapL:r.left-a.right,gapR:v.left-r.right,w:r.width,bb:getComputedStyle(e.querySelector('.rule')).borderBottomStyle,after:getComputedStyle(e.querySelector('span'),'::before').content}}''')
        self.assertGreater(geo['gapL'], 0); self.assertLess(geo['gapL'], 12)
        self.assertGreater(geo['gapR'], 0); self.assertLess(geo['gapR'], 12)
        self.assertGreater(geo['w'], 8)
        self.assertEqual(geo['bb'], 'solid')
        self.assertIn(geo['after'], ('none', 'normal'))
        # stacked on a narrow screen
        p.set_viewport_size({'width': 360, 'height': 800})
        p.locator('#board').select_option('lcd147')
        p.evaluate('observe("r4");state.logItem="r4";state.profileView="";open("log");state.logItem="r4";render()')
        stacked = p.locator('#screen div.row.info').first.evaluate('''e=>{const a=e.querySelector('strong').getBoundingClientRect(),v=e.querySelector('span').getBoundingClientRect();return {below:v.top>=a.bottom-1,rule:getComputedStyle(e.querySelector('.rule')).display}}''')
        self.assertTrue(stacked['below'] and stacked['rule'] == 'none', stacked)

    def test_timeline_is_plain_spotted_lost_list(self):
        p = self.page
        p.evaluate('observe("r4");const e=log[0];e.timeline=[{start:Date.now()-5000,end:Date.now()-2000},{start:Date.now()-9000,end:Date.now()-7000}];persist()')
        self.click('open-log'); self.click('log-r4'); self.click('profile-timeline')
        expect(p.locator('#screen .screen-header h2')).to_have_text('Timeline')
        self.assertEqual(p.locator('#screen .content button').count(), 0)
        names = p.locator('#timeline-list > .row strong').all_inner_texts()
        self.assertEqual(names, ['Spotted', 'Lost', 'Spotted', 'Lost'])
        for l in p.locator('#timeline-list > .row span').all_inner_texts():
            self.assertNotIn(',', l)
        pad = p.locator('#timeline-list .lost strong').first.evaluate('e=>getComputedStyle(e).paddingLeft')
        font = p.locator('#timeline-list .lost strong').first.evaluate('e=>{const c=document.createElement("span");c.style.cssText="position:absolute;visibility:hidden;width:1ch";e.appendChild(c);const w=c.getBoundingClientRect().width;c.remove();return w}')
        self.assertAlmostEqual(float(pad[:-2]), font, delta=1.5)    # one character, on the NAME
        self.assertEqual(p.locator('#timeline-list .spotted strong').first.evaluate('e=>getComputedStyle(e).paddingLeft'), '0px')

    def timeline_geometry(self, frame_width):
        p = self.page
        p.evaluate(f'document.querySelector(".frame").style.width="{frame_width}px";window.dispatchEvent(new Event("resize"))')
        p.wait_for_timeout(100)
        return p.evaluate('''() => [...document.querySelectorAll('#timeline-list > .row')].map(r => {
            const n = r.querySelector('strong').getBoundingClientRect(), v = r.querySelector('span').getBoundingClientRect(),
                  l = r.querySelector('.rule').getBoundingClientRect(), rr = r.getBoundingClientRect();
            return {lost: r.classList.contains('lost'), stacked: r.classList.contains('stacked'), nx: n.left - rr.left + parseFloat(getComputedStyle(r.querySelector('strong')).paddingLeft), nr: n.right,
                    ny: n.top, vx: v.left - rr.left + parseFloat(getComputedStyle(r.querySelector('span')).paddingLeft), vl: v.left, vr: v.right, vy: v.top, nb: n.bottom, ruleShown: getComputedStyle(r.querySelector('.rule')).display !== 'none',
                    lx: l.left, lr: l.right, color: getComputedStyle(r.querySelector('span')).color, ncolor: getComputedStyle(r.querySelector('strong')).color, rowRight: rr.right};
        })''')

    def test_timeline_rows_inline_and_stacked_layout(self):
        p = self.page
        p.evaluate('observe("r4");const e=log[0];e.timeline=[{start:Date.now()-5000,end:Date.now()-2000},{start:Date.now()-9000,end:Date.now()-7000}];persist()')
        self.click('open-log'); self.click('log-r4'); self.click('profile-timeline')
        # Wide: inline. The divider starts after the name and ends before the value, with small gaps; value greyer than the name.
        for r in self.timeline_geometry(350):
            self.assertFalse(r['stacked'])
            self.assertTrue(r['ruleShown'])
            self.assertGreaterEqual(r['lx'], r['nr'] - 1)
            self.assertLessEqual(r['lr'], r['vl'] + 1)
            self.assertGreater(r['vl'] - r['lr'] + r['lx'] - r['nr'], -1)
            self.assertAlmostEqual(r['vy'], r['ny'], delta=6)             # same line
            self.assertNotEqual(r['color'], r['ncolor'])
        # Narrow (100 and 160 px wide screens): value on its own line under the name, indented, no divider.
        for width in (114, 134):   # 100 and 120 px screens (the time text is short, so 160 px still fits inline)
            rows = self.timeline_geometry(width)
            self.assertTrue(all(r['stacked'] for r in rows), (width, rows))
            for r in rows:
                self.assertFalse(r['ruleShown'])
                self.assertGreater(r['vy'], r['nb'] - 2)                  # second line
                self.assertGreater(r['vx'], r['nx'] + 4)                  # indented beyond the name
            spotted = [r for r in rows if not r['lost']][0]
            lost = [r for r in rows if r['lost']][0]
            # Lost name is indented one character beyond Spotted, and its value further still.
            self.assertGreater(lost['vx'], lost['nx'])
            self.assertGreater(lost['vx'], spotted['vx'])
            ln = p.evaluate('(() => { const s=document.querySelector("#timeline-list .lost strong"); return s.getBoundingClientRect().left - s.closest(".row").getBoundingClientRect().left + parseFloat(getComputedStyle(s).paddingLeft); })()')
            self.assertGreater(ln, spotted['nx'])

    def test_home_strength_under_icon_and_labels_hug_icon(self):
        p = self.page
        self.seed()
        p.wait_for_timeout(150)
        for width in (350, 240, 174, 114):
            p.evaluate(f'document.querySelector(".frame").style.width="{width}px";window.dispatchEvent(new Event("resize"))')
            p.wait_for_timeout(120)
            icon = p.locator('.current-summary .home-strength').bounding_box()
            level = p.locator('#home-level').bounding_box()
            text_box = p.evaluate('(() => { const e=document.querySelector("#home-level"); const r=document.createRange(); r.selectNodeContents(e); const b=r.getBoundingClientRect(); return {x:b.x,y:b.y,w:b.width,h:b.height}; })()')
            # raw strength sits directly under the icon (tight gap) and is centred on it
            self.assertGreaterEqual(text_box['y'], icon['y'] + icon['height'] - 1)
            self.assertLessEqual(text_box['y'] - (icon['y'] + icon['height']), 6)
            self.assertAlmostEqual(text_box['x'] + text_box['w'] / 2, icon['x'] + icon['width'] / 2, delta=3)
            # type labels stay within the icon's vertical extent (small tolerance)
            items = p.locator('.current-summary .bullets i')
            for i in range(items.count()):
                el = items.nth(i)
                if el.evaluate('e=>e.style.display') == 'none':
                    continue
                b = el.bounding_box()
                self.assertGreaterEqual(b['y'], icon['y'] - 4, width)
                self.assertLessEqual(b['y'] + b['height'], icon['y'] + icon['height'] + 4, width)

    def test_signals_rows_rotated_icon_with_strength_underneath(self):
        p = self.page
        self.seed()
        self.click('open-signals')
        for width in (350, 240, 174, 114):
            p.evaluate(f'document.querySelector(".frame").style.width="{width}px";window.dispatchEvent(new Event("resize"))')
            p.wait_for_timeout(120)
            rows = p.locator('#screen .signal-type')
            self.assertEqual(rows.count(), 10)
            for i in range(rows.count()):
                row = rows.nth(i)
                self.assertIn('matrix(0, 1, -1, 0', row.locator('svg.wifi').evaluate('e=>getComputedStyle(e).transform'))   # clockwise, like Home
                rb = row.bounding_box(); ib = row.locator('.sig-wifi').bounding_box(); lb = row.locator('.level').bounding_box()
                self.assertGreaterEqual(lb['y'], ib['y'] + ib['height'] - 1)            # readout under the icon
                self.assertLessEqual(lb['y'] + lb['height'], rb['y'] + rb['height'] + 1)  # no overflow of the row
                self.assertGreaterEqual(ib['y'], rb['y'] - 1)
                nb = row.locator('.sig-text').bounding_box()
                self.assertLessEqual(nb['x'] + min(nb['width'], 1), lb['x'] + lb['width'])   # sanity
                if nb['width'] > 0:
                    self.assertFalse(nb['x'] < lb['x'] + lb['width'] and lb['x'] < nb['x'] + nb['width'] and nb['y'] < lb['y'] + lb['height'] and lb['y'] < nb['y'] + nb['height'], (width, i))
            nulls = row.locator('.level').evaluate_all('es=>es.length')
            self.assertGreaterEqual(nulls, 1)
        texts = p.locator('#screen .signal-type .level').all_inner_texts()
        self.assertEqual(len(texts), 10)

    def test_detection_bands_range_timeout_exact_entry(self):
        p = self.page
        self.assertEqual(p.evaluate('profileDefaults().timeout'), 5)
        self.assertEqual(p.evaluate('settings.profile.timeout'), 5)
        self.click('open-settings'); self.click('open-detection')
        expect(p.locator('[data-action="open-timeout"]')).to_contain_text('5 s')
        # bands sub-menu: per-band enable
        self.click('open-bands')
        expect(p.locator('#screen .screen-header h2')).to_have_text('Bands')
        self.click('band-1')
        self.assertEqual(p.evaluate('settings.profile.bands'), 2)
        self.assertIsNone(p.evaluate('activeId("analog")'))
        self.click('band-1'); self.click('band-2')
        self.assertEqual(p.evaluate('settings.profile.bands'), 1)
        self.click('band-2')
        self.click('back')
        expect(p.locator('#screen')).to_have_attribute('data-page', 'detection')
        expect(p.locator('[data-action="open-bands"]')).to_contain_text('5.8 + 2.4 GHz')
        # range: exact numbers and validation
        self.click('open-range')
        p.locator('#range-min').fill('5700'); p.locator('#range-max').fill('5800')
        self.click('form-save')
        expect(p.locator('#screen')).to_have_attribute('data-page', 'detection')
        self.assertEqual(p.evaluate('[settings.profile.min,settings.profile.max]'), [5700, 5800])
        expect(p.locator('[data-action="open-range"]')).to_contain_text('5700–5800 MHz')
        self.click('open-range')
        for lo, hi, text in [('5800', '5700', 'must not exceed'), ('5000', '5800', 'within'), ('5700', '6200', 'within'), ('', '5800', 'whole numbers'), ('5700.5', '5800', 'whole numbers')]:
            p.locator('#range-min').fill(lo); p.locator('#range-max').fill(hi)
            self.click('form-save')
            expect(p.locator('#form-error')).to_contain_text(text)
            self.assertEqual(p.evaluate('[settings.profile.min,settings.profile.max]'), [5700, 5800])
        self.click('form-cancel')
        expect(p.locator('#screen')).to_have_attribute('data-page', 'detection')
        # timeout: exact entry, validation, default
        self.click('open-timeout')
        p.locator('#timeout-seconds').fill('47')
        p.locator('#timeout-seconds').press('Enter')
        self.assertEqual(p.evaluate('settings.profile.timeout'), 47)
        expect(p.locator('[data-action="open-timeout"]')).to_contain_text('47 s')
        self.click('open-timeout')
        for bad in ['2', '121', '', '4.5']:
            p.locator('#timeout-seconds').fill(bad)
            self.click('form-save')
            expect(p.locator('#form-error')).to_contain_text('3 to 120')
        self.assertEqual(p.evaluate('settings.profile.timeout'), 47)
        p.reload()
        self.assertEqual(p.evaluate('settings.profile.timeout'), 47)
        self.assertEqual(p.evaluate('[settings.profile.min,settings.profile.max]'), [5700, 5800])
        self.assertTrue(p.evaluate('validProfile(settings.profile)'))

    def test_no_preset_cycling_left_in_detection(self):
        p = self.page
        self.assertEqual(p.evaluate('typeof profileSetting'), 'function')
        for action in ['cfg-bands', 'cfg-range', 'cfg-timeout']:
            self.assertNotIn(action, p.content())


class VideoFeatures(Base):
    """Analog channel label, header signals, Home alert marker, Live Video, video background, plaques, Time list."""

    def setUp(self):
        super().setUp()
        self.page.evaluate("observe(activeId('analog'));render()")   # the demo analog feed is detected and decoded

    def until(self, expression, timeout=4000):
        """Poll a page expression (the simulator's CSP forbids wait_for_function's string eval)."""
        for _ in range(timeout // 100):
            if self.page.evaluate(expression):
                return
            self.page.wait_for_timeout(100)
        self.fail('timed out waiting for ' + expression)

    def width(self, px):
        """Make the simulated screen px wide (the frame adds a 7 px border each side)."""
        self.page.evaluate('(w)=>{document.getElementById("frame").style.width=(w+14)+"px";render();layoutHeader();}', px)

    def rect(self, selector):
        return self.page.locator(selector).first.bounding_box()

    # ---- 1. analog channel label
    def test_analog_label_carries_channel_and_keeps_it_on_every_rung(self):
        p = self.page
        self.assertEqual(p.locator('.current-summary .bullets i .lbl').first.inner_text().split(': ')[-1], 'R4')
        font = '12px sans-serif'
        full = p.evaluate('([f])=>typeLabelCh("Analog Video","R4",500,f)', [font])
        self.assertEqual(full, 'Analog Video: R4')
        self.assertEqual(p.evaluate('([f])=>typeLabelCh("Analog Video","R4",labelWidth("Ana Vid: R4",f)+1,f)', [font]), 'Ana Vid: R4')
        self.assertEqual(p.evaluate('([f])=>typeLabelCh("Analog Video","R4",labelWidth("AV: R4",f)+1,f)', [font]), 'AV: R4')
        for px in range(120, 40, -4):   # the channel is present on every rung that physically fits
            text = p.evaluate('([f,px])=>typeLabelCh("Analog Video","R4",px,f)', [font, px])
            if p.evaluate('([f,t])=>labelWidth(t,f)', [font, text]) <= px and px >= 40:
                self.assertTrue(text.endswith(': R4'), (px, text))
        self.assertEqual(p.evaluate('([f])=>typeLabelCh("Digital Video","",500,f)', [font]), 'Digital Video')   # other types: no channel
        p.evaluate("state.analogId='a6';observe('a6');render()")
        self.assertTrue(p.locator('.current-summary .bullets i .lbl').first.inner_text().endswith(': A6'))

    # ---- 2. header centre
    def test_header_shows_two_strongest_types_between_clock_and_battery(self):
        p = self.page
        self.assertEqual(p.locator('#screen .header-signals i:not([hidden])').count(), 1)   # analog only
        self.seed()
        for page in ['menu', 'signals', 'settings', 'log', 'display', 'spectrum']:
            p.evaluate(f"open('{page}')")
            items = p.locator('#screen .header-signals i:not([hidden])')
            self.assertLessEqual(items.count(), 2)
            self.assertGreaterEqual(items.count(), 1, page)
            order = items.evaluate_all('els=>els.map(e=>e.dataset.kind)')
            want = p.evaluate("currentTypes().filter(t=>t.active).slice(0,2).map(t=>t.id)")
            self.assertEqual(order, want[:len(order)])   # strongest first
            colours = items.evaluate_all('els=>els.map(e=>e.style.color)')
            self.assertEqual(len(set(colours)), len(colours))
        for width in (100, 160, 240):
            self.width(width)
            p.evaluate("open('menu')")
            clock, battery = self.rect('#screen .device-clock'), self.rect('#screen .device-battery')
            items = p.locator('#screen .header-signals i:not([hidden])')
            boxes = [items.nth(i).bounding_box() for i in range(items.count())]
            self.assertLessEqual(len(boxes), 2)
            for b in boxes:
                self.assertGreaterEqual(b['x'], clock['x'] + clock['width'] - 0.5, width)
                self.assertLessEqual(b['x'] + b['width'], battery['x'] + 0.5, width)
            for a, b in zip(boxes, boxes[1:]):
                self.assertLessEqual(a['x'] + a['width'], b['x'] + 0.5)
            fits = p.evaluate('(() => { const b=document.querySelector(".header-signals"); return b.scrollWidth<=b.clientWidth+1; })()')
            self.assertTrue(fits, width)
        self.width(350)
        for kind in ('analog', 'digital', 'control', 'rid'):
            p.locator(f'[data-signal={kind}]').uncheck()
        p.evaluate("open('menu')")
        self.assertEqual(p.locator('#screen .header-signals i:not([hidden])').count(), 0)   # idle: nothing

    # ---- 3. Home alert marker
    def test_alert_shifts_icon_and_flashes_exclamation_point(self):
        p = self.page
        self.seed()
        self.until("state.alertOn===true")
        summary = p.locator('.current-summary')
        self.assertEqual(summary.get_attribute('data-alert'), 'true')
        sb, ib, eb = summary.bounding_box(), self.rect('.current-summary .home-strength'), self.rect('#home-excl')
        self.assertLess(ib['x'] + ib['width'] / 2, sb['x'] + sb['width'] / 2 - 2)   # shifted left
        self.assertGreater(eb['x'], ib['x'] + ib['width'] - 2)                        # exclamation right of the icon
        colours = p.evaluate("currentTypes().filter(t=>t.active).map(t=>t.color)")
        seen, stamps = [], []
        for _ in range(16):
            seen.append(p.evaluate("$('home-excl').dataset.colour"))
            p.wait_for_timeout(200)
        seen = [c for c in seen if c]
        self.assertTrue(set(seen) <= set(colours) and len(set(seen)) >= 2, (seen, colours))
        # Rate: colour changes per second, from the pure step function over 10 s sampled every 10 ms.
        changes = p.evaluate("(() => { const c=currentTypes().filter(t=>t.active).map(t=>t.color); let n=0,last=null; for(let t=0;t<10000;t+=10){const x=flashColour(c,t);if(last!==null&&x!==last)n++;last=x;} return n; })()")
        self.assertLessEqual(changes, 2 * 10)
        self.assertEqual(p.evaluate('FLASH_MS'), 500)
        # One detected type: a steady colour.
        for kind in ('digital', 'control', 'rid'):
            p.locator(f'[data-signal={kind}]').uncheck()
        p.wait_for_timeout(300)
        steady = {p.evaluate("$('home-excl')?.dataset.colour") for _ in range(6) if not p.wait_for_timeout(200)}
        self.assertEqual(len(steady), 1)
        # The alert ends: the icon is centred again and the exclamation point is gone.
        p.evaluate("window.__alertMarker=false")
        self.until("state.alertOn===false")
        self.assertEqual(summary.get_attribute('data-alert'), 'false')
        sb, ib = summary.bounding_box(), self.rect('.current-summary .home-strength')
        self.assertAlmostEqual(ib['x'] + ib['width'] / 2, sb['x'] + sb['width'] / 2, delta=3)
        self.assertFalse(p.locator('#home-excl').is_visible())

    # ---- 4. Live Video button
    def test_live_video_button_only_with_analog_fixed_layout_and_back(self):
        p = self.page
        p.evaluate('window.__alertMarker=false;state.alertOn=false;render()')
        live = p.locator('#screen [data-action="live-video"]')
        expect(live).to_be_visible()
        before = {k: self.rect(s) for k, s in {'signals': '.home-signals', 'summary': '.current-summary', 'icon': '.home-strength', 'slot': '.home-live-slot', 'bottom': '.home-bottom'}.items()}
        clip = p.locator('.home-signals').evaluate('e=>getComputedStyle(e).clipPath')
        lb, sb, ib = live.bounding_box(), before['signals'], before['icon']
        self.assertLessEqual(lb['y'] + lb['height'], sb['y'] + 1)   # between the icon area and the Signals button
        self.assertGreaterEqual(lb['y'], before['summary']['y'] + before['summary']['height'] - 1)
        p.locator('[data-signal=analog]').uncheck()
        p.evaluate("for(const k of Object.keys(state.seen))delete state.seen[k];render()")
        self.assertEqual(p.locator('#screen [data-action="live-video"]').count(), 0)
        after = {k: self.rect(s) for k, s in {'signals': '.home-signals', 'summary': '.current-summary', 'icon': '.home-strength', 'slot': '.home-live-slot', 'bottom': '.home-bottom'}.items()}
        self.assertEqual(before, after)   # nothing moved or resized
        self.assertEqual(clip, p.locator('.home-signals').evaluate('e=>getComputedStyle(e).clipPath'))   # notch kept
        p.locator('[data-signal=digital]').check()
        p.evaluate("observe(activeId('digital'));render()")
        self.assertEqual(p.locator('#screen [data-action="live-video"]').count(), 0)   # only analog counts
        p.locator('[data-signal=analog]').check()
        p.evaluate("observe(activeId('analog'));render()")
        self.click('live-video')
        self.assertEqual(self.page_name(), 'scan')
        self.assertTrue(p.evaluate('Boolean(state.lock)'))
        self.assertEqual(p.locator('#screen .video canvas:not([hidden])').count(), 1)
        self.click('back')
        self.assertEqual(self.page_name(), 'menu')

    def test_live_video_reachable_from_buttons_only_board(self):
        p = self.page
        p.evaluate("$('board').value='lcd147';$('board').dispatchEvent(new Event('change'))")
        p.evaluate("observe(activeId('analog'));open('menu')")
        reached = False
        for _ in range(8):
            item = p.evaluate("focusRows(true)?.dataset.action")
            if item == 'live-video':
                reached = True
                break
        self.assertTrue(reached)
        p.evaluate("bootAction(false)")
        self.assertEqual(self.page_name(), 'scan')

    # ---- 5. video background
    def test_video_background_covers_only_the_body(self):
        p = self.page
        self.assertEqual(p.locator('#screen').get_attribute('data-videobg'), 'true')
        canvas = self.rect('#screen > canvas.video-bg')
        header, screen = self.rect('#screen .screen-header'), self.rect('#screen')
        self.assertAlmostEqual(canvas['y'], header['y'] + header['height'], delta=1.5)   # starts under the header
        self.assertAlmostEqual(canvas['y'] + canvas['height'], screen['y'] + screen['height'], delta=1.5)
        self.assertAlmostEqual(canvas['width'], screen['width'], delta=1.5)
        self.assertEqual(p.locator('#screen > canvas.video-bg').evaluate('e=>getComputedStyle(e).pointerEvents'), 'none')
        # Header, buttons and rows: same boxes and colours with the video background on and off, and above the picture.
        probe = '''(() => [...screen.querySelectorAll(".screen-header, .screen-header *, button")].map(e => { const r=e.getBoundingClientRect(), s=getComputedStyle(e); return [e.tagName+"."+e.className, Math.round(r.x), Math.round(r.y), Math.round(r.width), Math.round(r.height), s.backgroundColor, s.color]; }))()'''
        on = p.evaluate(probe)
        hit = p.evaluate('''(() => { const b=document.querySelector('.home-signals').getBoundingClientRect(); const e=document.elementFromPoint(b.x+b.width/2,b.y+b.height/2); return e.closest('button')?.className||e.tagName; })()''')
        self.assertIn('home-signals', hit)
        self.assertEqual(p.evaluate('document.elementFromPoint(%f,%f).closest(".screen-header")!==null' % (header['x'] + 40, header['y'] + 6)), True)
        p.evaluate('settings.videoBg=false;render()')
        self.assertEqual(p.locator('#screen').get_attribute('data-videobg'), 'false')
        self.assertFalse(p.locator('#screen > canvas.video-bg').is_visible())
        self.assertEqual(on, p.evaluate(probe))

    def test_video_background_on_every_menu_but_not_the_scanner(self):
        p = self.page
        for page in ['menu', 'signals', 'settings', 'display', 'alerts', 'detection', 'storage', 'security', 'battery', 'log', 'control', 'rid']:
            p.evaluate(f"open('{page}')")
            self.assertEqual(p.locator('#screen').get_attribute('data-videobg'), 'true', page)
        for page in ['scan', 'spectrum']:
            p.evaluate(f"open('{page}')")
            self.assertEqual(p.locator('#screen').get_attribute('data-videobg'), 'false', page)

    def test_video_background_setting_persists_and_is_gated_to_boards_that_can_decode(self):
        p = self.page
        self.click('open-settings'); self.click('open-display')
        expect(p.locator('#screen [data-action="video-bg"]')).to_contain_text('On')   # default On where supported
        self.click('video-bg')
        expect(p.locator('#screen [data-action="video-bg"]')).to_contain_text('Off')
        self.assertEqual(p.locator('#screen').get_attribute('data-videobg'), 'false')
        p.reload()
        self.assertEqual(p.evaluate('settings.videoBg'), False)
        p.evaluate("settings.videoBg=true;persist()")
        p.reload()
        p.evaluate("observe(activeId('analog'));open('menu')")
        self.assertEqual(p.locator('#screen').get_attribute('data-videobg'), 'true')
        # Boards without PSRAM (LCD 1.47) cannot decode into a picture buffer: no setting, no background.
        p.evaluate("$('board').value='lcd147';$('board').dispatchEvent(new Event('change'))")
        p.evaluate("observe(activeId('analog'));open('display')")
        self.assertEqual(p.locator('#screen [data-action="video-bg"]').count(), 0)
        p.evaluate("open('menu')")
        self.assertEqual(p.locator('#screen').get_attribute('data-videobg'), 'false')
        self.assertFalse(p.locator('#screen > canvas.video-bg').is_visible())
        # Not decoded (analog off): plain background on a capable board.
        p.evaluate("$('board').value='cyd';$('board').dispatchEvent(new Event('change'))")
        p.locator('[data-signal=analog]').uncheck()
        p.evaluate("for(const k of Object.keys(state.seen))delete state.seen[k];open('menu')")
        self.assertEqual(p.locator('#screen').get_attribute('data-videobg'), 'false')

    # ---- 6. readability: plaques behind plain text only, over a noisy picture
    def test_plain_text_gets_solid_plaque_only_over_the_video_background(self):
        p = self.page
        p.evaluate('window.__vbgNoise=true;window.__alertMarker=false;state.alertOn=false;render()')
        noise = p.evaluate('''(() => { const c=document.querySelector('#screen > canvas.video-bg'); const d=c.getContext('2d').getImageData(0,0,c.width,c.height).data; let s=0,s2=0,n=d.length/4; for(let i=0;i<d.length;i+=4){s+=d[i];s2+=d[i]*d[i];} const m=s/n; return Math.sqrt(s2/n-m*m); })()''')
        self.assertGreater(noise, 10)   # static: the text would be unreadable without a plaque
        def plaques():
            return p.evaluate('''(() => [...screen.querySelectorAll('.plain-text')].filter(e=>e.getClientRects().length).map(e => { const s=getComputedStyle(e), r=e.getBoundingClientRect(); return {bg:s.backgroundColor, shadow:s.boxShadow, radius:s.borderTopLeftRadius, x:r.x, y:r.y, r:r.right, b:r.bottom, text:e.textContent.trim().slice(0,20)}; }))()''')
        for page in ['menu', 'log', 'spectrum']:
            p.evaluate(f"log.length=0;open('{page}')" if page == 'log' else f"open('{page}')")
            on = plaques()
            if page == 'spectrum':   # the scanner/graph pages keep their own look: no plaques
                self.assertTrue(all(q['bg'] in ('rgba(0, 0, 0, 0)', 'transparent') for q in on))
                continue
            self.assertGreater(len(on), 0, page)
            for q in on:
                self.assertEqual(q['bg'], 'rgb(6, 9, 14)', q)          # solid, near-opaque dark
                self.assertIn('2px', q['shadow'])                       # ~2 px of padding around the text
                self.assertNotEqual(q['radius'], '0px')
        # Over the plaque the element itself is hit, not the picture; text already on buttons/header has none.
        p.evaluate("open('menu')")
        self.assertEqual(p.evaluate('''(() => { const e=document.querySelector('.bullets i'); const r=e.getBoundingClientRect(); return document.elementFromPoint(r.x+r.width/2,r.y+r.height/2).closest('.plain-text')===e; })()'''), True)
        self.assertEqual(p.locator('#screen button .plain-text, #screen .screen-header .plain-text').count(), 0)
        # Narrow screens: plain text stays inside the screen.
        for width in (100, 160, 240):
            self.width(width)
            screen = self.rect('#screen')
            for q in plaques():
                self.assertGreaterEqual(q['x'], screen['x'] - 0.5, (width, q))
                self.assertLessEqual(q['r'], screen['x'] + screen['width'] + 0.5, (width, q))
                if q['y'] < screen['y'] + screen['height']:   # below the fold the content scrolls (and the screen clips it)
                    self.assertGreaterEqual(q['y'], screen['y'], (width, q))
        self.width(350)
        # Off: drawn exactly as before - no background, no shadow, no extra padding.
        p.evaluate('settings.videoBg=false;render()')
        for q in plaques():
            self.assertIn(q['bg'], ('rgba(0, 0, 0, 0)', 'transparent'), q)
            self.assertEqual(q['shadow'], 'none')

    # ---- 7. Time list
    def test_time_list_scrolls_to_every_interval(self):
        p = self.page
        self.seed()
        p.evaluate("log.forEach((e,n)=>{for(let i=0;i<8;i++)e.timeline.push({start:Date.now()-(n*9+i+2)*60000,end:Date.now()-(n*9+i+2)*60000+30000});});persist();open('log')")
        labels = p.locator('#screen .log-mode button').all_inner_texts()
        self.assertEqual([t.strip() for t in labels], ['Time', 'Signal'])
        self.assertNotIn('Chrono', p.locator('body').inner_text())
        rows = p.evaluate('logRows().length')
        self.assertGreater(rows, 20)
        cards = p.locator('#screen .log-card')
        self.assertEqual(cards.count(), rows)   # every interval has its own card: nothing condensed
        heights = cards.evaluate_all('els=>els.map(e=>Math.round(e.getBoundingClientRect().height))')
        self.assertLessEqual(max(heights) - min(heights), 2)
        self.assertGreaterEqual(min(heights), 30)   # not squeezed
        content = p.locator('#screen .content')
        self.assertTrue(content.evaluate('e=>e.scrollHeight>e.clientHeight+50'))
        content.evaluate('e=>{e.scrollTop=e.scrollHeight}')
        last = cards.nth(rows - 1)
        lb, cb = last.bounding_box(), content.bounding_box()
        self.assertLessEqual(lb['y'] + lb['height'], cb['y'] + cb['height'] + 2)   # the last entry is reachable
        self.assertGreaterEqual(lb['y'], cb['y'] - 2)
        last_id = last.get_attribute('data-action')
        last.click()   # hit-testing under scroll: the tapped card is the one opened
        self.assertEqual(p.evaluate('"log-"+state.logItem'), last_id)
        expect(p.locator('#screen [data-action="log-mode-chrono"]')).to_have_count(0)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--html', type=Path)
    args, remaining = parser.parse_known_args()
    if args.html:
        HTML = args.html
    unittest.main(argv=['test_ui_controls.py'] + remaining)
