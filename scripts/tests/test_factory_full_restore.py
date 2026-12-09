"""Verify full recovery validation before esptool is called."""
import hashlib
import json
from pathlib import Path
import runpy
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
BOARD = 'guition-jc4827w543'
FLASH_MB = 4
IMAGE = b'\xff' * (FLASH_MB << 20)


class FullRestore(unittest.TestCase):
    def setUp(self):
        directory = TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.folder = Path(directory.name)
        self.image = self.folder / 'full.bin'
        self.image.write_bytes(IMAGE)
        self.flash = {'extra_esptool_args': {'chip': 'esp32s3'},
                      'write_flash_args': ['--flash-size', '4MB']}
        self.recovery = {'target': 'esp32s3', 'supported_boards': [BOARD],
                         'size': len(IMAGE), 'sha256': hashlib.sha256(IMAGE).hexdigest(),
                         'recovery': {'full_image': True, 'flash_offset': 0, 'flash_size': len(IMAGE)}}

    def invoke(self, *, board=BOARD, flash_mb=FLASH_MB, rejected=False):
        (self.folder / 'flasher_args.json').write_text(json.dumps(self.flash))
        (self.folder / 'recovery.json').write_text(json.dumps(self.recovery))
        command = ['flash_factory.py', 'fake-port', str(self.folder), board, str(flash_mb)]
        with patch.object(sys, 'argv', command), patch('subprocess.run') as run:
            if rejected:
                with self.assertRaisesRegex(SystemExit, 'device was not written'):
                    runpy.run_path(str(ROOT / 'scripts/flash_factory.py'), run_name='__main__')
                run.assert_not_called()
            else:
                runpy.run_path(str(ROOT / 'scripts/flash_factory.py'), run_name='__main__')
                run.assert_called_once()
                args = run.call_args.args[0]
                self.assertEqual(args[-2:], ['0x0', str(self.image.resolve())])
                self.assertNotIn('0x20000', args)

    def test_complete_image_starts_at_zero(self):
        self.invoke()

    def test_hash_mismatch_never_touches_device(self):
        self.recovery['sha256'] = 'bad'
        self.invoke(rejected=True)

    def test_same_chip_other_variant_is_rejected(self):
        self.invoke(board='guition-jc4827w543-ext-amp', rejected=True)

    def test_chip_is_validated_against_the_board_catalog(self):
        self.recovery['target'] = self.flash['extra_esptool_args']['chip'] = 'esp32c6'
        self.invoke(rejected=True)

    def test_short_image_and_wrong_flash_setting_are_rejected(self):
        with self.subTest(reason='flash settings'):
            self.flash['write_flash_args'] = ['--flash-size', '16MB']
            self.invoke(rejected=True)
        with self.subTest(reason='selected capacity'):
            self.flash['write_flash_args'] = ['--flash-size', '4MB']
            self.invoke(flash_mb=16, rejected=True)
        with self.subTest(reason='self-consistent image one byte short'):
            shorter = IMAGE[:-1]
            self.image.write_bytes(shorter)
            self.recovery['sha256'] = hashlib.sha256(shorter).hexdigest()
            self.recovery['size'] = self.recovery['recovery']['flash_size'] = len(shorter)
            self.invoke(rejected=True)
