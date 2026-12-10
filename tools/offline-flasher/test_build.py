"""Check board packages and reject unsafe cross-board flash layouts."""
import copy
import json
import tempfile
import unittest
from pathlib import Path
import build


class BoardPackages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.boards = [build.load_board(board) for board in build.BOARDS]

    def test_all_four_board_packages(self):
        self.assertEqual(len(self.boards), 4)
        for board in self.boards:
            with self.subTest(board=board['id']):
                build.check_layout(board, board['images'])
                self.assertEqual(len(board['images']), 4 if board['layout'] == 'ota' else 3)

    def test_wrong_flash_size_is_rejected(self):
        for board in self.boards:
            wrong = {**board, 'flashMB': 4 if board['flashMB'] == 16 else 16}
            with self.assertRaisesRegex(ValueError, 'image for'):
                build.check_layout(wrong, board['images'])

    def test_ota_initialization_is_required(self):
        board = self.boards[-1]
        with self.assertRaisesRegex(ValueError, 'addresses'):
            build.check_layout(board, [image for image in board['images'] if image['address'] != 0xf000])

    def test_wrong_partition_layout_is_rejected(self):
        headless = self.boards[-1]
        images = copy.deepcopy(headless['images'])
        images[1]['data'] = self.boards[0]['images'][1]['data']
        with self.assertRaisesRegex(ValueError, 'partition map'):
            build.check_layout(headless, images)

    def test_oversize_and_wrong_offset_are_rejected(self):
        board = self.boards[0]
        images = copy.deepcopy(board['images'])
        images[0]['address'] = 0
        with self.assertRaisesRegex(ValueError, 'addresses'):
            build.check_layout(board, images)
        images = copy.deepcopy(board['images'])
        images[-1]['data'] += bytes(0x200001)
        with self.assertRaisesRegex(ValueError, 'exceeds'):
            build.check_layout(board, images)

    def test_corrupt_binary_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            (folder/'app.bin').write_bytes(b'changed')
            (folder/'SHA256SUMS.txt').write_text('0'*64+'  app.bin\n')
            with self.assertRaisesRegex(ValueError, 'checksum mismatch'):
                build.read_release(folder, 'app.bin')

    def test_confirmations_apply_only_to_the_exact_package(self):
        for board, loaded in zip(build.BOARDS, self.boards):
            self.assertEqual(loaded['status'], 'Experimental' if board['layout']=='ota' else 'Stable')
            records = {board['id']: {'status': 'Tested', 'evidence': 'Unit-test fixture only',
                       'images': {f"0x{image['address']:X}": build.digest(image['data']) for image in loaded['images']}}}
            self.assertEqual(build.hardware_validation(board, loaded['images'], records)[0], 'Tested')
            for index in range(len(loaded['images'])):
                with self.subTest(board=board['id'], image=index):
                    changed = copy.deepcopy(loaded['images'])
                    data = bytearray(changed[index]['data'])
                    data[-1] ^= 1
                    changed[index]['data'] = bytes(data)
                    status, confirmation = build.hardware_validation(board, changed, records)
                    self.assertEqual(status, 'Experimental' if board['layout']=='ota' else 'Stable')
                    self.assertIsNone(confirmation)

    def test_missing_confirmation_cannot_keep_tested_label(self):
        board = {**build.BOARDS[1], 'status': 'Tested'}
        status, confirmation = build.hardware_validation(board, self.boards[1]['images'], {})
        self.assertEqual(status, 'Stable')
        self.assertIsNone(confirmation)

    def test_another_valid_16mb_application_does_not_inherit_released_status(self):
        with tempfile.TemporaryDirectory() as directory:
            alternative = Path(directory)/'signal_scout.bin'
            data = bytearray(self.boards[0]['images'][-1]['data'])
            data[-1] ^= 1   # same version, different application
            alternative.write_bytes(data)
            (alternative.parent/'SHA256SUMS.txt').write_text(f'{build.digest(data)}  {alternative.name}\n')
            changed = build.load_board(build.BOARDS[0], app_override=alternative)
        self.assertEqual(changed['status'], 'Stable')
        self.assertIsNone(changed['hardwareConfirmation'])
        self.assertNotIn('Released firmware', changed['note'])

    def test_application_from_another_version_is_rejected(self):
        other = next(board for board in self.boards if board['version'] != self.boards[0]['version'])
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory)/'signal_scout.bin'
            data = other['images'][-1]['data']
            app.write_bytes(data)
            (app.parent/'SHA256SUMS.txt').write_text(f'{build.digest(data)}  {app.name}\n')
            with self.assertRaises(ValueError):
                build.load_board(build.BOARDS[0], app_override=app)


if __name__ == '__main__':
    unittest.main()
