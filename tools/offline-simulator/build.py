"""Add the same self-contained simulator in online and offline forms to the checked site."""
import argparse
import base64
import hashlib
import json
import re
import struct
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).with_name('SignalScout-Offline-Simulator.html')

def firmware_version():
    text = (ROOT / 'firmware-src/main/families/c5_c6_c61/scout_version.h').read_text(encoding='utf-8')
    match = re.search(r'#define\s+SCOUT_BUILD_VERSION\s+"([^"]+)"', text)
    if not match:
        raise ValueError('SCOUT_BUILD_VERSION missing from scout_version.h')
    return match.group(1)


def versioned_names(version):
    return f'SignalScout-{version}-Offline-Flasher.html', f'SignalScout-{version}-Offline-Simulator.html'


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def offline_page():
    """The self-contained simulator, with the firmware's voice clips."""
    offline = SOURCE.read_text(encoding='utf-8')
    version = firmware_version()
    offline, n = re.subn(r'const FW_VERSION = "[^"]*";', f'const FW_VERSION = "{version}";', offline, count=1)
    if n != 1:
        raise ValueError('FW_VERSION constant missing from simulator HTML')
    assert offline.count('<!-- ONLINE_DOWNLOAD -->') == 1
    voice = ROOT/'firmware-src/components/cyd_c5'
    data = (voice/'voice/voice.bin').read_bytes()
    names = re.findall(r'CYD_VOICE_([A-Z0-9_]+),', (voice/'include/cyd_voice.h').read_text(encoding='utf-8'))
    count, = struct.unpack_from('<H', data)
    assert count == len(names)
    for i in range(count):
        offset, samples = struct.unpack_from('<II', data, 2+i*8)
        assert offset >= 2+8*count and offset+(samples+1)//2 <= len(data)
    texts = dict(line.split('|',1) for line in (ROOT/'tools/voice/phrases.txt').read_text(encoding='utf-8').splitlines() if '|' in line and not line.lstrip().startswith('#'))
    pack = json.dumps({'names':names,'texts':texts,'data':base64.b64encode(data).decode('ascii')},separators=(',',':'))
    assert '</script' not in pack.lower() and offline.count('<!-- VOICE_PACK -->') == 1
    offline = offline.replace('<!-- VOICE_PACK -->','<script id="voice-pack" type="application/json">'+pack+'</script>')
    return offline, data


def build(site):
    installer = json.loads((site/'installer-manifest.json').read_text(encoding='utf-8'))
    installer_name, simulator_name = versioned_names(installer['installerVersion'])
    legacy_installer = site/'SignalScout-Offline-Flasher.html'
    versioned_installer = site/installer_name
    if legacy_installer.exists() and not versioned_installer.exists():
        shutil.copyfile(legacy_installer, versioned_installer)
    if legacy_installer.exists() and versioned_installer.read_bytes() != legacy_installer.read_bytes():
        raise ValueError('Versioned installer differs from the published download')
    if not versioned_installer.exists():
        raise FileNotFoundError(f'Missing hosted installer download: {installer_name}')
    online_installer = site/'index.html'
    page = online_installer.read_text(encoding='utf-8')
    release_page = page
    page, count = re.subn(
        r'(<a class="download" href=")SignalScout-Offline-Flasher\.html(" download>)',
        rf'\g<1>{installer_name}\g<2>', page, count=1)
    if count == 0 and f'href="{installer_name}" download>' not in page:
        raise ValueError('Could not version the hosted installer download link')
    original_index = site/'installer-release-index.html'
    if count or not original_index.exists():
        original_index.write_text(release_page, encoding='utf-8', newline='\n')
    online_installer.write_text(page, encoding='utf-8', newline='\n')
    offline, data = offline_page()
    online = offline.replace('SignalScout Offline Simulator', 'SignalScout Online Simulator')
    online = online.replace('<!-- ONLINE_DOWNLOAD -->', f'<a id="offline-download" class="download" href="../{simulator_name}" download="{simulator_name}">Download for offline use</a>')
    (site/'simulator').mkdir(parents=True, exist_ok=True)
    files = ('simulator/index.html', simulator_name, 'SignalScout-Offline-Simulator.html', installer_name, 'index.html')
    (site/files[0]).write_text(online, encoding='utf-8', newline='\n')
    (site/files[1]).write_text(offline, encoding='utf-8', newline='\n')
    (site/files[2]).write_text(offline, encoding='utf-8', newline='\n')
    manifest = {'uiVersion': firmware_version(), 'description':'Interactive demo; no RF or hardware connection.',
                'voiceSha256':digest(data),
                'releaseIndexSha256':digest(original_index.read_bytes()),
                'sourceRef':subprocess.check_output(['git','rev-parse','HEAD'], cwd=ROOT, text=True).strip(),
                'files':{name:digest((site/name).read_bytes()) for name in files}}
    (site/'simulator-manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8', newline='\n')
    print('Built online simulator and self-contained offline download')


