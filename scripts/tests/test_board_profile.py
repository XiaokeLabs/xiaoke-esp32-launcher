"""A wrong effective SDK config must never be packaged for a physical board."""
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('build_board', ROOT/'scripts/build_board.py')
build_board = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build_board)


class BoardProfileTests(unittest.TestCase):
    def test_upstream_build_definitions_without_a_core_adapter_are_not_packaged(self):
        upstream = json.loads((ROOT / 'catalog/xiaozhi-boards.json').read_text())
        adapters = json.loads((ROOT / 'main/boards/adapters.json').read_text())
        pending = [entry['name'] for entry in upstream['variants']
                   if entry['sdk_compatible'] and entry['name'] not in adapters]
        for name in pending:
            with self.subTest(board=name):
                result = subprocess.run([sys.executable, str(ROOT / 'scripts/build_board.py'),
                                         name, '--list-combinations'], capture_output=True, text=True)
                self.assertEqual(result.returncode, 2)
                self.assertIn('No buildable board matched', result.stderr)

    def test_release_combinations_follow_exact_panel_capabilities(self):
        command = [sys.executable, str(ROOT / 'scripts/build_board.py')]
        rows = json.loads(subprocess.check_output([*command, '--list-combinations']))
        seen = {(row['board'], row['language'], row['theme']) for row in rows}
        self.assertEqual(len(rows), len(seen))
        boards = {row['board'] for row in rows}
        self.assertEqual(len(boards), 193)
        self.assertEqual(len(rows), 3620)
        for board in ('bread-compact-wifi-128x64', 'esp32-s3-epaper-1.54-v1'):
            self.assertEqual({theme for name, _, theme in seen if name == board}, {'mono'})
        self.assertEqual({theme for name, _, theme in seen if name == 'esp32-s3-rgb-matrix'},
                         {'light', 'dark'})
        rejected = subprocess.run([*command, 'esp32-s3-epaper-1.54-v1', '--theme', 'dark'],
                                  capture_output=True, text=True)
        self.assertEqual(rejected.returncode, 2)
        self.assertIn('supports these screen themes: mono', rejected.stderr)

    def test_square_navigation_and_audio_leave_camera_and_tf_pins_free(self):
        board = ROOT / 'main/boards/xiaoke/bread-s3cam-st7789-240-4key'
        port = json.loads((board / 'port.json').read_text())
        display = port['display_config']
        self.assertEqual((display['action'], display['up'], display['down'],
                          display['primary_alias'], display['backlight']), (0, 3, 46, 14, -1))
        voice = port['voice']
        self.assertEqual(voice['codec'], 'I2sDuplex')
        self.assertEqual(voice['sample_rate'], 16000)
        self.assertEqual(voice['pins'], {'bclk': 2, 'ws': 1, 'dout': 41, 'din': 42})
        self.assertEqual(port['camera']['sensor'], 'OV2640')
        tf_card = port['tf_card']
        self.assertEqual((tf_card['interface'], tf_card['bus_width']), ('sdmmc', 1))
        self.assertEqual(tf_card['pins'], {'cmd': 38, 'clk': 39, 'dat0': 40})
        pins = [
            *(display[key] for key in ('sclk', 'mosi', 'reset', 'dc', 'cs',
                                       'action', 'up', 'down', 'primary_alias')),
            *voice['pins'].values(),
            *port['camera']['pins'].values(),
            *tf_card['pins'].values(),
        ]
        self.assertEqual(len(pins), len(set(pins)))

    def test_breadboard_rotation_is_scoped_to_the_exact_board(self):
        boards = ROOT / 'main/boards'
        adapters = json.loads((boards / 'adapters.json').read_text())
        catalog = json.loads((ROOT / 'catalog/base-boards.json').read_text())
        rotated = {}
        for variant in catalog['variants']:
            board = variant['name']
            path = boards / adapters[board]['directory'] / 'port.json'
            port = json.loads(path.read_text())
            screen = {**port['screen'], **port.get('screen_variants', {}).get(board, {})}
            degrees = screen.get('user_view_rotation_degrees', 0)
            if degrees:
                rotated[board] = (degrees, screen['width'], screen['height'])
        self.assertEqual(rotated, {
            'bread-compact-wifi-s3cam-st7789-240x240-4key': (180, 240, 240),
        })

    def test_rotated_st7789_addresses_the_full_visible_window(self):
        board = ROOT / 'main/boards/xiaoke/bread-s3cam-st7789-240-4key'
        display = json.loads((board / 'port.json').read_text())['display_config']
        fields = ('offset_x', 'offset_y', 'mirror_x', 'mirror_y', 'swap_xy')
        expected = (0, 320 - display['height'], True, True, False)
        self.assertEqual(tuple(display[field] for field in fields), expected)
        source = (board / 'base_board.cc').read_text()
        for field, value in zip(fields, expected):
            self.assertRegex(source, rf'\.{field} = {re.escape(json.dumps(value))},')

    def test_effective_chip_flash_and_psram_must_match(self):
        variant = {'target': 'esp32c5', 'psram': 'quad'}
        valid = ('CONFIG_IDF_TARGET="esp32c5"\nCONFIG_ESPTOOLPY_FLASHSIZE="16MB"\n'
                 'CONFIG_ESPTOOLPY_FLASHMODE_QIO=y\nCONFIG_ESP_DEFAULT_CPU_FREQ_MHZ=240\n'
                 'CONFIG_SPIRAM=y\nCONFIG_SPIRAM_MODE_QUAD=y\n')
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory)/'sdkconfig'
            config.write_text(valid)
            build_board.verify_hardware_profile(config, variant, 16)
            for bad in (valid.replace('esp32c5', 'esp32s3'), valid.replace('16MB', '4MB'),
                        valid.replace('FLASHMODE_QIO', 'FLASHMODE_DIO'), valid.replace('MODE_QUAD', 'MODE_OCT'),
                        valid.replace('FREQ_MHZ=240', 'FREQ_MHZ=160'),
                        valid.replace('CONFIG_SPIRAM=y', '# disabled')):
                with self.subTest(config=bad):
                    config.write_text(bad)
                    with self.assertRaises(ValueError):
                        build_board.verify_hardware_profile(config, variant, 16)

    def test_no_psram_board_accepts_absent_mode(self):
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory)/'sdkconfig'
            config.write_text('CONFIG_IDF_TARGET="esp32"\nCONFIG_ESPTOOLPY_FLASHSIZE="4MB"\n')
            build_board.verify_hardware_profile(config, {'target': 'esp32', 'psram': 'none'}, 4)

    def test_echoear_32_mib_is_a_separate_opi_variant(self):
        catalog = json.loads((ROOT / 'catalog/base-boards.json').read_text())
        rows = {row['name']: row for row in catalog['variants']}
        older, new = rows['esp-vocat'], rows['esp-vocat-v1.0']
        self.assertEqual((older['flash_mb'], new['flash_mb'], new['psram_mb']), (16, 32, 16))
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory) / 'sdkconfig'
            flash = 'CONFIG_IDF_TARGET="esp32s3"\nCONFIG_ESPTOOLPY_FLASHSIZE="32MB"\n'
            memory = 'CONFIG_SPIRAM=y\nCONFIG_SPIRAM_MODE_OCT=y\n'
            octal = ('CONFIG_ESPTOOLPY_OCT_FLASH=y\nCONFIG_ESPTOOLPY_FLASHMODE_OPI=y\n'
                     'CONFIG_ESPTOOLPY_FLASH_SAMPLE_MODE_DTR=y\n')
            config.write_text(flash + memory + octal)
            build_board.verify_hardware_profile(config, new, 32)
            with self.assertRaisesRegex(ValueError, 'Flash differs'):
                build_board.verify_hardware_profile(config, older, 16)
            for option in octal.splitlines(keepends=True):
                with self.subTest(option=option):
                    config.write_text(flash + memory + octal.replace(option, ''))
                    with self.assertRaisesRegex(ValueError, 'Octal SPI'):
                        build_board.verify_hardware_profile(config, new, 32)
