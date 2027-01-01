"""Check online/downloaded/offline simulator parity in Chrome, without hardware."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import tempfile
import threading
import time
from playwright.sync_api import expect, sync_playwright

AUDIO_METER = '''
window.__outputMeters = [];
const originalConnect = AudioNode.prototype.connect;
AudioNode.prototype.connect = function(target, ...args) {
    if (target instanceof AudioDestinationNode) {
        const meter = this.context.createAnalyser(); meter.fftSize = 1024;
        originalConnect.call(this, meter); originalConnect.call(meter, target);
        window.__outputMeters.push(meter); return target;
    }
    return originalConnect.call(this, target, ...args);
};
window.__captureAudio = () => {
    clearInterval(window.__meterTimer); window.__audioPeak = 0;
    window.__meterTimer = setInterval(() => {
        for (const meter of window.__outputMeters) {
            const samples = new Float32Array(meter.fftSize); meter.getFloatTimeDomainData(samples);
            for (const value of samples) window.__audioPeak = Math.max(window.__audioPeak, Math.abs(value));
        }
    }, 5);
};
'''


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def wait_until(page, predicate, timeout=3000):
    deadline = time.monotonic()+timeout/1000
    while time.monotonic() < deadline:
        if page.evaluate(predicate):
            return
        page.wait_for_timeout(20)
    raise AssertionError('Browser condition not reached: '+predicate)


def run(site, screenshots=None):
    installer_manifest = json.loads((site/'installer-manifest.json').read_text(encoding='utf-8'))
    installer_name = f"SignalScout-{installer_manifest['installerVersion']}-Offline-Flasher.html"
    simulator_name = f"SignalScout-{installer_manifest['installerVersion']}-Offline-Simulator.html"
    server = ThreadingHTTPServer(('127.0.0.1', 0), partial(QuietHandler, directory=str(site)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f'http://127.0.0.1:{server.server_port}'
    try:
        with sync_playwright() as p, tempfile.TemporaryDirectory() as temp:
            browser = p.chromium.launch(channel='chrome', headless=True)
            context = browser.new_context(accept_downloads=True, viewport={'width':1120,'height':1000})
            page = context.new_page()
            errors = []
            page.on('pageerror', lambda error:errors.append(str(error)))
            page.goto(base+'/simulator/')
            expect(page.get_by_role('heading', name='SignalScout Online Simulator')).to_be_visible()
            expect(page.locator('#screen[data-page=menu]')).to_be_visible()
            with page.expect_download() as event:
                page.get_by_role('link', name='Download for offline use', exact=True).click()
            offline = Path(temp)/simulator_name
            event.value.save_as(offline)
            assert offline.read_bytes() == (site/simulator_name).read_bytes()
            # The installer also offers its complete offline file from the same host.
            page.goto(base+'/')
            link = page.locator(f'a[download][href="{installer_name}"]')
            expect(link).to_be_visible()
            with page.expect_download() as event:
                link.click()
            assert Path(event.value.path()).read_bytes() == (site/installer_name).read_bytes()
            for mode, url in [('online',base+'/simulator/'),('offline',offline.as_uri())]:
                context = browser.new_context(viewport={'width':1120,'height':1000}, offline=mode=='offline')
                context.add_init_script(AUDIO_METER)
                page = context.new_page()
                page.on('pageerror', lambda error:errors.append(str(error)))
                requests = []
                page.on('request', lambda request:requests.append(request.url))
                page.goto(url)
                expect(page.locator('#screen[data-page=menu]')).to_be_visible()
                expect(page.locator('header .sub')).to_contain_text('1.30.0')
                expect(page.locator('[data-action=open-signals]')).to_have_text('Signals')
                assert page.locator('[data-action=open-bench]').count()==0
                # Default CYD preview must actually emit samples with clicks still Off.
                page.evaluate('__captureAudio()')
                page.locator('#audio-enable').click()
                wait_until(page, '() => window.__audioPeak > 0.001')
                assert page.evaluate('settings.alerts.clicks === "Off"')
                expect(page.locator('#audio-status')).to_contain_text('Geiger clicks: Off')
                page.locator('#audio-enable').click()
                # Test audio starts output directly, including when saved alerts are muted.
                page.evaluate('settings.muted = true; __captureAudio()')
                page.locator('#audio-test').click()
                wait_until(page, '() => window.__audioPeak > 0.001')
                assert page.evaluate('settings.muted === true')
                page.locator('#audio-enable').click()
                page.evaluate('settings.muted = false')
                page.evaluate('__captureAudio()')
                page.locator('#audio-clicks').click()
                wait_until(page, '() => window.__audioPeak > 0.001')
                assert page.evaluate('settings.alerts.clicks === "On"')
                expect(page.locator('#audio-clicks')).to_be_hidden()
                page.locator('#audio-enable').click()
                # The sweep strip and its full-screen plot belong to the other boards; the watch is checked below.
                page.locator('#board').select_option('cyd')
                page.locator('[data-action=open-signals]').click()
                page.locator('[data-action=type-analog]').click()
                expect(page.locator('button.video')).to_be_enabled(timeout=10000)
                page.locator('button.video').click()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Landscape')
                page.locator('button.video').click()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Portrait')
                page.locator('[data-action=switch-graph]').dblclick()
                expect(page.locator('[data-action=exit-graph]')).to_be_visible()
                page.locator('[data-action=exit-graph]').click()
                page.locator('button[data-action=back]').click()
                expect(page.locator('#screen')).to_have_attribute('data-page','signals')
                page.locator('button[data-action=back]').click()
                page.locator('[data-action=open-settings]').click()
                for label in ('Display','Detection','Storage','Security','WIPE'):
                    expect(page.locator('#screen')).to_contain_text(label)
                if screenshots:
                    screenshots.mkdir(parents=True, exist_ok=True)
                    page.locator('#frame').screenshot(path=str(screenshots/(mode+'-simulator-settings.png')))
                page.locator('[data-action=open-display]').click()
                page.locator('[data-action=opacity]').click()
                expect(page.locator('[data-action=opacity]')).to_contain_text('85%')
                page.locator('[data-action=orientation]').click()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Landscape')
                page.reload()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Landscape')
                page.locator('[data-action=open-settings]').click()
                page.locator('[data-action=open-display]').click()
                expect(page.locator('[data-action=opacity]')).to_contain_text('85%')
                page.locator('[data-action=orientation]').click()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Portrait')
                expect(page.locator('#screen')).to_have_attribute('data-flipped','true')
                page.locator('[data-action=orientation]').click()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Landscape')
                expect(page.locator('#screen')).to_have_attribute('data-flipped','true')
                page.locator('[data-action=orientation]').click()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Portrait')
                expect(page.locator('#screen')).to_have_attribute('data-flipped','false')
                page.locator('[data-action=flip]').click()
                expect(page.locator('#screen')).to_have_attribute('data-flipped','true')
                page.locator('[data-action=flip]').click()
                if screenshots:
                    page.locator('#frame').screenshot(path=str(screenshots/(mode+'-simulator-display.png')))
                page.locator('[data-action=back]').click()
                page.locator('[data-action=back]').click()
                page.locator('#board').select_option('watch')
                expect(page.locator('#screen')).to_contain_text('76%')
                # The watch's one main screen: frequency readout, picture, screenshots, tuner and jamming plate.
                expect(page.locator('#screen.watch')).to_be_visible()
                page.evaluate('open("menu")')
                expect(page.locator('[data-action=edit-channel]')).to_contain_text('Video:', timeout=10000)
                page.locator('#screen [data-action=fullscreen]').click()
                expect(page.locator('.w-shot')).to_have_text('DOUBLE TAP TO SCREENSHOT')
                page.locator('#screen [data-action=fullscreen]').dblclick(delay=40)
                expect(page.locator('#toast')).to_have_text('Screenshot 1 saved')
                expect(page.locator('.w-shot')).to_have_text('NO SD - KEPT ON WATCH')
                page.locator('#screen [data-action=fullscreen]').click()
                expect(page.locator('.w-shot')).to_have_count(0)
                page.locator('[data-action=edit-channel]').click()
                page.locator('[data-action=w-band-F]').click()
                page.locator('[data-action=w-ch-4]').click()
                expect(page.locator('#screen')).to_contain_text('F4 5800 MHz')
                page.locator('[data-action=w-tune]').click()
                page.evaluate('open("menu")')
                page.locator('#jam24').check()
                wait_until(page, '() => $("plate").textContent === "2.4 GHZ JAMMING"')
                page.locator('#jam58').check()
                wait_until(page, '() => $("plate").textContent === "2.4 + 5.8 GHZ JAMMING"')
                page.locator('#jam24').uncheck()
                page.locator('#jam58').uncheck()
                page.locator('#audio-enable').click()
                expect(page.locator('#audio-enable')).to_have_text('Disable demo audio')
                page.evaluate('__captureAudio()')
                wait_until(page, '() => window.__audioPeak > 0.001')
                # Enabling sound after a live signal was already seen re-arms its callout.
                wait_until(page, '() => voiceCache.has("ANALOG")', timeout=5000)
                page.locator('[data-action=open-settings]').click()
                page.locator('[data-action=open-detection]').click()
                page.locator('[data-action=open-alerts]').click()
                expect(page.locator('#screen')).to_contain_text('Vibrate only')
                page.locator('[data-action=w-preset-Quiet]').click()
                assert page.evaluate('settings.alerts.voice === "Off"')
                page.locator('[data-action=w-preset-Normal]').click()
                page.locator('[data-action=w-advanced]').click()
                expect(page.locator('[data-action=alert-voice]')).to_be_visible()
                page.locator('[data-action=alert-repeat]').click()
                page.locator('[data-action=alert-repeat]').click()
                expect(page.locator('[data-action=alert-repeat]')).to_contain_text('Limited')
                page.locator('[data-action=alert-minutes]').click()
                expect(page.locator('[data-action=alert-minutes]')).to_contain_text('2 min')
                page.locator('[data-action=alert-pack]').click()
                expect(page.locator('[data-action=alert-pack]')).to_contain_text('Cricket')
                if screenshots:
                    page.locator('#frame').screenshot(path=str(screenshots/(mode+'-simulator-alerts.png')))
                # As on the watch, a warning sits over the page until tapped away.
                if page.locator('#plate').is_visible():
                    page.locator('#plate').click()
                    expect(page.locator('#plate')).to_be_hidden()
                page.locator('[data-action=alerts-more]').click()
                page.locator('[data-action=test-alerts]').click()
                assert page.evaluate('voiceCache.get("VOICE_TEST").length > 1000 && voicePack.names.length === 28')
                # The main button: screen, mute, Zero.
                page.locator('#boot-press').click(delay=60)
                expect(page.locator('#screen')).to_contain_text('Screen off')
                page.locator('#boot-press').click(delay=60)
                wait_until(page, '() => !state.dark')
                page.locator('#boot-press').dblclick(delay=60)
                expect(page.locator('#toast')).to_have_text('Alerts Muted')
                page.locator('#boot-press').dblclick(delay=60)
                expect(page.locator('#toast')).to_have_text('Alerts On')
                page.locator('#boot-press').click(delay=900)
                expect(page.locator('#toast')).to_have_text('Zeroing...')
                wait_until(page, '() => isFriendly(state.analogId)')
                page.evaluate('state.zeroUntil = performance.now()')
                wait_until(page, '() => state.zeroUntil === 0 && state.friendly.size === 1')
                assert page.evaluate('!alertAllowed("analog", 4)')
                # A new signal still alerts; with both new, the colours take turns.
                page.evaluate('open("menu")')
                page.locator('[data-signal=control]').check()
                wait_until(page, '() => state.said.control', timeout=8000)
                page.locator('[data-signal=control]').uncheck()
                page.locator('#boot-press').click(delay=900)
                expect(page.locator('#toast')).to_have_text('Zero Cleared')
                page.locator('[data-signal=control]').check()
                page.evaluate('() => { window.__colors = new Set(); window.__colorTimer = setInterval(() => __colors.add(document.querySelector("#frame").style.getPropertyValue("--alert-color")), 50); }')
                wait_until(page, '() => __colors.has(colors.analog) && __colors.has(colors.control)', timeout=8000)
                page.evaluate('clearInterval(__colorTimer)')
                page.locator('[data-signal=control]').uncheck()
                muted_before = page.evaluate('settings.muted')
                page.locator('#boot-press').click(delay=60)
                page.locator('#boot-press').click(delay=900)
                assert page.evaluate('settings.muted') == muted_before and not page.evaluate('state.dark')
                page.locator('#power-press').click(delay=60)
                expect(page.locator('#screen')).to_contain_text('Screen off')
                page.wait_for_timeout(1400)
                page.locator('#power-press').click(delay=60)
                page.locator('#power-press').click(delay=900)
                assert page.evaluate('!state.off && !state.dark')
                expect(page.locator('#button-feedback')).to_contain_text('canceled')
                page.locator('#power-press').click(delay=3200)
                expect(page.locator('#screen')).to_contain_text('Powered off')
                expect(page.locator('#guide-screen')).to_contain_text('Press PWR')
                page.locator('#power-press').click(delay=60)
                assert page.evaluate('!state.off && !state.dark')
                expect(page.locator('#screen')).to_have_attribute('data-page','menu')
                if screenshots:
                    page.locator('.device-panel').screenshot(path=str(screenshots/(mode+'-watch-controls.png')))
                page.locator('#battery').fill('5')
                expect(page.locator('#toast')).to_have_text('Battery critical')
                page.locator('#board').select_option('lcd147')
                expect(page.locator('#frame')).to_have_attribute('data-board','lcd147')
                expect(page.locator('#audio-test')).to_be_disabled()
                # The added button is the main one here; BOOT only wakes a dark screen.
                page.locator('#main-press').click(delay=60)
                expect(page.locator('#screen')).to_contain_text('Screen off')
                page.locator('#boot-press').click(delay=60)
                expect(page.locator('#screen')).to_have_attribute('data-page','menu')
                assert page.evaluate('!state.dark')
                page.locator('#boot-press').click(delay=900)
                expect(page.locator('#screen')).to_have_attribute('data-page','signals')
                expect(page.locator('#guide-screen')).to_contain_text('no touch')
                page.locator('#boot-press').click(delay=900)
                expect(page.locator('#screen')).to_have_attribute('data-page','scan')
                expect(page.locator('button.video')).to_be_disabled()
                page.locator('#boot-press').click(delay=900)
                channel_before = page.evaluate('state.tune.channel')
                page.locator('#boot-press').focus()
                page.keyboard.down('Space')
                page.wait_for_timeout(2100)
                page.keyboard.up('Space')
                assert page.evaluate('state.mode === "manual"')
                assert page.evaluate('state.tune.channel') != channel_before
                page.locator('#reset-press').click()
                page.locator('#boot-press').click(delay=2100)
                expect(page.locator('#screen')).to_have_attribute('data-page','settings')
                page.locator('#boot-press').click(delay=900)
                expect(page.locator('#screen')).to_have_attribute('data-page','display')
                page.locator('#boot-press').click(delay=900)
                assert page.evaluate('settings.profile.dim === true')
                if screenshots:
                    page.locator('.device-panel').screenshot(path=str(screenshots/(mode+'-lcd147-controls.png')))
                page.locator('#board').select_option('cyd')
                page.locator('#restart').click()
                expect(page.locator('#guide-title')).to_contain_text('controls')
                assert page.locator('#boot-double').count() == 0
                page.evaluate('scrollTo(0,0)')
                box = page.locator('#screen').bounding_box()
                x, y = box['x']+box['width']/2, box['y']+box['height']/2
                page.mouse.move(x, y)
                page.mouse.down()
                expect(page.locator('#touch-mark')).to_be_visible()
                page.mouse.move(x, y-90, steps=5)
                page.mouse.up()
                expect(page.locator('#screen')).to_have_attribute('data-page','scan')
                page.locator('#reset-press').click()
                page.mouse.move(x, y)
                page.mouse.down()
                page.wait_for_timeout(1600)
                page.mouse.up()
                expect(page.locator('#toast')).to_have_text('Alerts Muted')
                page.locator('#restart').click()
                if screenshots:
                    screenshots.mkdir(parents=True, exist_ok=True)
                    page.locator('main').screenshot(path=str(screenshots/(mode+'-simulator.png')))
                page.set_viewport_size({'width':390,'height':844})
                assert page.evaluate('document.documentElement.scrollWidth <= innerWidth')
                assert page.evaluate('screen.querySelector(".content").scrollHeight <= screen.querySelector(".content").clientHeight+1')
                if screenshots:
                    page.screenshot(path=str(screenshots/(mode+'-mobile-controls.png')), full_page=True)
                if mode=='offline':
                    assert not [url for url in requests if url.startswith(('http:','https:'))], requests
                context.close()
            context = browser.new_context(offline=True)
            page = context.new_page()
            page.add_init_script('localStorage.setItem("fpv-scout-simulator-1.19",JSON.stringify({orientation:"Landscape",rescan:false,startup:"menu"}))')
            page.goto(offline.as_uri())
            expect(page.locator('#frame')).to_have_attribute('data-orientation','Landscape')
            assert page.evaluate('settings.rescan === false')
            page.locator('#boot-press').dblclick(delay=60)
            wait_until(page, '() => JSON.parse(localStorage.getItem("signalscout-simulator-apostle-1.28"))?.muted === true')
            context.close()
            assert not errors, errors
            browser.close()
    finally:
        server.shutdown()
    print('PASS: online/offline downloads and audio; timed BOOT gestures and keyboard holds; power-off/cancel/restart; non-touch actions; contextual guide; touch feedback/swipes; saved settings; mobile fit')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('site', type=Path)
    parser.add_argument('screenshots', type=Path, nargs='?')
    args = parser.parse_args()
    run(args.site.resolve(), args.screenshots.resolve() if args.screenshots else None)
