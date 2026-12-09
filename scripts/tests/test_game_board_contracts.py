"""Execute actual App/Core C++ initializers; metadata alone cannot prove pins."""
import gzip
import hashlib
import json
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'contracts'))
from app_contract import check_image_digest, check_image_identity, check_image_revision, load_base_profile
from artifact import validate_image, validate_partition_table


def block(text,token):
    start=text.index(token)
    left=text.index('{',start)
    depth=1
    end=left+1
    while depth:
        if text[end]=='{':depth+=1
        elif text[end]=='}':depth-=1
        end+=1
    return text[start:end]


class GameBoardContracts(unittest.TestCase):
    def test_native_game_initializers_match_core_screen_touch_and_audio(self):
        compiler=shutil.which('c++')
        if not compiler:self.skipTest('C++ host compiler unavailable')
        adapters=json.loads((ROOT/'main/boards/adapters.json').read_text())
        spi=block((ROOT/'main/boards/common/spi_board.hpp').read_text(),'struct SpiBoardConfig')+';'
        touch=block((ROOT/'main/boards/common/touch_input.hpp').read_text(),'struct TouchConfig')+';'
        classes=[]
        checks=[]
        for app in ('xiaoke-nes-app','xiaoke-arcade-app'):
            app_root=ROOT.parent/app
            if not app_root.exists():self.skipTest('Sibling App checkout unavailable')
            native=block((app_root/'main/boards/common/native_board_config.hpp').read_text(),'struct NativeBoardConfig')+';'
            ports=sorted((app_root/'main/boards').glob('*/board.json'))
            self.assertTrue(ports)
            for port in ports:
                name=json.loads(port.read_text())['name']
                core_path=ROOT/'main/boards'/adapters[name]['directory']/'base_board.cc'
                core=core_path.read_text()
                game=(port.parent/'board.cpp').read_text()
                if 'const NativeBoardConfig kBoard' not in game:
                    continue
                namespace='Port'+str(len(classes))
                spi_host=adapters[name].get('lcd_spi_host', 'SPI2_HOST')
                classes.append('namespace '+namespace+' {\n'+
                    'constexpr spi_host_device_t XIAOKE_LCD_SPI_HOST = '+spi_host+';\n'+spi+'\n'+native+'\n'+
                    block(game,'const NativeBoardConfig kBoard')+';\n'+
                    block(core,'const SpiBoardConfig kConfig')+';\n'+
                    block(core,'const TouchConfig kTouch')+';\n'+
                    'struct Audio { '+block(core,'bool VoiceAudioProfile(').replace(' override','')+' };\n}')
                checks.append('{using namespace '+namespace+';')
                for field in ('width','height','mosi','sclk','cs','dc','reset','backlight',
                              'spi_host','spi_mode','clock_hz','swap_xy','mirror_x','mirror_y','bgr'):
                    checks.append('assert(kBoard.'+field+'==kConfig.'+field+');')
                checks.append('assert(kBoard.backlight_low==kConfig.backlight_active_low);assert(kConfig.invert);')
                for game_field,core_field in [('sda','sda'),('scl','scl'),('touch_width','x_max'),
                    ('touch_height','y_max'),('touch_address','address'),('touch_command_bits','command_bits'),
                    ('touch_swap','swap_xy'),('touch_mirror_x','mirror_x'),('touch_mirror_y','mirror_y')]:
                    checks.append('assert(kBoard.'+game_field+'==kTouch.'+core_field+');')
                if app=='xiaoke-nes-app':
                    checks.append('VoiceAudioConfig audio;assert(Audio{}.VoiceAudioProfile(audio));assert(audio.codec==VoiceAudioConfig::Codec::Es8311);assert(audio.use_mclk);')
                    for field in ('mclk','bclk','ws','dout','pa'):
                        checks.append('assert(kBoard.audio_'+field+'==audio.'+field+');')
                    checks.append('assert(kBoard.sda==audio.sda&&kBoard.scl==audio.scl);assert(kBoard.audio_pa_inverted==audio.pa_inverted);')
                checks.append('}')
        self.assertTrue(classes, 'No native game initializers were exercised')
        with tempfile.TemporaryDirectory() as directory:
            p=Path(directory)
            (p/'test.cc').write_text('''#include <cassert>
#include "voice/profile.hpp"
enum spi_host_device_t { SPI2_HOST, SPI3_HOST };
using esp_err_t=int;
using esp_lcd_panel_io_handle_t=void*;
using esp_lcd_panel_handle_t=void*;
using esp_lcd_touch_handle_t=void*;
struct esp_lcd_panel_dev_config_t {};
struct esp_lcd_touch_config_t {};
esp_err_t esp_lcd_new_panel_ili9341(esp_lcd_panel_io_handle_t,const esp_lcd_panel_dev_config_t*,esp_lcd_panel_handle_t*){return 0;}
esp_err_t esp_lcd_new_panel_st7789(esp_lcd_panel_io_handle_t,const esp_lcd_panel_dev_config_t*,esp_lcd_panel_handle_t*){return 0;}
esp_err_t esp_lcd_touch_new_i2c_ft5x06(esp_lcd_panel_io_handle_t,const esp_lcd_touch_config_t*,esp_lcd_touch_handle_t*){return 0;}
esp_err_t esp_lcd_touch_new_i2c_gt911(esp_lcd_panel_io_handle_t,const esp_lcd_touch_config_t*,esp_lcd_touch_handle_t*){return 0;}
esp_err_t esp_lcd_touch_new_i2c_cst816s(esp_lcd_panel_io_handle_t,const esp_lcd_touch_config_t*,esp_lcd_touch_handle_t*){return 0;}
'''+touch+'\n'+'\n'.join(classes)+'\nint main(){\n'+'\n'.join(checks)+'\n}')
            subprocess.run([compiler,'-std=c++20','-Wall','-Wextra','-Werror',
                            '-I'+str(ROOT/'main'),str(p/'test.cc'),'-o',str(p/'test')],check=True)
            subprocess.run([str(p/'test')],check=True)

    def test_adapted_game_ports_have_exact_launcher_sources(self):
        catalog=json.loads((ROOT/'catalog/base-boards.json').read_text())
        boards={row['name']:row for row in catalog['variants']}
        for app in ('xiaoke-nes-app','xiaoke-arcade-app'):
            app_root=ROOT.parent/app
            if not app_root.exists():
                self.skipTest('Sibling App checkout unavailable')
            for port in sorted((app_root/'main/boards').glob('*/board.json')):
                if 'const NativeBoardConfig kBoard' in (port.parent/'board.cpp').read_text():
                    continue
                with self.subTest(app=app, board=port.parent.name):
                    config=json.loads(port.read_text())
                    name=port.parent.name
                    self.assertEqual(config['name'],name)
                    for field in ('target','flash_mb','psram'):
                        self.assertEqual(config[field],boards[name][field])
                    provenance=json.loads((port.parent/'provenance.json').read_text())
                    if 'adapter_derived_from' in provenance:
                        source=(ROOT.parent/provenance['adapter_derived_from']).resolve()
                        self.assertTrue(source.is_relative_to(ROOT.parent))
                        for filename,digest in provenance['files'].items():
                            self.assertEqual(hashlib.sha256((source/filename).read_bytes()).hexdigest(),digest)
                        self.assertEqual((source/'board.cpp').read_bytes(),(port.parent/'board.cpp').read_bytes())
                    elif 'core_source' in provenance:
                        source=(ROOT.parent/provenance['core_source']).resolve()
                        self.assertTrue(source.is_relative_to(ROOT/'main/boards'))
                        original = source
                        if 'core_source_snapshot' in provenance:
                            original = (port.parent/provenance['core_source_snapshot']).resolve()
                            self.assertTrue(original.is_relative_to(port.parent.resolve()))
                            # A canonical type rename does not change an App's
                            # imported hardware. Preserve the exact original
                            # source rather than rewriting its recorded digest.
                            neutral = lambda data: re.sub(rb'(\.type\s*=\s*)"[^"\n]+"',
                                                          rb'\1"<canonical-board-type>"', data)
                            self.assertEqual(neutral(source.read_bytes()), neutral(original.read_bytes()))
                        self.assertEqual(hashlib.sha256(original.read_bytes()).hexdigest(),provenance['core_source_sha256'])
                        for local, reference in provenance.get('shared_headers', {}).items():
                            header = (ROOT.parent / reference).resolve()
                            self.assertTrue(header.is_relative_to(ROOT / 'main/boards'))
                            self.assertEqual((port.parent / local).read_bytes(), header.read_bytes())
                        for declaration in provenance.get('shared_initializers', []):
                            def initializer(path):
                                value = block(path.read_text(), declaration)
                                # The game advertises its own build variant on shared hardware.
                                return re.sub(r'(\.type\s*=\s*)"[^"\n]+"', r'\1"<board>"', value)
                            self.assertEqual(initializer(port.parent / 'board.cpp'), initializer(source))
                    else:
                        source=(ROOT.parent/provenance['source']).resolve()
                        self.assertTrue(source.is_relative_to(ROOT.parent))
                        self.assertEqual(provenance['license'],'MIT')
                        self.assertEqual(hashlib.sha256(source.read_bytes()).hexdigest(), provenance['source_sha256'])
                        def hardware_init(file):
                            return file.read_bytes().split(b'bool GameBoard::initialize()',1)[1].split(b'void GameBoard::present',1)[0]
                        hardware=hardware_init(source)
                        self.assertEqual(hardware_init(port.parent/'board.cpp'),hardware)
                        self.assertEqual(hashlib.sha256(hardware).hexdigest(),provenance['shared_hardware_sha256'])

    def test_game_packages_match_their_board_and_compiled_image(self):
        for app in ('xiaoke-nes-app', 'xiaoke-arcade-app'):
            app_root = ROOT.parent / app
            if not app_root.exists():
                self.skipTest('Sibling game checkout unavailable')
            declaration = json.loads((app_root / 'xiaoke/compatibility.json').read_bytes())
            reviewed = {row['board'] for row in declaration['packages']}
            for port in sorted((app_root / 'main/boards').glob('*/board.json')):
                board = port.parent.name
                with self.subTest(app=app, board=board):
                    package = app_root / 'dist' / board
                    if not package.exists():
                        self.skipTest(f'No local game build for {app}/{board}')
                    profile = load_base_profile(app_root, board)
                    manifest = (package / 'app.json').read_bytes()
                    meta = json.loads(manifest)
                    self.assertEqual(meta['supported_boards'], [board])
                    self.assertEqual(meta['target'], profile['target'])
                    self.assertEqual(meta['min_flash_size'], profile['flash_mb'] * 1024 * 1024)
                    binary = package / (meta['id'] + '.bin')
                    image = (binary.read_bytes() if binary.is_file() else
                             gzip.decompress(binary.with_suffix('.bin.gz').read_bytes()))
                    self.assertEqual(len(image), meta['size'])
                    self.assertEqual(hashlib.sha256(image).hexdigest(), meta['sha256'])
                    layout = (package / 'partitions.csv').read_bytes()
                    self.assertEqual(hashlib.sha256(layout).hexdigest(), meta['layout_id'])
                    validate_partition_table(image[0x8000:0x9000], layout.decode())
                    section = meta['install']['app']
                    start = section['source_offset']
                    raw = image[start:start + section['image_size']]
                    self.assertEqual(len(raw), section['image_size'])
                    self.assertEqual(hashlib.sha256(raw).hexdigest(), section['sha256'])
                    version, _ = validate_image(raw, profile['target'], section['partition_size'])
                    self.assertEqual(version, meta['version'])
                    check_image_digest(raw)
                    check_image_revision(raw, profile)
                    self.assertEqual(check_image_identity(raw, profile, meta['id']), meta['build_identity'])
                    for part in meta['install']['partitions']:
                        start = part['source_offset']
                        data = image[start:start + part['copy_size']]
                        self.assertEqual(len(data), part['copy_size'])
                        self.assertEqual(hashlib.sha256(data).hexdigest(), part['sha256'])
                    receipt = package / 'board-validation.json'
                    native = 'const NativeBoardConfig kBoard' in (port.parent / 'board.cpp').read_text()
                    if receipt.exists() or (not binary.is_file() and board in reviewed and not native):
                        proof = json.loads(receipt.read_bytes())
                        self.assertEqual(proof['board'], board)
                        self.assertEqual(proof['target'], profile['target'])
                        self.assertEqual(proof['merged_sha256'], meta['sha256'])
                        self.assertEqual(proof['metadata_sha256'], hashlib.sha256(manifest).hexdigest())


if __name__=='__main__':unittest.main()
