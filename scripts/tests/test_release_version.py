import argparse
import importlib.util
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('version_build', ROOT / 'scripts/build_board.py')
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


class ReleaseVersionTest(unittest.TestCase):
    def test_release_image_preserves_the_installed_update_family(self):
        from artifact import validate_image
        from scripts.package_base import TRANSITION_PROJECT_NAME
        from test_contracts import image

        cmake = (ROOT / 'CMakeLists.txt').read_text()
        name = re.search(r'^\s+project\((\w+)\)$', cmake, re.MULTILINE)[1]
        self.assertEqual(name, 'xiaoke_esp32_core')
        data = image()
        data[80:80 + len(name)] = name.encode('ascii')
        self.assertEqual(validate_image(data, 'esp32s3', 512, project_name=TRANSITION_PROJECT_NAME)[0], '1.0.0')
        renamed = b'xiaoke_esp32_launcher'
        data[80:80 + len(renamed)] = renamed
        with self.assertRaisesRegex(ValueError, 'installed update family'):
            validate_image(data, 'esp32s3', 512, project_name=TRANSITION_PROJECT_NAME)

    def test_family_identity_uses_the_launcher_code(self):
        from artifact import launcher_image_identity
        from test_contracts import image

        data = image()
        descriptor = b'XKOTA001\x02test-launcher\x00'
        data[288:288 + len(descriptor)] = descriptor
        self.assertEqual(launcher_image_identity(data, 'test-launcher'), 2)
        with self.assertRaisesRegex(ValueError, 'launcher code'):
            launcher_image_identity(data, 'another-launcher')
        data[296] = 1
        with self.assertRaisesRegex(ValueError, 'cleanup marker'):
            launcher_image_identity(data, 'test-launcher')
        data[362:370] = b'XKCLN001'
        self.assertEqual(launcher_image_identity(data, 'test-launcher'), 1)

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
