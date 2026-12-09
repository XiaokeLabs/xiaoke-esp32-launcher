import argparse
import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('version_build', ROOT / 'scripts/build_board.py')
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


class ReleaseVersionTest(unittest.TestCase):
    def test_sdk_version_field_and_semver_boundaries(self):
        for value in ['1.1.0', '1.0.99-lab.1', '2.0.0-rc.10+build.001', '0.0.0',
                      '1.0.0-' + 'x' * 25]:
            with self.subTest(value=value):
                self.assertEqual(build.release_version(value), value)
        for value in ['', '1', '1.2', 'v1.2.3', '../1.2.3', '01.2.3', '1.2.3-',
                      '1.2.3-01', '1.2.3-a.00', '1.2.3-a..b', '1.2.3\n',
                      '1.2.3+测试', '1.0.0-' + 'x' * 26]:
            with self.subTest(value=value):
                with self.assertRaises(argparse.ArgumentTypeError):
                    build.release_version(value)


if __name__ == '__main__':
    unittest.main()
