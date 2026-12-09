"""Validate every shipped locale and natural compact label before generation."""
from collections import defaultdict
import json
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]
LANGUAGES = ('en', 'zh-CN', 'ja', 'zh-TW', 'ko', 'de', 'fr', 'es', 'pt-BR', 'ru')
PRINTF = re.compile(r'%(?:\d+\$)?[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|ll|[hljztL])?[diuoxXfFeEgGaAcspn%]')


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError('Duplicate JSON key: ' + key)
        result[key] = value
    return result


def load(code):
    return json.loads((ROOT / 'i18n/locales' / (code + '.json')).read_text(),
                      object_pairs_hook=unique_object)


class LocaleQualityTests(unittest.TestCase):
    def test_all_ten_have_complete_device_and_ui_source_keys(self):
        english = load('en')
        self.assertEqual(len(english['device']), 17)
        for text in ("Scanning Wi-Fi...", "No Wi-Fi networks", "Wi-Fi password",
                     "W scans / S shows saved Wi-Fi", "Auto-open in %d s",
                     "Open in %d s", "%ds"):
            self.assertIn(text, english['ui'])
        self.assertIn('Installing', english['ui'])
        install_errors = ('Download failed. Retry', 'Package verification failed', 'Package checksum mismatch')
        for code in LANGUAGES:
            with self.subTest(language=code):
                locale = load(code)
                self.assertEqual(locale['meta']['code'], code)
                self.assertEqual(locale['meta']['dir'], 'ltr')
                self.assertTrue(locale['meta']['name'].strip())
                self.assertEqual(set(locale['device']), set(english['device']))
                self.assertEqual(set(locale['ui']), set(english['ui']))
                self.assertLessEqual(set(locale.get('ui_compact', {})), set(english['ui']))
                self.assertEqual(len({locale['ui'][key] for key in install_errors}), len(install_errors))
                self.assertEqual(len({locale['ui_compact'][key] for key in install_errors}), len(install_errors))

    def test_format_arguments_are_preserved_in_full_and_compact_text(self):
        english = load('en')
        for code in LANGUAGES:
            locale = load(code)
            for group in ['device', 'ui', 'ui_compact']:
                sources = english['device'] if group == 'device' else english['ui']
                for key, value in locale.get(group, {}).items():
                    with self.subTest(language=code, group=group, source=key):
                        self.assertIsInstance(value, str)
                        self.assertTrue(value.strip())
                        self.assertEqual(value, value.strip())
                        self.assertEqual(PRINTF.findall(value), PRINTF.findall(sources[key]))
                        self.assertNotIn('%', PRINTF.sub('', value))
                        self.assertFalse(any(ord(char) < 32 for char in value))
                        self.assertNotIn('\ufffd', value)

    def test_voice_status_keys_are_localized(self):
        source = (ROOT / 'main/voice/client.cpp').read_text()
        updates = re.findall(r'(?:(?<!::)\bStatus\(|Copy\(state_\.status, sizeof\(state_\.status\),)\s*(.*?)\);',
                             source, re.S)
        statuses = set()
        for update in updates:
            # The session-end condition contains wire field and reason names.
            value = re.sub(r'!strcmp\(String\(root\.get\(\), "[^"]+"\), "[^"]+"\)', '', update)
            statuses.update(re.findall(r'"([^"]+)"', value))
        self.assertIn('Connecting voice...', statuses)
        self.assertIn('Voice connection failed', statuses)
        for code in LANGUAGES:
            with self.subTest(language=code):
                labels = load(code)['ui']
                self.assertLessEqual(statuses, set(labels))
                if code != 'en':
                    self.assertTrue(all(labels[key] != key for key in statuses))

    def test_download_and_local_verification_have_distinct_labels(self):
        for code in LANGUAGES:
            locale = load(code)
            for group in ('ui', 'ui_compact'):
                with self.subTest(language=code, group=group):
                    labels = locale[group]
                    self.assertNotEqual(labels['Downloading / verifying'], labels['Verify package'])

    def test_compact_lookup_by_translated_text_has_unambiguous_aliases(self):
        for code in LANGUAGES:
            locale = load(code)
            aliases = defaultdict(set)
            for key, value in locale.get('ui_compact', {}).items():
                aliases[locale['ui'][key]].add(value)
            for full, alternatives in aliases.items():
                with self.subTest(language=code, text=full):
                    self.assertEqual(len(alternatives), 1,
                                     'The renderer passes translated text; aliases need the same compact label')

    def test_back_and_destructive_actions_keep_distinct_semantics(self):
        for code in LANGUAGES:
            locale = load(code)['ui']
            with self.subTest(language=code):
                self.assertEqual(locale['Back'], locale['BACK'])
                self.assertNotEqual(locale['Back'], locale['Remove'])
                self.assertNotEqual(locale['Back'], locale['Cancel installation'])
                self.assertNotEqual(locale['Remove'], locale['Cancel installation'])
                self.assertNotEqual(locale['Open installed apps'], locale['Back'])
                self.assertNotEqual(locale['Open installed apps'], locale['Remove'])


if __name__ == '__main__':
    unittest.main(verbosity=2)
