"""Check online/downloaded/offline simulator parity in Chrome, without hardware."""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import tempfile
import threading
from playwright.sync_api import expect, sync_playwright


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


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
                page = context.new_page()
                page.on('pageerror', lambda error:errors.append(str(error)))
                requests = []
                page.on('request', lambda request:requests.append(request.url))
                page.goto(url)
                expect(page.locator('#screen[data-page=menu]')).to_be_visible()
                page.locator('[data-action=view-analog]').click()
                expect(page.locator('#screen')).to_contain_text('R4', timeout=10000)
                page.locator('button[data-action=back]').click()
                page.locator('[data-action=open-settings]').click()
                page.locator('[data-action=orientation]').click()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Landscape')
                page.reload()
                expect(page.locator('#frame')).to_have_attribute('data-orientation','Landscape')
                page.locator('[data-action=open-settings]').click()
                page.locator('[data-action=orientation]').click()
                page.locator('[data-action=back]').click()
                if screenshots:
                    screenshots.mkdir(parents=True, exist_ok=True)
                    page.locator('main').screenshot(path=str(screenshots/(mode+'-simulator.png')))
                page.set_viewport_size({'width':390,'height':844})
                assert page.evaluate('document.documentElement.scrollWidth <= innerWidth')
                if mode=='offline':
                    assert not [url for url in requests if url.startswith(('http:','https:'))], requests
                context.close()
            assert not errors, errors
            browser.close()
    finally:
        server.shutdown()
    print('PASS: both online tools download exact offline files; simulator navigation, saved orientation, mobile layout and fully offline use work')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('site', type=Path)
    parser.add_argument('screenshots', type=Path, nargs='?')
    args = parser.parse_args()
    run(args.site.resolve(), args.screenshots.resolve() if args.screenshots else None)
