"""Run real Core pixels through clipping, smooth wrap and both framebuffers."""
from pathlib import Path
import os, shlex, subprocess, tempfile, unittest
ROOT = Path(__file__).resolve().parents[2]
class FooterMarqueeTest(unittest.TestCase):
 def test_production_pixels_rgb565_and_indexed(self):
  with tempfile.TemporaryDirectory() as folder:
   binary = Path(folder)/'marquee'
   command = shlex.split(os.environ.get('CXX', 'c++')) + [
    '-std=c++17', '-DHOST_TEST', '-Wall', '-Wextra',
    '-Ihost_test/preview_stubs', '-Ihost_test/stubs', '-Imain/boards/common',
    '-Imain/ui', '-Imain/i18n', 'host_test/test_footer_marquee.cpp',
    'main/boards/common/base_display.cpp', 'main/boards/common/board.cc',
    'main/i18n/i18n_strings.c', '-o', str(binary)]
   subprocess.run(command, cwd=ROOT, check=True, capture_output=True)
   for indexed in [False, True]:
    with self.subTest(indexed=indexed):
     env = dict(os.environ);env.pop('XIAOKE_PREVIEW_NO_PSRAM', None)
     if indexed: env['XIAOKE_PREVIEW_NO_PSRAM']='1'
     result = subprocess.run([str(binary)], env=env, check=True, capture_output=True, text=True)
     self.assertIn('pixel motion, wrap, clipping and flush tests passed', result.stdout)
