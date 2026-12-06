"""Browser checks with real board packages and a mock USB transport (never flashes hardware).

Usage: python tools/offline-flasher/test_installer.py <built site directory> [screenshot directory]
Requires Playwright and an installed Chrome browser.
"""
import argparse
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import tempfile
import threading
from playwright.sync_api import expect, sync_playwright

MOCK_TOOLS = '''
export class Transport {
  constructor(port) { this.port = port; }
  async disconnect() {}
  async read() { return Uint8Array.from(window.__backupMD5.match(/../g), b => parseInt(b, 16)); }
}
export class ESPLoader {
  constructor() { this.chip = {CHIP_NAME: 'ESP32-C5'}; this.IS_STUB = true; }
  async main(mode) { window.__connectMode = mode; return 'Mock ESP32-C5'; }
  async getSecurityInfo() { return {parsedFlags: {}, flashCryptCnt: 0}; }
  async detectFlashSize() { return window.__mockFlash; }
  async writeFlash(options) {
    window.__writes = await Promise.all(options.fileArray.map(async image => ({
      address: image.address, size: image.data.length,
      sha256: Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', image.data)), b=>b.toString(16).padStart(2,'0')).join('')
    })));
    if (options.eraseAll !== false) throw new Error('Unexpected whole-flash erase');
    options.fileArray.forEach((image, i) => options.reportProgress(i, image.data.length, image.data.length));
  }
  async readFlash(offset, size, progress) {
    (window.__reads ??= []).push({offset, size});
    const data = new Uint8Array(size);
    window.__backupMD5 = SparkMD5.ArrayBuffer.hash(data.buffer);
    progress(0, size);
    return data;
  }
}
'''
MOCK_SERIAL = '''
window.__mockFlash = '16MB';
const serial = new EventTarget();
serial.requestPort = async () => new EventTarget();
Object.defineProperty(navigator, 'serial', {value:serial, configurable:true});
'''

