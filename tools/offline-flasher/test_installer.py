"""Browser checks with real board packages and a mock USB transport (never flashes hardware).

Usage: python tools/offline-flasher/test_installer.py <built site directory> [screenshot directory]
Requires Playwright and an installed Chrome browser.
"""
import argparse
from functools import partial
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import tempfile
import struct
import threading
import time
import zlib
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
      address: image.address, size: image.data.length, head: Array.from(image.data.subarray(0, 32)),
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

# Device number and the parts written when nothing is changed (device_options.h: 0 default, 1 none, 2 fitted).
DEFAULT_PARTS = {'nm-cyd-c5': (1, 2, 0, 2, 0), 'waveshare-c5-touch169': (2, 2, 0, 0, 0), 'waveshare-c5-lcd147': (3, 0, 1, 2, 0)}


def options_record(device, speaker, buzzer, motor, mah, theme=None):
    colors = [((v >> 19) << 11) | (((v >> 10) & 63) << 5) | ((v >> 3) & 31) for v in (int(h, 16) for h in (theme or '').split())]
    record = b'SSOP' + struct.pack('<6BH7H2x', 1, device, speaker, buzzer, motor, bool(theme), mah, *(colors or [0] * 7))
    return record + struct.pack('<I', zlib.crc32(record))


def options_write(*parts):
    record = options_record(*parts)
    assert len(record) == 32
    sector = record + b'\xff' * (4096 - 32)
    return {'address': 0x12000, 'size': 4096, 'sha256': hashlib.sha256(sector).hexdigest()}


def written(page):
    return [{key: image[key] for key in ('address', 'size', 'sha256')} for image in page.evaluate('window.__writes')]


