"""Check release matrix evidence and packaged inputs without a firmware build."""
import hashlib
import json
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from zipfile import ZipFile

from test_contracts import image, table_binary

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
import build_ui_matrix as matrix
from build_ui_matrix import collect_receipts, verify_packages
from layout import FACTORY_GROWTH_RESERVE, base_update_source_csv, layout_id, partition_csv
from package_ui_licenses import package_sidecars, stored_payload


ROW = {'ota_identity': 2, 'board': 'guition-jc4827w543', 'language': 'zh-CN', 'theme': 'light', 'flash_mb': 4}


def digest(data):
    return hashlib.sha256(data).hexdigest()


class MatrixPackageTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        cls.fixture = Path(directory.name)
        factory = cls.fixture / 'factory'
        factory.mkdir()
        raw = image()
        descriptor = b'XKOTA001\x02test-launcher\x00'
        raw[288:288 + len(descriptor)] = descriptor
        app = bytes(raw) + stored_payload(ROOT)
        cls.app = app
        csv = partition_csv(ROW['flash_mb'])
        (cls.fixture / 'partitions.csv').write_text(csv)
        source = base_update_source_csv(ROW['flash_mb'], len(app))
        (cls.fixture / 'base-source-partitions.csv').write_text(source)
        (cls.fixture / 'build.json').write_text('{}')
        factory_size = next(int(line.split(',')[4], 0) for line in csv.splitlines()
                            if line.startswith('factory,'))
        flash = bytearray(b'\xff' * (ROW['flash_mb'] << 20))
        table = table_binary(csv)
        flash[0x8000:0x8000 + len(table)] = table
        flash[0x20000:0x20000 + len(app)] = app
        source_offset = 0x20000 + factory_size
        ota = bytearray(b'\xff' * source_offset) + app
        source_table = table_binary(source)
        ota[0x8000:0x8000 + len(source_table)] = source_table
        identity = {'base_code':'test-launcher', 'ota_identity':2, 'target': 'esp32s3', 'supported_boards': [ROW['board']],
                    'language': ROW['language'], 'theme': ROW['theme']}
        (cls.fixture / 'base.bin').write_bytes(ota)
        (cls.fixture / 'base.json').write_text(json.dumps({
            **identity, 'size': len(ota), 'sha256': digest(ota), 'layout_id': layout_id(source),
            'install': {'app': {'source_offset': source_offset, 'image_size': len(app), 'sha256': digest(app)}},
        }))
        (factory / 'factory.bin').write_bytes(app)
        (factory / 'full.bin').write_bytes(flash)
        (factory / 'recovery.json').write_text(json.dumps({
            **identity, 'size': len(flash), 'sha256': digest(flash),
            'factory_size': factory_size, 'layout_id': layout_id(csv),
            'recovery': {'full_image': True, 'flash_offset': 0, 'flash_size': len(flash)},
        }))
        package_sidecars(ROOT, cls.fixture)

    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.folder = Path(directory.name)
        for path in self.fixture.glob('*.zip'):
            (self.folder / path.name).write_bytes(path.read_bytes())

    def rewrite(self, package, member, transform):
        path = self.folder / f'{package}-with-licenses.zip'
        with ZipFile(path) as archive:
            members = {name: archive.read(name) for name in archive.namelist()}
        changed = transform(members[member])
        with ZipFile(path, 'w') as archive:
            for name, value in members.items():
                if name != member or changed is not None:
                    archive.writestr(name, changed if name == member else value)

    def test_verifies_identity_distinct_images_and_licenses(self):
        result = verify_packages(self.folder, ROW, 'esp32s3')
        self.assertEqual(result['app_sha256'], digest(self.app))
        self.assertEqual(result['image_bytes'], len(self.app))
        self.assertNotEqual(result['base_sha256'], result['recovery_sha256'])
        self.assertEqual(result['licenses_sha256'], digest(stored_payload(ROOT)))

    def test_verify_single_format_without_sibling_archive(self):
        for kind, omitted, expected in (('factory', 'base', 'recovery_sha256'), ('ota', 'factory', 'base_sha256')):
            with self.subTest(kind=kind), tempfile.TemporaryDirectory() as tmp:
                folder = Path(tmp)
                for path in self.fixture.glob('*.zip'):
                    if path.name != omitted + '-with-licenses.zip':
                        (folder / path.name).write_bytes(path.read_bytes())
                result = verify_packages(folder, ROW, 'esp32s3', kind)
                self.assertIn(expected, result)
                self.assertEqual(result['app_sha256'], digest(self.app))

    def test_rejects_wrong_board_language_theme_or_chip(self):
        for name, value in (('board', 'guition-jc4827w543-ext-amp'), ('language', 'en'), ('theme', 'mono')):
            with self.subTest(name=name), self.assertRaisesRegex(ValueError, 'metadata'):
                verify_packages(self.folder, {**ROW, name: value}, 'esp32s3')
        with self.assertRaisesRegex(ValueError, 'metadata'):
            verify_packages(self.folder, ROW, 'esp32c6')

    def test_rejects_bad_image_digest_and_missing_license(self):
        self.rewrite('factory', 'THIRD_PARTY_NOTICES.txt', lambda _: None)
        with self.assertRaisesRegex(KeyError, 'THIRD_PARTY_NOTICES'):
            verify_packages(self.folder, ROW, 'esp32s3')
        self.rewrite('base', 'base.bin', lambda data: data + b'extra')
        with self.assertRaisesRegex(ValueError, 'image size or digest'):
            verify_packages(self.folder, ROW, 'esp32s3')

    def test_rejects_persistent_data_even_with_matching_recovery_digest(self):
        with ZipFile(self.folder / 'factory-with-licenses.zip') as archive:
            clean = archive.read('full.bin')
        for offset in (0x9000, 0x12000, 0x20000 + len(self.app), len(clean) - 1):
            with self.subTest(offset=offset):
                dirty = bytearray(clean)
                dirty[offset] = 0
                self.rewrite('factory', 'full.bin', lambda _: dirty)
                self.rewrite('factory', 'recovery.json',
                             lambda raw: json.dumps({**json.loads(raw), 'sha256': digest(dirty)}))
                with self.assertRaisesRegex(ValueError, 'outside'):
                    verify_packages(self.folder, ROW, 'esp32s3', 'factory')

    def test_rejects_inconsistent_ota_source_envelope(self):
        self.rewrite('base', 'base-source-partitions.csv', lambda _: b'')
        with self.assertRaisesRegex(ValueError, 'source layout'):
            verify_packages(self.folder, ROW, 'esp32s3', 'ota')

    def test_rejects_invalid_full_recovery_metadata(self):
        for change in ({'full_image': False}, {'flash_offset': 0x20000}, {'flash_size': (4 << 20) - 1}):
            with self.subTest(change=change):
                def replace_contract(raw):
                    metadata = json.loads(raw)
                    metadata['recovery'] = {'full_image': True, 'flash_offset': 0, 'flash_size': 4 << 20, **change}
                    return json.dumps(metadata)

                self.rewrite('factory', 'recovery.json', replace_contract)
                with self.assertRaisesRegex(ValueError, 'complete recovery'):
                    verify_packages(self.folder, ROW, 'esp32s3')