class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def run(site, screenshots=None):
    source = (site/'index.html').read_text(encoding='utf-8')
    manifest = json.loads(re.search(r'<script id="manifest" type="application/json">(.*?)</script>', source, re.S)[1])
    boards = manifest['boards']
    assert len(boards) == 4
    assert manifest['releaseTag'] == 'v' + manifest['installerVersion']
    server = ThreadingHTTPServer(('127.0.0.1', 0), partial(QuietHandler, directory=str(site)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    base = f'http://127.0.0.1:{server.server_port}'
    def mock_page(raw):
        return re.sub(r'(<script id="esptool-bundle" type="text/plain">).*?(</script>)', lambda m:m[1]+MOCK_TOOLS+m[2], raw, count=1, flags=re.S)
    try:
        with tempfile.TemporaryDirectory() as directory, sync_playwright() as p:
            browser = p.chromium.launch(channel='chrome', headless=True)
            errors = []
            # Load the actual browser-tools bundle and all real board images in both modes.
            for mode, url in [('online', base+'/index.html'), ('offline', (site/'SignalScout-Offline-Flasher.html').as_uri())]:
                context = browser.new_context(viewport={'width':1120,'height':1000}, accept_downloads=True)
                if mode == 'offline': context.set_offline(True)
                page = context.new_page()
                page.on('pageerror', lambda error:errors.append(str(error)))
                page.goto(url)
                expect(page.locator('#installer-version')).to_contain_text('v'+manifest['installerVersion'])
                expect(page.locator('#connect')).to_be_disabled()
                for board in boards:
                    page.locator('#board').select_option(board['id'])
                    expect(page.locator('#connect')).to_be_enabled(timeout=20000)
                    expect(page.locator('#image-list tr')).to_have_count(len(board['images']))
                    expect(page.locator('#build-status')).to_have_text(board['status'])
                    expect(page.locator('#backup')).to_have_text(f"Save {board['flashMB']} MB backup")
                    if screenshots and board['id'] == 'nm-cyd-c5':
                        screenshots.mkdir(parents=True, exist_ok=True)
                        page.locator('main').screenshot(path=str(screenshots/f'{mode}-installer.png'))
                if mode == 'online':
                    expect(page.get_by_role('link', name='Download offline installer · all four C5 boards')).to_have_attribute('href','SignalScout-Offline-Flasher.html')
                    with page.expect_download() as event:
                        page.get_by_role('link', name='Download offline installer · all four C5 boards').click()
                    downloaded = Path(event.value.path()).read_bytes()
                    assert downloaded == (site/'SignalScout-Offline-Flasher.html').read_bytes()
                page.set_viewport_size({'width':390,'height':844})
                assert page.evaluate('document.documentElement.scrollWidth <= innerWidth')
                context.close()
                print(f'PASS: actual {mode} page verifies all four boards; no default board; mobile layout fits')

            # The same production UI, with USB calls replaced only inside this test page.
            offline = Path(directory)/'offline.html'
            offline.write_text(mock_page((site/'SignalScout-Offline-Flasher.html').read_text()),encoding='utf-8')
            for mode, url in [('online', base+'/index.html'), ('offline', offline.as_uri())]:
                context=browser.new_context(accept_downloads=True)
                context.add_init_script(MOCK_SERIAL)
                if mode=='online': context.route('**/index.html',lambda route:route.fulfill(body=mock_page(source),content_type='text/html'))
                page=context.new_page()
                page.goto(url)
                for board in boards:
                    page.locator('#board').select_option(board['id'])
                    expect(page.locator('#connect')).to_be_enabled(timeout=20000)
                    page.evaluate('(size)=>window.__mockFlash=size',f"{board['flashMB']}MB")
                    page.locator('#connect').click()
                    expect(page.locator('#install')).to_be_enabled()
                    expect(page.locator('#board')).to_be_disabled()
                    assert page.evaluate('window.__connectMode')==board['connection']
                    page.locator('#install').click()
                    expect(page.locator('#status')).to_contain_text('SignalScout installed',timeout=20000)
                    writes=page.evaluate('window.__writes')
                    assert writes==[{key:image[key] for key in ('address','size','sha256')} for image in board['images']]
                    expect(page.locator('#board')).to_be_enabled()
                # Wrong detected flash size must never enable installation.
                page.evaluate("window.__mockFlash='16MB'")
                page.locator('#connect').click()
                expect(page.locator('#status')).to_contain_text('requires the ESP32-C5 flash stub and 4 MB')
                expect(page.locator('#install')).to_be_disabled()
                # The 4 MB board must back up 4 MB, including per-block verification.
                page.evaluate("window.__mockFlash='4MB'")
                page.locator('#connect').click()
                with page.expect_download() as event:
                    page.locator('#backup').click()
                download=event.value
                expect(page.locator('#status')).to_contain_text('Verified backup')
                assert download.suggested_filename.startswith('headless-c5-mini-backup-')
                assert Path(download.path()).stat().st_size==4*1024*1024
                assert len(page.evaluate('window.__reads'))==4
                context.close()
                print(f'PASS: {mode} mock USB writes correct bytes/offsets for all boards, locks selection, rejects wrong flash and verifies 4 MB backup')

            context=browser.new_context()
            page=context.new_page()
            delayed=[]
            page.route('**/firmware/waveshare-c5-touch169/**',lambda route:delayed.append(route))
            page.goto(base+'/index.html')
            with page.expect_request('**/firmware/waveshare-c5-touch169/signal_scout.bin'):
                page.locator('#board').select_option('waveshare-c5-touch169')
            page.locator('#board').select_option('nm-cyd-c5')
            expect(page.locator('#connect')).to_be_enabled(timeout=20000)
            assert delayed, 'The stale-selection test must actually hold pending requests'
            for route in delayed:
                route.fulfill(path=str(site/'firmware'/route.request.url.split('/firmware/')[1]))
            expect(page.locator('#target-board')).to_have_text('RockBase NM-CYD-C5')
            expect(page.locator('#status')).to_contain_text('RockBase NM-CYD-C5')
            page.route('**/firmware/waveshare-c5-lcd147/signal_scout.bin',lambda route:route.fulfill(body=b'corrupt'))
            page.locator('#board').select_option('waveshare-c5-lcd147')
            expect(page.locator('#status')).to_contain_text('SHA-256 check')
            expect(page.locator('#connect')).to_be_disabled()
            context.close()
            assert not errors, errors
            browser.close()
            print('PASS: delayed selection cannot replace the current board; corrupt download disables connection')
    finally:
        server.shutdown()


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('site',type=Path)
    parser.add_argument('screenshots',type=Path,nargs='?')
    args=parser.parse_args()
    run(args.site.resolve(),args.screenshots.resolve() if args.screenshots else None)
