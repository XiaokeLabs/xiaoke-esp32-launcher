"""Public identities match upstream without removing local build support."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
import public_board_matrix as public


class PublicBoardTests(unittest.TestCase):
    def test_touchscreen_and_boot_only_boards_do_not_share_a_preview_mode(self):
        import render_ui_preview
        profiles = {board['id']: (key, board) for key, boards in render_ui_preview.profiles().items()
                    for board in boards}
        key, board = profiles['m5stack-corep4x']
        self.assertTrue(key[2])
        self.assertEqual(board['page_mode'], 'six')
        for name in ('chd-esp32s3-box', 'chd-esp32s3-box-lcd35', 'esp-s3-lcd-ev-board-2'):
            key, board = profiles[name]
            self.assertTrue(key[2], name)
            self.assertEqual(board['page_mode'], 'six', name)
        for name in ('esp-s3-lcd-ev-board-1p4', 'esp-s3-lcd-ev-board-1p5'):
            key, board = profiles[name]
            self.assertFalse(key[2])
            self.assertEqual(board['page_mode'], 'one')
        self.assertEqual(render_ui_preview.page_mode(128, 64, True, True), 'one')

    def test_public_matrix_uses_upstream_names_types_and_screen_capabilities(self):
        rows = public.public_variants()
        self.assertEqual(len(rows), 189)
        self.assertEqual(public.validate_public_headers(), [])
        command = [sys.executable, str(ROOT / 'scripts/build_board.py'), '--list-combinations']
        all_rows = json.loads(subprocess.check_output(command))
        published = json.loads(subprocess.check_output([*command, '--public-only']))
        self.assertEqual(len(all_rows), 3620)
        self.assertEqual(len(published), 3540)
        self.assertEqual(len({row['board'] for row in published}), 189)
        self.assertEqual({row['board'] for row in all_rows} - {row['board'] for row in published}, {
            'esp-vocat-v1.0', 'bread-compact-wifi-lcd-st7735-80x160',
            'bread-compact-wifi-lcd-st7735-80x160-3key',
            'bread-compact-wifi-s3cam-st7789-240x240-4key',
        })
        identities = {row['name']: row for row in rows}
        self.assertEqual(identities['esp32-p4x-wifi6-touch-lcd-10.1']['board_type'],
                         'esp32-p4-wifi6-touch-lcd')
        self.assertEqual(identities['m5stack-corep4x']['board_type'], 'm5stack-corep4x')

    def test_upstream_config_digest_and_local_exclusions_fail_closed(self):
        original = json.loads((ROOT / 'catalog/public-board-identities.json').read_text())
        for change, message in ((lambda d: d['configs'][0].update(content='{}'), 'config bytes'),
                                (lambda d: d['excluded_local_variants'].pop(), 'exclusions')):
            damaged = json.loads(json.dumps(original))
            change(damaged)
            read = Path.read_text
            def modified(path, *args, **kwargs):
                return json.dumps(damaged) if path.name == 'public-board-identities.json' else read(path, *args, **kwargs)
            with self.subTest(message=message), patch.object(Path, 'read_text', modified):
                with self.assertRaisesRegex(ValueError, message):
                    public.public_variants()

    def test_correct_header_does_not_hide_a_wrong_runtime_type(self):
        read = Path.read_text
        def modified(path, *args, **kwargs):
            text = read(path, *args, **kwargs)
            if path == ROOT / 'main/boards/m5stack/corep4/base_board.cc':
                return text.replace('c.type="m5stack-corep4x"', 'c.type="m5stack-corep4"')
            return text
        with patch.object(Path, 'read_text', modified):
            self.assertIn('m5stack-corep4x: runtime board type differs from upstream m5stack-corep4x',
                          public.validate_public_headers())


if __name__ == '__main__':
    unittest.main()