def verify(site, base, attempts=1):
    manifest = json.loads((site/'simulator-manifest.json').read_text(encoding='utf-8'))
    installer = json.loads((site/'installer-manifest.json').read_text(encoding='utf-8'))
    installer_name, simulator_name = versioned_names(installer['installerVersion'])
    files = ('simulator/index.html', simulator_name, 'SignalScout-Offline-Simulator.html', installer_name, 'index.html')
    assert set(manifest['files']) == set(files)
    for name, sha in manifest['files'].items():
        assert digest((site/name).read_bytes()) == sha, name
    for attempt in range(attempts):
        try:
            for name in (*files, 'simulator-manifest.json'):
                request = Request(base.rstrip('/')+'/'+name, headers={'Cache-Control':'no-cache','User-Agent':'SignalScout-simulator-checks'})
                with urlopen(request, timeout=30) as response:
                    assert response.read() == (site/name).read_bytes(), name
            print('PASS: live online simulator and offline download match the checked files')
            return
        except (AssertionError, OSError):
            if attempt+1 == attempts:
                raise
            time.sleep(10)


def release_index(page, hosted_name, released_name):
    """Undo only the checked download-link filename for the pinned release verifier."""
    hosted = f'href="{hosted_name}" download>'.encode('utf-8')
    released = f'href="{released_name}" download>'.encode('utf-8')
    if page.count(hosted) != 1:
        raise ValueError('Expected exactly one versioned installer download link')
    return page.replace(hosted, released, 1)


def verify_installer(site, base, release_tools, attempts):
    # Run the original release's verifier. Only the download filename was changed
    # for hosting; actual page bytes must still match the complete checked page.
    sys.path.insert(0, str(release_tools.resolve()))
    import release_checks as checks
    installer = json.loads((site/'installer-manifest.json').read_text(encoding='utf-8'))
    hosted_name, _ = versioned_names(installer['installerVersion'])
    expected_page = (site/'index.html').read_bytes()
    original_page = release_index(expected_page, hosted_name, checks.FILES[0])
    manifest = json.loads((site/'simulator-manifest.json').read_text(encoding='utf-8'))
    if original_page != (site/'installer-release-index.html').read_bytes() or digest(original_page) != manifest['releaseIndexSha256']:
        raise ValueError('Installer changed beyond the approved download filename')
    base = base.rstrip('/')+'/'
    read_url = checks.read_url
    def checked_download(url):
        raw = read_url(url)
        if url == base:
            if raw != expected_page:
                raise ValueError('Live installer differs from the checked versioned page')
            return original_page
        return raw
    checks.read_url = checked_download
    try:
        with tempfile.TemporaryDirectory(prefix='scout-release-verification-') as temp:
            original_site = Path(temp)/'site'
            shutil.copytree(site, original_site)
            (original_site/'index.html').write_bytes(original_page)
            checks.verify_live(original_site, 'VALE-SOLUTIONS/SignalScout', installer['releaseTag'], base, attempts)
    finally:
        checks.read_url = read_url


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('site', type=Path)
    parser.add_argument('--verify', action='store_true')
    parser.add_argument('--verify-installer', action='store_true')
    parser.add_argument('--release-tools', type=Path)
    parser.add_argument('--base-url', default='https://vale-solutions.github.io/SignalScout/')
    parser.add_argument('--attempts', type=int, default=1)
    args = parser.parse_args()
    if args.attempts < 1:
        parser.error('--attempts must be positive')
    if args.verify_installer:
        if not args.release_tools:
            parser.error('--verify-installer requires --release-tools')
        verify_installer(args.site, args.base_url, args.release_tools, args.attempts)
    elif args.verify:
        verify(args.site, args.base_url, args.attempts)
    else:
        build(args.site)
