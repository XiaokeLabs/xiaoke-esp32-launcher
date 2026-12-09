"""Selected voice results retain a readable numbered badge on monochrome."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]


class MonoCardContrast(unittest.TestCase):
    def test_selected_badge_has_visible_ink_on_monochrome(self):
        # Small e-paper has no visual voice results. Use a six-page
        # e-paper board with a visual voice results list.
        profile = '400x300-mono-static'
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run([sys.executable, 'scripts/render_ui_preview.py',
                            '--output', directory, '--theme', 'mono',
                            '--locale', 'en', '--scene', 'VOICE SEARCH', '--no-sheets',
                            '--profile', profile],
                           cwd=ROOT, check=True, capture_output=True)
            path = Path(directory) / profile / 'en' / 'VOICE SEARCH.png'
            with Image.open(path) as image:
                # The badge begins 14 px into the first card, below
                # the title bar. The title itself starts at x=38.
                badge = image.crop((14, 34, 32, 87))
                pixels = {color for _, color in badge.getcolors()}
            self.assertEqual(pixels, {(0, 0, 0), (255, 255, 255)})
