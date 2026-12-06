"""Exercise release preflight and published-file failures without changing GitHub."""
import copy
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch
import release_checks as checks

SITE = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 and not sys.argv[1].startswith('-') else Path('site').resolve()
TAG = 'v' + checks.build.INSTALLER_VERSION
REPO = 'example/SignalScout'
BASE = 'https://site.example/SignalScout/'
RELEASE = 'https://downloads.example/'


class ReleaseChecks(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        checks.load_site(SITE, TAG)
        cls.environment = {'deployment_branch_policy': {'protected_branches': False, 'custom_branch_policies': True}}
        cls.release = {'tag_name': TAG, 'draft': False, 'assets': [
            {'name': name, 'size': (SITE/name).stat().st_size,
             'digest': 'sha256:' + checks.build.digest((SITE/name).read_bytes()),
             'browser_download_url': RELEASE+name} for name in checks.FILES]}

    def fake_download(self, url):
        if url.startswith(RELEASE):
            return (SITE/url[len(RELEASE):]).read_bytes()
        if url == BASE:
            return (SITE/'index.html').read_bytes()
        return (SITE/url[len(BASE):]).read_bytes()

    def test_valid_live_site_and_release(self):
        with patch.object(checks, 'github', return_value=self.release), patch.object(checks, 'read_url', side_effect=self.fake_download):
            checks.verify_live(SITE, REPO, TAG, BASE)

    def test_corrupt_live_firmware_fails_verification(self):
        manifest = json.loads((SITE/'installer-manifest.json').read_text(encoding='utf-8'))
        image = manifest['boards'][1]['images'][-1]
        bad = BASE+'firmware/'+image['path']
        def download(url):
            return b'corrupt firmware' if url == bad else self.fake_download(url)
        with patch.object(checks, 'github', return_value=self.release), patch.object(checks, 'read_url', side_effect=download):
            with self.assertRaisesRegex(ValueError, 'Live firmware checksum mismatch'):
                checks.verify_live(SITE, REPO, TAG, BASE)

    def test_release_download_mismatch_is_caught_before_live_verification(self):
        def download(url):
            return b'wrong HTML' if url == RELEASE+checks.FILES[0] else self.fake_download(url)
        with patch.object(checks, 'github', return_value=self.release), patch.object(checks, 'read_url', side_effect=download) as reader:
            with self.assertRaisesRegex(ValueError, 'Release download differs'):
                checks.verify_live(SITE, REPO, TAG, BASE)
            self.assertNotIn(unittest.mock.call(BASE), reader.call_args_list)

    def test_missing_release_asset_is_caught(self):
        release = copy.deepcopy(self.release)
        release['assets'].pop()
        with patch.object(checks, 'github', return_value=release), patch.object(checks, 'read_url', side_effect=self.fake_download):
            with self.assertRaisesRegex(ValueError, 'Missing or incorrect release asset'):
                checks.check_assets(SITE, REPO, TAG)

    def test_wrong_release_tag_is_rejected(self):
        with self.assertRaisesRegex(ValueError, 'Installer version differs'):
            checks.load_site(SITE, 'v0.0.0')

    def test_main_branch_permission_does_not_allow_a_release_tag(self):
        self.assertFalse(checks.tag_allowed(self.environment, [{'name': 'main', 'type': 'branch'}], TAG))
        self.assertFalse(checks.tag_allowed(self.environment, [{'name': TAG, 'type': 'branch'}], TAG))

    def test_only_matching_tag_permissions_are_accepted(self):
        self.assertTrue(checks.tag_allowed(self.environment, [{'name': TAG, 'type': 'tag'}], TAG))
        self.assertTrue(checks.tag_allowed(self.environment, [{'name': 'v1.*', 'type': 'tag'}], TAG))
        self.assertFalse(checks.tag_allowed(self.environment, [{'name': 'v0.0.0', 'type': 'tag'}], TAG))

    def run_preflight(self, rules, release=None, remote_commit=None):
        def api(repo, path, method='GET', data=None):
            self.assertEqual(method, 'GET', 'Preflight must never change protection rules or publish')
            if path == 'environments/github-pages':
                return self.environment
            if 'deployment-branch-policies?' in path:
                return {'total_count': len(rules), 'branch_policies': rules}
            raise AssertionError(path)
        with patch.object(checks, 'github', side_effect=api), patch.object(checks, 'optional_github', return_value=release), patch.object(checks, 'tag_commit', return_value=remote_commit):
            checks.preflight(SITE, REPO, TAG, publishing=True)

    def test_blocked_tag_fails_before_publishing_and_does_not_modify_rules(self):
        with self.assertRaisesRegex(ValueError, 'not allowed to deploy'):
            self.run_preflight([{'name': 'main', 'type': 'branch'}])

    def test_allowed_new_tag_passes_read_only_preflight(self):
        self.run_preflight([{'name': TAG, 'type': 'tag'}])

    def test_published_release_cannot_be_overwritten(self):
        with self.assertRaisesRegex(ValueError, 'overwrite an already published'):
            self.run_preflight([{'name': TAG, 'type': 'tag'}], release=self.release)

    def test_moved_tag_cannot_publish_a_different_commit(self):
        with self.assertRaisesRegex(ValueError, 'different source commit'):
            self.run_preflight([{'name': TAG, 'type': 'tag'}], remote_commit='0'*40)


if __name__ == '__main__':
    unittest.main()