class MatrixReceiptTests(unittest.TestCase):
    def test_report_rejects_duplicates_other_identity_stale_source_and_missing_reserve(self):
        row = {**ROW, 'board': 'bread-compact-wifi-s3cam-st7789-240x240-4key', 'flash_mb': 16}
        source = digest(b'source')
        good = {**row, 'source_sha256': source, 'status': 'passed', 'image_bytes': 20,
                'factory_free_bytes': FACTORY_GROWTH_RESERVE}
        for name in ('app', 'base', 'recovery', 'licenses'):
            good[f'{name}_sha256'] = digest(name.encode())
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            first = folder / 'a'
            first.mkdir()
            (first / 'verification.json').write_text(json.dumps(good))
            rows = [row, {**row, 'theme': 'dark'}]
            for name, change, reason in (
                    ('b', {}, 'duplicate receipt'),
                    ('c', {'theme': 'dark', 'source_sha256': digest(b'old')}, 'source fingerprint'),
                    ('d', {'theme': 'dark', 'factory_free_bytes': FACTORY_GROWTH_RESERVE - 1}, 'size, reserve'),
                    ('e', {'board': 'different-board'}, 'unexpected build')):
                path = folder / name
                path.mkdir()
                (path / 'verification.json').write_text(json.dumps({**good, **change}))
            report = collect_receipts(rows, folder, source)
            self.assertEqual((report['passed'], report['expected']), (1, 2))
            self.assertEqual(report['missing'], [f"{row['board']}/{row['language']}/dark"])
            self.assertEqual(len(report['failures']), 4)
            for error, expected in zip(report['failures'], ('duplicate receipt', 'source fingerprint',
                                                           'size, reserve', 'unexpected build')):
                self.assertIn(expected, error['error'])