class QuietHandler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def run(site, screenshots=None):
    source = (site/'index.html').read_text(encoding='utf-8')
    manifest = json.loads(re.search(r'<script id="manifest" type="application/json">(.*?)</script>', source, re.S)[1])
    boards = manifest['boards']
    offline_name = f"SignalScout-{manifest['installerVersion']}-Offline-Flasher.html"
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
            for mode, url in [('online', base+'/index.html'), ('offline', (site/offline_name).as_uri())]:
                context = browser.new_context(viewport={'width':1120,'height':1000}, accept_downloads=True)
                if mode == 'offline': context.set_offline(True)
                page = context.new_page()
                page.on('pageerror', lambda error:errors.append(str(error)))
                page.goto(url)
                expect(page.locator('#installer-version')).to_contain_text('v'+manifest['installerVersion'])
                expect(page.locator('#connect')).to_be_disabled()
                # The simulator runs inside the page and follows the board and the Configurator.
                expect(page.locator('#tab-simulator')).to_have_attribute('aria-selected', 'true')
                simulator = page.frame_locator('#simulator-frame')
                expect(simulator.locator('#screen[data-page=menu]')).to_be_visible()
                expect(simulator.locator('header')).to_be_hidden()
                page.locator('#board').select_option('waveshare-c5-touch169')
                expect(simulator.locator('#frame')).to_have_attribute('data-board', 'watch')
                page.locator('#tab-configurator').click()
                theme, tone = page.locator('#preview-theme'), page.locator('#preview-tone')
                glass = simulator.locator('#screen')
                expect(theme).to_have_value('board')
                expect(tone).to_be_hidden()
                for name, background in [('apostle', 'rgb(7, 11, 9)'), ('phosphor', 'rgb(1, 7, 3)'), ('cyberpunk', 'rgb(16, 14, 26)'), ('epaper', 'rgb(234, 230, 220)')]:
                    theme.select_option(name)
                    if name == 'phosphor':
                        expect(tone).to_be_visible()
                    else:
                        expect(tone).to_be_hidden()
                    expect(page.locator('#preview-custom-field')).to_be_hidden()
                    page.locator('#tab-simulator').click()
                    expect(glass).to_have_attribute('data-theme', name)
                    expect(glass).to_have_css('background-color', background)
                    # The installer page wears the same colours and lists the seven that will be written.
                    expect(page.locator('html')).to_have_css('background-color', background)
                    page.locator('#tab-configurator').click()
                    expect(page.locator('#swatches li')).to_have_count(7)
                # Custom theme: typing hex colours live-updates the page and simulator preview.
                theme.select_option('custom')
                expect(page.locator('#preview-custom-field')).to_be_visible()
                page.locator('#custom-hex-0').fill('#123456')
                page.locator('#custom-hex-5').fill('abcdef')
                expect(page.locator('html')).to_have_css('background-color', 'rgb(18, 52, 86)')
                expect(page.locator('#swatches li')).to_have_count(7)
                page.locator('#tab-simulator').click()
                expect(glass).to_have_attribute('data-theme', 'custom')
                expect(glass).to_have_css('background-color', 'rgb(18, 52, 86)')
                page.locator('#tab-configurator').click()
                theme.select_option('phosphor')
                for color, background in [('white', 'rgb(5, 6, 6)'), ('green', 'rgb(1, 7, 3)'), ('amber', 'rgb(10, 7, 2)')]:
                    tone.select_option(color)
                    page.locator('#tab-simulator').click()
                    expect(glass).to_have_attribute('data-tone', color)
                    expect(glass).to_have_css('background-color', background)
                    page.locator('#tab-configurator').click()
                page.reload()
                page.locator('#tab-configurator').click()
                expect(theme).to_have_value('phosphor')
                expect(tone).to_have_value('amber')
                page.locator('#board').select_option('waveshare-c5-touch169')
                theme.select_option('board')   # nothing is written; the watch shows its built-in Apostle
                expect(page.locator('#swatches li')).to_have_count(0)
                expect(page.locator('html')).to_have_css('background-color', 'rgb(7, 11, 9)')
                theme.select_option('classic')
                expect(glass).to_have_attribute('data-theme', 'classic')
                page.locator('#option-battery').fill('20')
                expect(page.locator('#config-status')).to_contain_text('50 to 20000')
                page.locator('#option-battery').fill('800')
                page.locator('#option-speaker').select_option('no')
                expect(page.locator('#config-status')).to_contain_text('Saved')
                page.locator('#tab-simulator').click()
                simulator.locator('[data-action=open-battery]').click()
                expect(simulator.locator('[data-action=battery-size]')).to_contain_text('800 mAh')
                expect(simulator.locator('#audio-test')).to_be_disabled()
                if screenshots:
                    screenshots.mkdir(parents=True, exist_ok=True)
                    page.locator('main').screenshot(path=str(screenshots/f'{mode}-simulator-section.png'))
                page.locator('#tab-configurator').click()
                if screenshots: page.locator('main').screenshot(path=str(screenshots/f'{mode}-configurator-section.png'))
                page.locator('#option-battery').fill('')
                page.locator('#option-speaker').select_option('yes')
                # A board without a screen says so instead of showing the wrong one.
                page.locator('#board').select_option('headless-c5-mini')
                expect(page.locator('#config-status')).to_contain_text('no optional parts')
                page.locator('#tab-simulator').click()
                expect(page.locator('#simulator-frame')).to_be_hidden()
                page.locator('#tab-flasher').click()
                for board in boards:
                    page.locator('#board').select_option(board['id'])
                    expect(page.locator('#connect')).to_be_enabled(timeout=20000)
                    expect(page.locator('#image-list tr')).to_have_count(len(board['images']) + (board['id'] in DEFAULT_PARTS))
                    expect(page.locator('#build-status')).to_have_text(board['status'])
                    expect(page.locator('#backup')).to_have_text(f"Save {board['flashMB']} MB backup")
                    if screenshots and board['id'] == 'nm-cyd-c5':
                        screenshots.mkdir(parents=True, exist_ok=True)
                        page.locator('main').screenshot(path=str(screenshots/f'{mode}-installer.png'))
                if mode == 'online':
                    expect(page.get_by_role('link', name='Download offline installer · all four C5 boards')).to_have_attribute('href',offline_name)
                    with page.expect_download() as event:
                        page.get_by_role('link', name='Download offline installer · all four C5 boards').click()
                    downloaded = Path(event.value.path()).read_bytes()
                    assert downloaded == (site/offline_name).read_bytes()
                page.set_viewport_size({'width':390,'height':844})
                for tab in ('simulator', 'configurator', 'flasher'):
                    page.locator(f'#tab-{tab}').click()
                    assert page.evaluate('document.documentElement.scrollWidth <= innerWidth'), tab
                context.close()
                print(f'PASS: actual {mode} page verifies all four boards; no default board; mobile layout fits')

            # The same production UI, with USB calls replaced only inside this test page.
            offline = Path(directory)/'offline.html'
            offline.write_text(mock_page((site/offline_name).read_text()),encoding='utf-8')
            for mode, url in [('online', base+'/index.html'), ('offline', offline.as_uri())]:
                context=browser.new_context(accept_downloads=True)
                context.add_init_script(MOCK_SERIAL)
                if mode=='online': context.route('**/index.html',lambda route:route.fulfill(body=mock_page(source),content_type='text/html'))
                page=context.new_page()
                page.goto(url)
                page.locator('#tab-flasher').click()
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
                    expected=[{key:image[key] for key in ('address','size','sha256')} for image in board['images']]
                    if board['id'] in DEFAULT_PARTS: expected.append(options_write(*DEFAULT_PARTS[board['id']]))
                    assert written(page)==expected
                    expect(page.locator('#board')).to_be_enabled()
                # Changed parts reach the board, alone, without rewriting the firmware.
                for board_id, flash, option, value, parts in (
                        ('waveshare-c5-lcd147', '4MB', 'addon', 'buzzer', (3, 0, 2, 1, 0)),
                        ('waveshare-c5-touch169', '16MB', 'battery', '1200', (2, 2, 0, 0, 1200)),
                        ('nm-cyd-c5', '16MB', 'motor', 'no', (1, 2, 0, 1, 0))):
                    page.locator('#board').select_option(board_id)
                    page.locator('#tab-configurator').click()
                    field=page.locator(f'#option-{option}')
                    field.fill(value) if option=='battery' else field.select_option(value)
                    page.locator('#tab-flasher').click()
                    expect(page.locator('#connect')).to_be_enabled(timeout=20000)
                    page.evaluate('(size)=>window.__mockFlash=size',flash)
                    page.locator('#connect').click()
                    page.locator('#configure').click()
                    expect(page.locator('#status')).to_contain_text('Configuration updated',timeout=20000)
                    assert written(page)==[options_write(*parts)]
                # The chosen theme reaches the board in the same record (seven colours); "Board default" sends none.
                for theme, tone, colors in (('phosphor', 'amber', '0a0702 151005 5e451f f5d39b c9a776 ffbf5b 3c2810'),
                                            ('cyberpunk', None, '100e1a 21192c 745180 f7ebff c1b5d1 72f6ec 302037'),
                                            ('epaper', None, 'eae6dc ded9cc 6e6b63 181b1a 57554e 222625 cdc7b8'),
                                            ('custom', None, '112233 223344 334455 ffeecc ccbb99 44aaee 552211'),
                                            ('board', None, None)):
                    page.locator('#board').select_option('waveshare-c5-touch169')
                    page.locator('#tab-configurator').click()
                    page.locator('#preview-theme').select_option(theme)
                    if tone: page.locator('#preview-tone').select_option(tone)
                    if theme == 'custom':
                        for i, hx in enumerate(colors.split()):
                            page.locator(f'#custom-hex-{i}').fill('#' + hx)
                    page.locator('#tab-flasher').click()
                    expect(page.locator('#connect')).to_be_enabled(timeout=20000)
                    page.evaluate("window.__mockFlash='16MB'")
                    page.locator('#connect').click()
                    page.locator('#configure').click()
                    expect(page.locator('#status')).to_contain_text('Configuration updated',timeout=20000)
                    assert written(page)==[options_write(2, 2, 0, 0, 1200, colors)]
                page.locator('#board').select_option('headless-c5-mini')
                expect(page.locator('#connect')).to_be_enabled(timeout=20000)
                expect(page.locator('#configure')).to_be_hidden()
                # Setting the clock talks to the running firmware and retries until it answers.
                page.evaluate('''() => {
                  window.__clockLines = []; window.__signals = null; let push;
                  navigator.serial.requestPort = async () => ({
                    async open(options) { window.__baud = options.baudRate;
                      this.readable = new ReadableStream({start(c) { push = text => c.enqueue(new TextEncoder().encode(text)); }});
                      this.writable = new WritableStream({write(bytes) { const line = new TextDecoder().decode(bytes); window.__clockLines.push(line);
                        if (window.__clockLines.length === 2) { push("noise\\nSCOUT TIME 2026-12-"); push("10T17:28:37-05:00\\n"); } }}); },
                    async setSignals(signals) { window.__signals = signals; }, async close() { window.__closed = true; } });
                }''')
                page.locator('#set-clock').click()
                expect(page.locator('#clock-status')).to_have_text('Clock set: 2026-12-10 17:28:37.', timeout=10000)
                lines = page.evaluate('window.__clockLines')
                assert len(lines) == 2 and all(re.fullmatch(r'TIME \d{10} -?\d+\n', line) for line in lines)
                assert abs(int(lines[-1].split()[1]) - time.time()) < 5
                assert page.evaluate('window.__baud === 115200 && window.__closed && window.__signals.dataTerminalReady && !window.__signals.requestToSend')
                page.evaluate('navigator.serial.requestPort = async () => new EventTarget()')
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
                print(f'PASS: {mode} mock USB writes correct bytes/offsets and configuration for all boards, locks selection, rejects wrong flash and verifies 4 MB backup')

            context=browser.new_context()
            page=context.new_page()
            delayed=[]
            page.route('**/firmware/waveshare-c5-touch169/**',lambda route:delayed.append(route))
            page.goto(base+'/index.html')
            page.locator('#tab-flasher').click()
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
