#!/usr/bin/env python3
"""Read-only release preflight/verification, plus the checked release publishing path."""
import argparse
import base64
from concurrent.futures import ThreadPoolExecutor
import fnmatch
import json
import os
from pathlib import Path
import re
import subprocess
import time
from urllib.error import HTTPError
from urllib.parse import quote
from urllib.request import Request, urlopen
import build

FILES = (f'SignalScout-{build.INSTALLER_VERSION}-Offline-Flasher.html', 'installer-manifest.json', 'installer-SHA256SUMS.txt')
ROOT = Path(__file__).resolve().parents[2]


def read_url(url):
    with urlopen(Request(url, headers={'User-Agent': 'SignalScout-release-checks', 'Cache-Control': 'no-cache'}), timeout=30) as response:
        return response.read()


def github(repo, path, method='GET', data=None):
    if not re.fullmatch(r'[\w.-]+/[\w.-]+', repo):
        raise ValueError('Invalid repository name')
    headers = {'User-Agent': 'SignalScout-release-checks', 'Accept': 'application/vnd.github+json'}
    token = os.environ.get('GITHUB_TOKEN')
    if token:
        headers['Authorization'] = 'Bearer ' + token
    if isinstance(data, dict):
        data = json.dumps(data).encode('utf-8')
        headers['Content-Type'] = 'application/json'
    url = f'https://api.github.com/repos/{repo}/{path}'
    with urlopen(Request(url, method=method, data=data, headers=headers), timeout=30) as response:
        raw = response.read()
    return json.loads(raw) if raw else None


def optional_github(repo, path):
    try:
        return github(repo, path)
    except HTTPError as error:
        if error.code == 404:
            return None
        raise


def head():
    return subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()


def embedded_manifest(raw):
    match = re.search(rb'<script id="manifest" type="application/json">(.*?)</script>', raw, re.S)
    if not match:
        raise ValueError('Installer manifest is missing')
    return json.loads(match[1])


def load_site(site, tag):
    manifest = json.loads((site / 'installer-manifest.json').read_text(encoding='utf-8'))
    if tag != 'v' + build.INSTALLER_VERSION or manifest.get('releaseTag') != tag or manifest.get('installerVersion') != build.INSTALLER_VERSION:
        raise ValueError('Installer version differs from the intended release tag')
    if manifest != embedded_manifest((site / 'index.html').read_bytes()):
        raise ValueError('Online page differs from its release manifest')
    offline = (site / FILES[0]).read_bytes()
    if offline != (ROOT / 'firmware' / FILES[0]).read_bytes():
        raise ValueError('Regenerate and commit the offline HTML before publishing')
    config = embedded_manifest(offline)
    if config.get('releaseTag') != tag or config.get('installerVersion') != manifest['installerVersion'] or config.get('mode') != 'offline' or len(config.get('boards', [])) != 4:
        raise ValueError('Offline installer does not match the release')
    expected = [build.load_board(board) for board in build.BOARDS]
    if len(manifest.get('boards', [])) != len(expected):
        raise ValueError('A board package is missing')
    for board, bundled, package in zip(manifest['boards'], config['boards'], expected):
        for key in ('id', 'version', 'sourceRef', 'status', 'hardwareConfirmation'):
            if board[key] != bundled[key] or board[key] != package[key]:
                raise ValueError(f'Board metadata differs: {board["id"]} / {key}')
        if len(board['images']) != len(bundled['images']) or len(board['images']) != len(package['images']):
            raise ValueError('A firmware image is missing')
        for image, embedded, source in zip(board['images'], bundled['images'], package['images']):
            raw = base64.b64decode(embedded['base64'], validate=True)
            if any(image[key] != embedded[key] for key in ('address', 'size', 'sha256')) or raw != source['data']:
                raise ValueError('Offline firmware differs from the source package')
            path = (site / 'firmware' / image['path']).resolve()
            if not path.is_relative_to((site / 'firmware').resolve()) or path.read_bytes() != raw:
                raise ValueError('Hosted firmware differs from the offline package')
            if len(raw) != image['size'] or build.digest(raw) != image['sha256']:
                raise ValueError('Firmware integrity check failed')
    checks = (site / FILES[2]).read_text(encoding='utf-8').splitlines()
    entries = dict(reversed(line.split(maxsplit=1)) for line in checks)
    if set(entries) != set(FILES[:2]):
        raise ValueError('Release checksums must cover the offline HTML and manifest')
    for name, digest in entries.items():
        if build.digest((site / name).read_bytes()) != digest:
            raise ValueError(f'Release checksum mismatch: {name}')
    return manifest


