"""Each ESP bin has one locale; host previews keep their independent set."""
import json
import importlib.util
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
LANGS = ('en', 'zh-CN', 'ja', 'zh-TW', 'ko', 'de', 'fr', 'es', 'pt-BR', 'ru')


class SingleLanguageI18nTests(unittest.TestCase):
    def generate(self, output, *selection):
        return subprocess.run([sys.executable, str(ROOT / 'i18n/scripts/gen_device_i18n.py'),
                               '--locales', str(ROOT / 'i18n/locales'),
                               '--out-dir', str(output), *selection],
                              capture_output=True, text=True)

    def test_each_firmware_locale_has_one_table_and_cannot_switch(self):
        compiler = os.environ.get('CC') or shutil.which('cc')
        self.assertTrue(compiler)
        with tempfile.TemporaryDirectory() as temporary:
            for lang in LANGS:
                with self.subTest(language=lang):
                    folder = Path(temporary) / lang
                    result = self.generate(folder, '--single-lang', lang, '--compact-keys')
                    self.assertEqual(result.returncode, 0, result.stderr)
                    source = (folder / 'i18n_strings.c').read_text()
                    symbol = lang.replace('-', '_')
                    self.assertEqual(set(re.findall(r'static const char \*const k_str_(\w+)\[', source)), {symbol})
                    self.assertEqual(set(re.findall(r'static const char \*const k_ui_(\w+)\[', source)) - {'sources'}, {symbol})
                    locale = json.loads((ROOT / f'i18n/locales/{lang}.json').read_text())
                    literal = lambda text: json.dumps(text, ensure_ascii=False)
                    compact = locale.get('ui_compact', {})
                    cases = '\n'.join('    {' + ','.join(literal(value) for value in
                        (key, value, compact.get(key, value))) + '},'
                        for key, value in locale['ui'].items())
                    compact_cases = '\n'.join('    {' + ','.join(literal(value) for value in
                        (key, locale['ui'][key], value)) + '},'
                        for key, value in compact.items())
                    harness = folder / 'check.c'
                    # Deliberately include the checked-in interface by absolute
                    # path, as a source-local quoted include can bypass -I order.
                    harness.write_text('''#include "SHARED_HEADER"
#include <assert.h>
#include <string.h>
_Static_assert(I18N_LANG_COUNT == 1, "firmware must expose one locale");
static const char *const cases[][3] = {
ALL_TRANSLATION_CASES
};
static const char *const compact_cases[][3] = {
COMPACT_TRANSLATION_CASES
    {0, 0, 0}
};
int main(void) {
    assert(!strcmp(I18N_BACKUP_LANG, EXPECTED_LANG));
    const char *requests[] = {"en", "zh-CN", "ja", "zh-TW", "ko", "de", "fr", "es", "pt-BR", "ru", "unknown", "", 0};
    for (unsigned i = 0; i < sizeof(requests) / sizeof(requests[0]); ++i) {
        i18n_set_lang(requests[i]);
        assert(!strcmp(i18n_current_lang(), EXPECTED_LANG));
        assert(!strcmp(i18n_lang_at(0), EXPECTED_LANG));
        assert(i18n_lang_at(1) == 0);
        assert(!strcmp(i18n_tr(I18N_READY), EXPECTED_READY));
        assert(!strcmp(i18n_text("Open"), EXPECTED_OPEN));
        assert(!strcmp(i18n_text("untranslated source key"), "untranslated source key"));
        for (unsigned j = 0; j < sizeof(cases) / sizeof(cases[0]); ++j)
            assert(!strcmp(i18n_text(cases[j][0]), cases[j][1]));
        for (unsigned j = 0; compact_cases[j][0]; ++j) {
            assert(!strcmp(i18n_compact(compact_cases[j][0]), compact_cases[j][2]));
            assert(!strcmp(i18n_compact(compact_cases[j][1]), compact_cases[j][2]));
        }
        assert(!strcmp(i18n_compact("untranslated source key"), "untranslated source key"));
    }
    assert(!strcmp(i18n_tr((i18n_key_t)-1), ""));
    assert(!strcmp(i18n_tr(I18N_KEY_COUNT), ""));
    assert(!strcmp(i18n_text(0), ""));
    assert(!strcmp(i18n_compact(0), ""));
    return 0;
}
'''.replace('SHARED_HEADER', str(ROOT / 'main/i18n/i18n_strings.h'))
                       .replace('ALL_TRANSLATION_CASES', cases)
                       .replace('COMPACT_TRANSLATION_CASES', compact_cases))
                    defines = ['-DXIAOKE_SINGLE_LANGUAGE=1', '-DI18N_DEFAULT_LANG=' + json.dumps(lang),
                               '-DEXPECTED_LANG=' + json.dumps(lang),
                               '-DEXPECTED_READY=' + json.dumps(locale['device']['ready'], ensure_ascii=False),
                               '-DEXPECTED_OPEN=' + json.dumps(locale['ui']['Open'], ensure_ascii=False)]
                    binary = folder / 'check'
                    compiled = subprocess.run([compiler, '-std=c11', '-Wall', '-Wextra', '-Werror',
                                               *defines, str(harness), str(folder / 'i18n_strings.c'),
                                               '-o', str(binary)], capture_output=True, text=True)
                    self.assertEqual(compiled.returncode, 0, compiled.stderr)
                    subprocess.run([str(binary)], check=True)

    def test_build_script_rejects_mislabeled_language_profiles(self):
        spec = importlib.util.spec_from_file_location('i18n_build_board', ROOT / 'scripts/build_board.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as temporary:
            config = Path(temporary) / 'sdkconfig'
            for lang in LANGS:
                symbol = lang.upper().replace('-', '_')
                config.write_text(f'CONFIG_I18N_DEFAULT_LANG_{symbol}=y\n')
                module.verify_language_profile(config, lang)
                for wrong in set(LANGS) - {lang}:
                    with self.assertRaises(ValueError):
                        module.verify_language_profile(config, wrong)
            config.write_text('CONFIG_I18N_DEFAULT_LANG_EN=y\nCONFIG_I18N_DEFAULT_LANG_JA=y\n')
            with self.assertRaises(ValueError):
                module.verify_language_profile(config, 'en')
            config.write_text('')
            with self.assertRaises(ValueError):
                module.verify_language_profile(config, 'en')

    def test_host_output_retains_preview_languages(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            result = self.generate(folder)
            self.assertEqual(result.returncode, 0, result.stderr)
            for name in ['i18n_strings.h', 'i18n_strings.c']:
                self.assertEqual((folder / name).read_bytes(), (ROOT / 'main/i18n' / name).read_bytes())

    def test_partial_or_multiple_single_locale_requests_fail_before_output(self):
        with tempfile.TemporaryDirectory() as temporary:
            for language in ['unknown', 'ja-JP', 'en,ja', '   ']:
                folder = Path(temporary) / language
                result = self.generate(folder, '--single-lang', language)
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse(folder.exists())

    def test_firmware_cannot_accidentally_link_host_translation_source(self):
        compiler = os.environ.get('CC') or shutil.which('cc')
        with tempfile.TemporaryDirectory() as temporary:
            result = subprocess.run([compiler, '-std=c11', '-Werror',
                                     '-DXIAOKE_SINGLE_LANGUAGE=1', '-DI18N_DEFAULT_LANG="en"',
                                     '-c', str(ROOT / 'main/i18n/i18n_strings.c'),
                                     '-o', str(Path(temporary) / 'bad.o')],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('build-local single-language', result.stderr)


if __name__ == '__main__':
    unittest.main()