class MatrixSourceTests(unittest.TestCase):
    def setUp(self):
        self.enterContext(patch.object(matrix.shutil, 'disk_usage',
                                       return_value=SimpleNamespace(free=4 * 1024 ** 3)))

    def setup_cli(self, root):
        (root / 'catalog').mkdir()
        (root / 'catalog/base-boards.json').write_text(json.dumps({
            'variants': [{'name': ROW['board'], 'target': 'esp32s3'}],
        }))
        return ['build_ui_matrix.py', '--output', str(root / 'output')]

    def test_resume_rebuilds_receipts_with_wrong_identity_or_flash_capacity(self):
        verified = {'image_bytes': 20, 'factory_free_bytes': 1024}
        verified.update({name + '_sha256': digest(name.encode())
                         for name in ('app', 'base', 'recovery', 'licenses')})
        for change in ({'board': 'other'}, {'language': 'en'}, {'theme': 'dark'}, {'flash_mb': 16}):
            with self.subTest(change=change), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                args = self.setup_cli(root)
                folder = root / 'output' / ROW['board'] / ROW['language'] / ROW['theme']
                folder.mkdir(parents=True)
                receipt = folder / 'verification.json'
                receipt.write_text(json.dumps({**ROW, **verified, 'source_sha256': 'current',
                                               'status': 'passed', **change}))
                with (patch.object(sys, 'argv', args), patch.object(matrix, 'ROOT', root),
                      patch.object(matrix.subprocess, 'check_output', return_value=json.dumps([ROW])),
                      patch.object(matrix, 'release_fingerprint', return_value='current'),
                      patch.object(matrix.subprocess, 'run') as compiler,
                      patch.object(matrix, 'verify_packages', return_value=verified)):
                    matrix.main()
                    compiler.assert_called_once()
                saved = json.loads(receipt.read_text())
                self.assertEqual(saved['status'], 'passed')
                self.assertTrue(all(saved[key] == ROW[key] for key in ROW))

    def test_source_change_before_row_prevents_compiler_start(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            args = self.setup_cli(root)
            with (patch.object(sys, 'argv', args), patch.object(matrix, 'ROOT', root),
                  patch.object(matrix.subprocess, 'check_output', return_value=json.dumps([ROW])),
                  patch.object(matrix, 'release_fingerprint', side_effect=['initial', 'changed']),
                  patch.object(matrix.subprocess, 'run') as compiler):
                with self.assertRaisesRegex(SystemExit, 'Source changed'):
                    matrix.main()
                compiler.assert_not_called()

    def test_source_change_during_compile_cannot_write_a_passed_receipt(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            args = self.setup_cli(root)
            source = ['initial']
            def compile_changed(*args, **kwargs):
                source[0] = 'changed'
            with (patch.object(sys, 'argv', args), patch.object(matrix, 'ROOT', root),
                  patch.object(matrix.subprocess, 'check_output', return_value=json.dumps([ROW])),
                  patch.object(matrix, 'release_fingerprint', side_effect=lambda: source[0]),
                  patch.object(matrix.subprocess, 'run', side_effect=compile_changed),
                  patch.object(matrix, 'verify_packages', return_value={})):
                with self.assertRaisesRegex(SystemExit, 'Source changed'):
                    matrix.main()
            receipt = json.loads((root / 'output' / ROW['board'] / 'zh-CN/light/verification.json').read_text())
            self.assertEqual(receipt['status'], 'failed')
            self.assertIn('Source changed during this build', receipt['error'])

    def test_source_change_during_collection_prevents_success_report(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            args = self.setup_cli(root) + ['--collect-receipts', str(root / 'input')]
            source = ['initial']
            def collect_changed(*args):
                source[0] = 'changed'
                return {}
            with (patch.object(sys, 'argv', args), patch.object(matrix, 'ROOT', root),
                  patch.object(matrix.subprocess, 'check_output', return_value=json.dumps([ROW])),
                  patch.object(matrix, 'release_fingerprint', side_effect=lambda: source[0]),
                  patch.object(matrix, 'collect_receipts', side_effect=collect_changed)):
                with self.assertRaisesRegex(SystemExit, 'Source changed while collecting'):
                    matrix.main()
            self.assertFalse((root / 'output/release-verification.json').exists())