def tag_allowed(environment, policies, tag):
    restriction = environment.get('deployment_branch_policy')
    if not restriction or not (restriction.get('protected_branches') or restriction.get('custom_branch_policies')):
        return True
    if restriction.get('custom_branch_policies'):
        return any(rule.get('type') == 'tag' and fnmatch.fnmatchcase(tag, rule['name']) for rule in policies)
    return False


def tag_commit(repo, tag):
    ref = optional_github(repo, 'git/ref/tags/' + quote(tag, safe=''))
    if ref is None:
        return None
    obj = ref['object']
    for _ in range(5):
        if obj['type'] == 'commit':
            return obj['sha']
        if obj['type'] != 'tag':
            break
        obj = github(repo, 'git/tags/' + obj['sha'])['object']
    raise ValueError('Release tag does not resolve to a commit')


def preflight(site, repo, tag, publishing=False):
    if not re.fullmatch(r'v\d+\.\d+\.\d+', tag):
        raise ValueError('Use a versioned release tag such as v1.20.1')
    load_site(site, tag)
    environment = github(repo, 'environments/github-pages')
    rules = []
    page = 1
    if (environment.get('deployment_branch_policy') or {}).get('custom_branch_policies'):
        while True:
            result = github(repo, f'environments/github-pages/deployment-branch-policies?per_page=100&page={page}')
            rules.extend(result['branch_policies'])
            if len(rules) >= result['total_count']:
                break
            if not result['branch_policies']:
                raise ValueError('Could not read the complete deployment allowlist')
            page += 1
    if not tag_allowed(environment, rules, tag):
        raise ValueError(f'{tag} is not allowed to deploy to github-pages. Add this approved tag to the environment allowlist before publishing; no protection rules were changed.')
    release = optional_github(repo, 'releases/tags/' + quote(tag, safe=''))
    commit = tag_commit(repo, tag)
    if commit is not None and commit != head():
        raise ValueError('The release tag points to a different source commit')
    if publishing:
        if release is not None and not release['draft']:
            raise ValueError('Refusing to overwrite an already published release')
    else:
        if release is None or release['draft'] or commit is None:
            raise ValueError('Deploy only a published, tagged release')
        if github(repo, 'releases/latest')['tag_name'] != tag:
            raise ValueError('Refusing to deploy an older release over the latest release')
    print(f'PASS: {tag} deployment preflight; existing protection rules preserved')


def check_assets(site, repo, tag):
    load_site(site, tag)
    release = github(repo, 'releases/tags/' + quote(tag, safe=''))
    if release['draft'] or release['tag_name'] != tag:
        raise ValueError('Release is not published')
    for name in FILES:
        asset = next((item for item in release['assets'] if item['name'] == name), None)
        expected = (site / name).read_bytes()
        if asset is None or asset['size'] != len(expected):
            raise ValueError(f'Missing or incorrect release asset: {name}')
        if asset.get('digest') and asset['digest'] != 'sha256:' + build.digest(expected):
            raise ValueError(f'Release asset checksum differs: {name}')
        if read_url(asset['browser_download_url']) != expected:
            raise ValueError(f'Release download differs from the checked build: {name}')
    print('PASS: published release downloads match the checked build')
    return release


def verify_live(site, repo, tag, base_url, attempts=1, delay=10):
    manifest = load_site(site, tag)
    check_assets(site, repo, tag)
    base = base_url.rstrip('/') + '/'
    for attempt in range(attempts):
        try:
            if read_url(base) != (site / 'index.html').read_bytes():
                raise ValueError('Live online page differs from the checked release')
            for name in FILES:
                if read_url(base + name) != (site / name).read_bytes():
                    raise ValueError(f'Live download differs from the release: {name}')
            images = [image for board in manifest['boards'] for image in board['images']]
            def verify_image(image):
                raw = read_url(base + 'firmware/' + image['path'])
                if len(raw) != image['size'] or build.digest(raw) != image['sha256']:
                    raise ValueError(f'Live firmware checksum mismatch: {image["path"]}')
            with ThreadPoolExecutor(max_workers=4) as pool:
                list(pool.map(verify_image, images))
            print(f'PASS: live {tag} page, downloads and all {len(images)} firmware images match the release')
            return
        except (ValueError, OSError) as error:
            if attempt + 1 == attempts:
                raise
            print(f'Waiting for deployment propagation ({attempt + 1}/{attempts}): {error}', flush=True)
            time.sleep(delay)


