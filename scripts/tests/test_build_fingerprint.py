"""Embedded provisioning pages are firmware inputs, not merely build assets."""
import importlib.util
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]

class BuildFingerprintTests(unittest.TestCase):
    def test_every_main_embed_is_in_matrix_source_fingerprint(self):
        sys.path.insert(0, str(ROOT / 'scripts'))
        try:
            spec = importlib.util.spec_from_file_location('voice_build_inputs', ROOT / 'scripts/build_voice_matrix.py')
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
        finally:
            sys.path.pop(0)
        block = re.search(r'\bEMBED_FILES\s+(.*?)\s+REQUIRES\b', (ROOT / 'main/CMakeLists.txt').read_text(), re.S)
        self.assertIsNotNone(block)
        embeds = [ROOT / 'main' / name for name in re.findall(r'"([^"]+)"', block[1])]
        self.assertTrue(embeds)
        inputs = set(module.source_files())
        for include in re.findall(r'^rsource "([^"]+)"', (ROOT / 'main/Kconfig.projbuild').read_text(), re.M):
            self.assertIn(ROOT / 'main' / include, inputs)
        for path in embeds:
            with self.subTest(file=path.name):
                self.assertTrue(path.is_file())
                self.assertIn(path, inputs)

    def test_button_definitions_and_screen_tree_invalidate_matrix_resume(self):
        sys.path.insert(0,str(ROOT/'scripts'))
        try:
            spec=importlib.util.spec_from_file_location('button_build_inputs',ROOT/'scripts/build_voice_matrix.py')
            module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        finally:sys.path.pop(0)
        for relative in ['catalog/button-names.json','scripts/board_ui_tree.py']:
            self.assertIn(ROOT/relative,module.source_files())

    def test_checked_in_licenses_and_pinned_ascii_source_invalidate_resume(self):
        sys.path.insert(0, str(ROOT / 'scripts'))
        try:
            spec = importlib.util.spec_from_file_location('license_build_inputs', ROOT / 'scripts/build_voice_matrix.py')
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            from package_ui_licenses import inputs as license_inputs
            required = set(license_inputs(ROOT))
            required.update(ROOT / relative for relative in (
                'scripts/package_ui_licenses.py', 'scripts/generate_ascii_font.py',
                'main/ui/fonts/upstream/adafruit-glcdfont.c.txt',
            ))
            self.assertTrue(required.issubset(set(module.source_files())))
        finally:
            sys.path.pop(0)

    def test_locale_inputs_and_generator_invalidate_matrix_resume(self):
        sys.path.insert(0, str(ROOT / 'scripts'))
        try:
            spec = importlib.util.spec_from_file_location('locale_build_inputs', ROOT / 'scripts/build_voice_matrix.py')
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
        finally:
            sys.path.pop(0)
        inputs = set(module.source_files())
        for relative in ['i18n/scripts/gen_device_i18n.py', 'scripts/generate_language_font.py',
                         'scripts/generate_ui_symbols.py']:
            self.assertIn(ROOT / relative, inputs)
        for path in (ROOT / 'i18n/locales').glob('*.json'):
            self.assertIn(path, inputs)
