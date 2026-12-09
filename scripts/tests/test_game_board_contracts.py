"""Execute actual App/Core C++ initializers; metadata alone cannot prove pins."""
import gzip
import hashlib
import json
import re
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[2]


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
                classes.append('namespace '+namespace+' {\n'+native+'\n'+
                    block(game,'const NativeBoardConfig kBoard')+';\n'+
                    block(core,'const SpiBoardConfig kConfig')+';\n'+
                    block(core,'const TouchConfig kTouch')+';\n'+
                    'struct Audio { '+block(core,'bool VoiceAudioProfile(').replace(' override','')+' };\n}')
                checks.append('{using namespace '+namespace+';')
                for field in ('width','height','mosi','sclk','cs','dc','reset','backlight',
                              'spi_mode','clock_hz','swap_xy','mirror_x','mirror_y','bgr'):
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
'''+spi+'\n'+touch+'\n'+'\n'.join(classes)+'\nint main(){\n'+'\n'.join(checks)+'\n}')
            subprocess.run([compiler,'-std=c++20','-Wall','-Wextra','-Werror',
                            '-I'+str(ROOT/'main'),str(p/'test.cc'),'-o',str(p/'test')],check=True)
            subprocess.run([str(p/'test')],check=True)

    def test_adapted_game_ports_have_exact_core_sources_and_packages(self):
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
                    else:
                        self.assertEqual((app,name),('xiaoke-arcade-app','bread-compact-wifi-s3cam-st7789-240x240-4key'))
                        source=(ROOT.parent/provenance['source']).resolve()
                        self.assertTrue(source.is_relative_to(ROOT.parent/'xiaoke-air-drag-app/main/boards'))
                        self.assertEqual(provenance['license'],'MIT')
                        self.assertRegex(provenance['source_sha256'],r'^[a-f0-9]{64}$')
                        def hardware_init(file):
                            return file.read_bytes().split(b'bool GameBoard::initialize()',1)[1].split(b'void GameBoard::present',1)[0]
                        hardware=hardware_init(source)
                        self.assertEqual(hardware_init(port.parent/'board.cpp'),hardware)
                        self.assertEqual(hashlib.sha256(hardware).hexdigest(),provenance['shared_hardware_sha256'])
                        staged=ROOT.parent/'validation/system-integration-2026-11-10/app-i18n-candidates'/app/name/'cw90'
                        if (staged/'app.json').is_file():
                            meta=json.loads((staged/'app.json').read_bytes())
                            self.assertEqual(meta['supported_boards'],[name])
                            image=gzip.decompress((staged/(meta['id']+'.bin.gz')).read_bytes())
                            self.assertEqual(len(image),meta['size'])
                            self.assertEqual(hashlib.sha256(image).hexdigest(),meta['sha256'])
                        continue
                    package=app_root/'dist'/name
                    raw=(package/'app.json').read_bytes()
                    meta=json.loads(raw)
                    proof=json.loads((package/'board-validation.json').read_text())
                    self.assertEqual(meta['supported_boards'],[name])
                    self.assertEqual(proof['board'],name)
                    self.assertEqual(proof['target'],meta['target'])
                    self.assertEqual(proof['merged_sha256'],meta['sha256'])
                    self.assertEqual(proof['metadata_sha256'],hashlib.sha256(raw).hexdigest())


if __name__=='__main__':unittest.main()
