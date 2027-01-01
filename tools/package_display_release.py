"""Package CI-built display firmware and record exact source/config provenance."""
import hashlib
import json
from pathlib import Path
import shutil
import sys

root = Path(__file__).resolve().parents[1]
artifacts, source = Path(sys.argv[1]), sys.argv[2]
boards = {'cyd': ('nm-cyd-c5', '.'), 'lcd147': ('waveshare-c5-lcd147', 'variants/waveshare-c5-lcd147'),
          'touch169': ('waveshare-c5-touch169', 'variants/waveshare-c5-touch169')}
digest = lambda data: hashlib.sha256(data).hexdigest()
for artifact, (board, folder) in boards.items():
    origin, target = artifacts / ('release-' + artifact), root / 'firmware' / folder
    manifest = json.loads((origin / 'flasher_args.json').read_text())
    version = (origin / 'signal_scout.bin').read_bytes()[48:80].split(b'\0')[0].decode('ascii')
    if version != '1.30.0':
        raise ValueError(f'Wrong application version for {board}: {version}')
    sums = []
    for name in manifest['flash_files'].values():
        destination = target / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(origin / name, destination)
        sums.append(f'{digest(destination.read_bytes())}  {name}\n')
    shutil.copyfile(origin / 'flasher_args.json', target / 'flasher_args.json')
    config = target / ('sdkconfig.scout' if folder == '.' else 'sdkconfig.board')
    shutil.copyfile(origin / 'sdkconfig', config)
    (target / 'SHA256SUMS.txt').write_text(''.join(sums))
    info = dict(board=board, sourceRef=source, idfVersion='v6.0.2', version=version,
                sdkconfigSha256=digest(config.read_bytes()), embeddedPersonalWallpaper=False,
                baseline='Watch main screen with waterfall and video, shared scans, themes and screenshots; docs/releases/v1.30.0.md',
                validation='CI host tests and firmware build passed; exact hardware validation pending.')
    (target / 'build-info.json').write_text(json.dumps(info, indent=2) + '\n')
    print(board, version, source)
