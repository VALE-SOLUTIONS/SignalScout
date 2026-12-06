"""Add the same self-contained simulator in online and offline forms to the checked site."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import time
from urllib.request import Request, urlopen

ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).with_name('SignalScout-Offline-Simulator.html')
FILES = ('simulator/index.html', 'SignalScout-Offline-Simulator.html')


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def build(site):
    offline = SOURCE.read_text(encoding='utf-8')
    assert offline.count('<!-- ONLINE_DOWNLOAD -->') == 1
    online = offline.replace('SignalScout Offline Simulator', 'SignalScout Online Simulator')
    online = online.replace('<!-- ONLINE_DOWNLOAD -->', '<a id="offline-download" class="download" href="../SignalScout-Offline-Simulator.html" download="SignalScout-Offline-Simulator.html">Download for offline use</a>')
    (site/'simulator').mkdir(parents=True, exist_ok=True)
    (site/FILES[0]).write_text(online, encoding='utf-8', newline='\n')
    (site/FILES[1]).write_text(offline, encoding='utf-8', newline='\n')
    manifest = {'uiVersion':'1.19.0', 'description':'Interactive demo; no RF or hardware connection.',
                'sourceRef':subprocess.check_output(['git','rev-parse','HEAD'], cwd=ROOT, text=True).strip(),
                'files':{name:digest((site/name).read_bytes()) for name in FILES}}
    (site/'simulator-manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8', newline='\n')
    print('Built online simulator and self-contained offline download')


def verify(site, base, attempts=1):
    manifest = json.loads((site/'simulator-manifest.json').read_text(encoding='utf-8'))
    assert set(manifest['files']) == set(FILES)
    for name, sha in manifest['files'].items():
        assert digest((site/name).read_bytes()) == sha, name
    for attempt in range(attempts):
        try:
            for name in (*FILES, 'simulator-manifest.json'):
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
