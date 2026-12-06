"""Guard the one permitted difference between a hosted and released installer."""
import unittest
import build


class DownloadLinkChecks(unittest.TestCase):
    def test_only_download_href_changes(self):
        raw = b'<title>Same</title><a href="SignalScout-1.21.0-Offline-Flasher.html" download>Download</a><script>unchanged</script>'
        expected = b'<title>Same</title><a href="SignalScout-Offline-Flasher.html" download>Download</a><script>unchanged</script>'
        self.assertEqual(build.release_index(raw, 'SignalScout-1.21.0-Offline-Flasher.html', 'SignalScout-Offline-Flasher.html'), expected)

    def test_duplicate_or_missing_download_is_rejected(self):
        link = b'<a href="version.html" download>Download</a>'
        for raw in (b'<p>No link</p>', link+link):
            with self.assertRaises(ValueError):
                build.release_index(raw, 'version.html', 'original.html')

    def test_versioned_release_needs_no_normalization(self):
        raw = b'<a href="version.html" download>Download</a>'
        self.assertEqual(build.release_index(raw, 'version.html', 'version.html'), raw)


if __name__ == '__main__':
    unittest.main()
