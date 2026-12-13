"""Run the production keyboard adapter against a fault-injecting I2C bus."""
from pathlib import Path
import os
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class CardputerKeyboard(unittest.TestCase):
    def test_keyboard_bus_faults_and_recovery(self):
        with tempfile.TemporaryDirectory() as directory:
            tmp = Path(directory)
            # The test translation unit supplies the SDK and display stubs.
            for name in ('driver/i2c_master.h', 'soc/soc_caps.h', 'esp_err.h',
                         'esp_rom_sys.h', 'voice/audio.hpp', 'spi_board.hpp'):
                header = tmp / name
                header.parent.mkdir(exist_ok=True)
                header.touch()
            binary = tmp / 'keyboard'
            subprocess.run([*shlex.split(os.environ.get('CXX', 'c++')), '-std=c++20',
                            '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                            '-I', tmp, '-I', ROOT / 'main', '-I', ROOT / 'main/boards/common',
                            Path(__file__).with_name('cardputer_keyboard.cc'), '-o', binary],
                           check=True)
            subprocess.run([binary], check=True)