def publish(site, repo, tag):
    preflight(site, repo, tag, publishing=True)
    notes = ROOT / 'docs' / 'releases' / (tag + '.md')
    body = notes.read_text(encoding='utf-8')
    commit = head()
    if tag_commit(repo, tag) is None:
        github(repo, 'git/refs', 'POST', {'ref': 'refs/tags/' + tag, 'sha': commit})
    releases = github(repo, 'releases?per_page=100')
    release = next((item for item in releases if item['tag_name'] == tag), None)
    if release is not None and not release['draft']:
        raise ValueError('Refusing to modify a published release')
    if release is None:
        release = github(repo, 'releases', 'POST', {'tag_name': tag, 'target_commitish': commit,
                         'name': 'SignalScout Installer ' + tag[1:], 'body': body, 'draft': True, 'prerelease': False})
    for name in FILES:
        data = (site / name).read_bytes()
        present = next((asset for asset in release['assets'] if asset['name'] == name), None)
        if present:
            if present.get('digest') != 'sha256:' + build.digest(data):
                raise ValueError('Draft contains a different asset; refusing to overwrite it')
            continue
        url = release['upload_url'].split('{', 1)[0] + '?name=' + quote(name, safe='')
        headers = {'Authorization': 'Bearer ' + os.environ['GITHUB_TOKEN'], 'User-Agent': 'SignalScout-release-checks', 'Content-Type': 'application/octet-stream'}
        with urlopen(Request(url, method='POST', data=data, headers=headers), timeout=45) as response:
            asset = json.load(response)
        if asset.get('digest') != 'sha256:' + build.digest(data) or asset['size'] != len(data):
            raise ValueError('Uploaded asset failed its checksum check')
    # Recheck the allowlist immediately before making the prepared release public.
    preflight(site, repo, tag, publishing=True)
    github(repo, 'releases/' + str(release['id']), 'PATCH', {'draft': False, 'make_latest': 'true'})
    check_assets(site, repo, tag)
    # GITHUB_TOKEN publication does not trigger a release workflow; dispatch explicitly.
    github(repo, 'actions/workflows/deploy-online-installer.yml/dispatches', 'POST', {'ref': 'main'})
    print(f'Published https://github.com/{repo}/releases/tag/{tag}; release-tag deployment dispatched')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['version', 'local', 'preflight', 'assets', 'verify', 'publish'])
    parser.add_argument('site', nargs='?', type=Path, default=Path('site'))
    parser.add_argument('--repo', default=os.environ.get('GITHUB_REPOSITORY', 'VALE-SOLUTIONS/SignalScout'))
    parser.add_argument('--tag', default='v' + build.INSTALLER_VERSION)
    parser.add_argument('--publishing', action='store_true')
    parser.add_argument('--base-url', default='https://vale-solutions.github.io/SignalScout/')
    parser.add_argument('--attempts', type=int, default=1)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.command == 'version':
        result = f'tag=v{build.INSTALLER_VERSION}\ncommit={head()}\n'
        if args.output:
            with args.output.open('a', encoding='utf-8', newline='\n') as output:
                output.write(result)
        print(result, end='')
    elif args.command == 'local':
        load_site(args.site, args.tag)
        print('PASS: complete local release package and committed offline HTML agree')
    elif args.command == 'preflight':
        preflight(args.site, args.repo, args.tag, args.publishing)
    elif args.command == 'assets':
        check_assets(args.site, args.repo, args.tag)
    elif args.command == 'verify':
        if args.attempts < 1:
            parser.error('--attempts must be positive')
        verify_live(args.site, args.repo, args.tag, args.base_url, args.attempts)
    else:
        publish(args.site, args.repo, args.tag)
