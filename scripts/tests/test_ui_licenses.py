"""UI license metadata stays complete, verifiable and included in releases."""
import gzip
import hashlib
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location('ui_release_licenses', ROOT / 'scripts/package_ui_licenses.py')
legal = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(legal)


class UiLicenseTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix='xiaoke-ui-license-test-')
        self.addCleanup(self.temporary.cleanup)
        self.folder = Path(self.temporary.name)
        self.root = self.folder / 'source'
        self.records = legal.payload(ROOT)[1]
        for record in self.records:
            target = self.root / record['path']
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / record['path'], target)
        self.text = legal.firmware_payload(self.root)
        self.stored = legal.stored_payload(self.root)
        self.image = b'ESP image prefix\0' + self.stored + b'\0image suffix'

    def test_complete_ui_licenses_round_trip_as_deterministic_standard_gzip(self):
        self.assertEqual(self.stored, legal.stored_payload(self.root))
        offset = len(legal.MAGIC)
        plain_size, gzip_size, digest = legal.HEADER.unpack_from(self.stored, offset)
        compressed = self.stored[offset + legal.HEADER.size:]
        self.assertEqual(len(compressed), gzip_size)
        self.assertEqual(gzip.decompress(compressed), self.text)
        self.assertEqual(plain_size, len(self.text))
        self.assertEqual(digest, hashlib.sha256(self.text).digest())
        self.assertEqual(legal.extract(self.image).encode(), self.text)
        for relative in legal.UI_LICENSE_FILES:
            with self.subTest(file=relative):
                original = (self.root / relative).read_text().replace('\r\n', '\n').rstrip()
                self.assertIn(original, legal.extract(self.image))
        readme = (self.root / 'licenses/Adafruit-GFX-README.md').read_text()
        required = 'All text above must be included in any redistribution.'
        self.assertIn(readme[:readme.index(required) + len(required)], legal.extract(self.image))

    def test_missing_required_license_rejects_generation(self):
        for relative in (*legal.UI_LICENSE_FILES, 'licenses/Adafruit-GFX-README.md',
                         'main/network/wifi_portal/ICONS-SOURCE.json'):
            path = self.root / relative
            original = path.read_bytes()
            with self.subTest(file=relative):
                path.unlink()
                with self.assertRaisesRegex(ValueError, 'Missing required'):
                    legal.stored_payload(self.root)
                path.write_bytes(original)

    def test_missing_stale_and_corrupt_embedded_notices_reject_verification(self):
        for image in (b'old firmware', self.image[:-15], self.text):
            with self.subTest(image_size=len(image)):
                with self.assertRaises(ValueError):
                    legal.verify_embedded(image, self.root)
        legal.verify_embedded(self.image, self.root)
        path = self.root / 'main/ui/fonts/LICENSE.txt'
        path.write_bytes(path.read_bytes() + b'\nRequired updated copyright notice\n')
        with self.assertRaisesRegex(ValueError, 'current complete UI license'):
            legal.verify_embedded(self.image, self.root)

    def test_extraction_rejects_bad_gzip_lengths_hash_and_truncation(self):
        offset = len(legal.MAGIC)
        plain_size, gzip_size, digest = legal.HEADER.unpack_from(self.stored, offset)
        compressed = self.stored[offset + legal.HEADER.size:]
        cases = {
            'truncated header': legal.MAGIC + b'bad',
            'truncated gzip': self.stored[:-3],
            'wrong plain length': legal.MAGIC + legal.HEADER.pack(plain_size + 1, gzip_size, digest) + compressed,
            'wrong gzip length': legal.MAGIC + legal.HEADER.pack(plain_size, gzip_size + 1, digest) + compressed,
            'gzip length includes padding': legal.MAGIC + legal.HEADER.pack(plain_size, gzip_size + 1, digest) + compressed + b'\0',
            'wrong SHA256': legal.MAGIC + legal.HEADER.pack(plain_size, gzip_size, bytes(32)) + compressed,
            'bad gzip': legal.MAGIC + legal.HEADER.pack(plain_size, gzip_size, digest) + b'!' * gzip_size,
        }
        corrupted = bytearray(self.stored)
        corrupted[-12] ^= 0x20
        cases['corrupt compressed content'] = bytes(corrupted)
        for label, image in cases.items():
            with self.subTest(error=label):
                with self.assertRaises(ValueError):
                    legal.extract(image)

    def make_output(self):
        output = self.folder / 'dist'
        (output / 'factory').mkdir(parents=True)
        (output / 'base.bin').write_bytes(self.image)
        (output / 'factory/factory.bin').write_bytes(self.image)
        (output / 'factory/full.bin').write_bytes(b'full flash\0' + self.image)
        for name in ('base.json', 'build.json', 'partitions.csv', 'base-source-partitions.csv'):
            (output / name).write_text('{}\n')
        (output / 'factory/recovery.json').write_text('{}\n')
        return output

    def test_both_release_zips_preserve_verbatim_notice_files_and_extractable_firmware(self):
        output = self.make_output()
        legal.package_sidecars(self.root, output)
        first_hashes = []
        for name in ('base-with-licenses.zip', 'factory-with-licenses.zip'):
            first_hashes.append(hashlib.sha256((output / name).read_bytes()).hexdigest())
            with self.subTest(archive=name), zipfile.ZipFile(output / name) as archive:
                self.assertEqual(archive.read('THIRD_PARTY_NOTICES.txt'), legal.payload(self.root)[0])
                for record in self.records:
                    with self.subTest(file=record['path']):
                        self.assertEqual(archive.read('legal/' + record['path']), (self.root / record['path']).read_bytes())
                index = json.loads(archive.read('legal/index.json'))
                self.assertEqual(index['embedded_stored_bytes'], len(self.stored))
                self.assertEqual(index['embedded_text_sha256'], hashlib.sha256(self.text).hexdigest())
                self.assertIn('extract-ui-licenses.py', archive.namelist())
                binary = 'base.bin' if name.startswith('base-') else 'factory.bin'
                self.assertEqual(legal.extract(archive.read(binary)).encode(), self.text)
                legal.verify_embedded(archive.read(binary), self.root)
        extracted = subprocess.check_output([sys.executable, str(output / 'extract-ui-licenses.py'),
                                             '--extract', str(output / 'base.bin')])
        self.assertEqual(extracted, self.text)
        legal.package_sidecars(self.root, output)
        self.assertEqual(first_hashes, [hashlib.sha256((output / name).read_bytes()).hexdigest()
                                       for name in ('base-with-licenses.zip', 'factory-with-licenses.zip')])

    def test_recovery_image_without_license_metadata_rejects_packaging(self):
        output = self.make_output()
        (output / 'factory/full.bin').write_bytes(b'recovery without licenses')
        with self.assertRaisesRegex(ValueError, 'current complete UI license'):
            legal.package_sidecars(self.root, output)

    def test_duplicate_text_preserves_all_source_paths_and_original_files(self):
        first = self.root / 'components/test-first/LICENSE'
        second = self.root / 'optional_components/test-second/LICENSE'
        for path in (first, second):
            path.parent.mkdir(parents=True)
            path.write_bytes(b'Unique license text to deduplicate.\r\n')
        aggregate, records = legal.payload(self.root)
        self.assertEqual(aggregate.count(b'Unique license text to deduplicate.\n'), 1)
        expected = {'components/test-first/LICENSE', 'optional_components/test-second/LICENSE'}
        self.assertTrue(expected.issubset({record['path'] for record in records}))
        output = self.folder / 'notices'
        legal.write_sidecars(self.root, output)
        for relative in expected:
            self.assertEqual((output / 'legal' / relative).read_bytes(), (self.root / relative).read_bytes())


if __name__ == '__main__':
    unittest.main()
