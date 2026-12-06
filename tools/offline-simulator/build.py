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
import time
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).with_name('SignalScout-Offline-Simulator.html')


def versioned_names(version):
    return f'SignalScout-{version}-Offline-Flasher.html', f'SignalScout-{version}-Offline-Simulator.html'


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def build(site):
    installer = json.loads((site/'installer-manifest.json').read_text(encoding='utf-8'))
    installer_name, simulator_name = versioned_names(installer['installerVersion'])
    legacy_installer = site/'SignalScout-Offline-Flasher.html'
    versioned_installer = site/installer_name
    if legacy_installer.exists() and not versioned_installer.exists():
        shutil.copyfile(legacy_installer, versioned_installer)
    if not versioned_installer.exists():
        raise FileNotFoundError(f'Missing hosted installer download: {installer_name}')
    online_installer = site/'index.html'
    page = online_installer.read_text(encoding='utf-8')
    page, count = re.subn(
        r'(<a class="download" href=")SignalScout-Offline-Flasher\.html(" download>)',
        rf'\g<1>{installer_name}\g<2>', page, count=1)
    if count == 0 and f'href="{installer_name}" download>' not in page:
        raise ValueError('Could not version the hosted installer download link')
    online_installer.write_text(page, encoding='utf-8', newline='\n')
    offline = SOURCE.read_text(encoding='utf-8')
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
    online = offline.replace('SignalScout Offline Simulator', 'SignalScout Online Simulator')
    online = online.replace('<!-- ONLINE_DOWNLOAD -->', f'<a id="offline-download" class="download" href="../{simulator_name}" download="{simulator_name}">Download for offline use</a>')
    (site/'simulator').mkdir(parents=True, exist_ok=True)
    files = ('simulator/index.html', simulator_name)
    (site/files[0]).write_text(online, encoding='utf-8', newline='\n')
    (site/files[1]).write_text(offline, encoding='utf-8', newline='\n')
    manifest = {'uiVersion':'1.21.0', 'description':'Interactive demo; no RF or hardware connection.',
                'voiceSha256':digest(data),
                'sourceRef':subprocess.check_output(['git','rev-parse','HEAD'], cwd=ROOT, text=True).strip(),
                'files':{name:digest((site/name).read_bytes()) for name in files}}
    (site/'simulator-manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8', newline='\n')
    print('Built online simulator and self-contained offline download')


def verify(site, base, attempts=1):
    manifest = json.loads((site/'simulator-manifest.json').read_text(encoding='utf-8'))
    installer = json.loads((site/'installer-manifest.json').read_text(encoding='utf-8'))
    _, simulator_name = versioned_names(installer['installerVersion'])
    files = ('simulator/index.html', simulator_name)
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


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('site', type=Path)
    parser.add_argument('--verify', action='store_true')
    parser.add_argument('--base-url', default='https://vale-solutions.github.io/SignalScout/')
    parser.add_argument('--attempts', type=int, default=1)
    args = parser.parse_args()
    if args.attempts < 1:
        parser.error('--attempts must be positive')
    if args.verify:
        verify(args.site, args.base_url, args.attempts)
    else:
        build(args.site)
