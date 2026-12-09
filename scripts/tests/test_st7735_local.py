"""Exercise the new local panel factory and exact audio/identity contracts."""
import importlib.util
import json
import os
import re
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile
import textwrap
import unittest
from unittest import mock

ROOT=Path(__file__).resolve().parents[2]
APP=ROOT.parent/'xiaozhi-esp32'
NAME='bread-compact-wifi-lcd-st7735-80x160'
BOARD='xiaoke/bread-compact-st7735'


class St7735Tests(unittest.TestCase):
    def setUp(self):
        if not (APP / 'main' / 'boards').is_dir():
            self.skipTest('xiaozhi-esp32 checkout is not next to this repository')

    def test_production_panel_factory_and_shared_controller_geometry(self):
        for board, clock, mirror_x in [(BOARD, 20000000, False), (BOARD+'-3key', 4000000, True)]:
            with self.subTest(board=board):
                self.check_panel_factory(board, clock, mirror_x)

    def check_panel_factory(self, board, clock, mirror_x):
        core=ROOT/'main/boards'/board/'st7735_panel.hpp'
        def tokens(path):
            body=path.read_text().split('namespace xiaoke_st7735',1)[1]
            body=re.sub(r'/\*.*?\*/|//[^\n]*','',body,flags=re.S)
            return re.findall(r'\w+|[^\s]',body)
        self.assertEqual(tokens(core),tokens(APP/'main/boards'/board/'st7735_panel.hpp'))
        with tempfile.TemporaryDirectory() as temporary:
            directory=Path(temporary)
            (directory/'esp_lcd_ili9341.h').write_text(r'''
#pragma once
#include <cstdint>
#include <cstddef>
#include <cassert>
using esp_err_t=int;
using esp_lcd_panel_io_handle_t=void*;
using esp_lcd_panel_handle_t=void*;
struct esp_lcd_panel_dev_config_t { int reset_gpio_num; int bits_per_pixel; int rgb_ele_order; void* vendor_config; };
struct ili9341_lcd_init_cmd_t { int cmd; const void* data; size_t data_bytes; unsigned delay_ms; };
struct ili9341_vendor_config_t { const ili9341_lcd_init_cmd_t* init_cmds; size_t init_cmds_size; };
inline int calls=0;
inline esp_err_t esp_lcd_new_panel_ili9341(void* io,const esp_lcd_panel_dev_config_t* config,void** result){
 assert(io && config->reset_gpio_num==45 && config->bits_per_pixel==16 && config->rgb_ele_order==1);
 auto* vendor=static_cast<ili9341_vendor_config_t*>(config->vendor_config);assert(vendor && vendor->init_cmds_size==13);
 bool b1=false,gamma0=false,gamma1=false,color=false;
 for(size_t i=0;i<vendor->init_cmds_size;++i){const auto& c=vendor->init_cmds[i];
  assert(c.cmd!=0xcf && c.cmd!=0xed && c.cmd!=0x36);
  if(c.cmd==0xb1){assert(c.data_bytes==3);b1=true;}
  if(c.cmd==0xe0){assert(c.data_bytes==16);gamma0=true;}
  if(c.cmd==0xe1){assert(c.data_bytes==16);gamma1=true;}
  if(c.cmd==0x3a){assert(c.data_bytes==1 && *static_cast<const uint8_t*>(c.data)==5);color=true;}
 }
 assert(b1&&gamma0&&gamma1&&color);++calls;*result=io;return 17;
}
''')
            (directory/'test.cc').write_text('#include "'+str(core)+'"\n'+r'''
int main(){
 using namespace xiaoke_st7735;
 static_assert(kWidth==160 && kHeight==80 && kClockHz==EXPECTED_CLOCK);
 static_assert(kOffsetX+kWidth<=162 && kOffsetY+kHeight<=132);
 static_assert(kSwapXY && kMirrorX==EXPECTED_MIRROR_X && !kMirrorY && kBgr && kInvert);
 esp_lcd_panel_dev_config_t config{45,16,1,nullptr};void* result=nullptr;
 assert(CreatePanel(&config,&config,&result)==17 && result==&config && calls==1);
 assert(config.vendor_config==nullptr); // caller's SDK config remains unchanged
}
'''.replace('EXPECTED_CLOCK',str(clock)).replace('EXPECTED_MIRROR_X',str(mirror_x).lower()))
            cxx=shlex.split(os.environ.get('CXX','c++'))
            subprocess.run(cxx+['-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
                '-I'+str(directory),str(directory/'test.cc'),'-o',str(directory/'test')],check=True)
            subprocess.run([str(directory/'test')],check=True)

    def test_exact_local_identity_and_audio_wiring(self):
        source=(ROOT/'main/boards'/BOARD/'base_board.cc').read_text()
        native=(APP/'main/boards'/BOARD/'bread_st7735.cc').read_text()
        config=(APP/'main/boards'/BOARD/'config.h').read_text()
        with tempfile.TemporaryDirectory() as temporary:
            directory=Path(temporary)
            (directory/'driver').mkdir();(directory/'driver/gpio.h').write_text('\n'.join(
                '#define GPIO_NUM_'+str(i)+' '+str(i) for i in range(49)))
            profile=source.split('bool VoiceAudioProfile(',1)[1].split('return true;',1)[0].split('{',1)[1]
            constructor=native.split('static NoAudioCodecSimplex codec(',1)[1].split(');',1)[0]
            (directory/'test.cc').write_text('#include <cassert>\n#include "'+str(ROOT/'main/voice/profile.hpp')+'"\n#include "'+str(APP/'main/boards'/BOARD/'config.h')+'"\n'+
                'int main(){VoiceAudioConfig c;'+profile+'\n'+
                'assert(c.bclk==15&&c.ws==16&&c.dout==7&&c.mic_bclk==5&&c.mic_ws==4&&c.din==6);'+
                'assert(c.raw_bits==32&&c.microphone_slot_mask==1);\n'+
                'int args[]={'+constructor+'};assert(sizeof(args)/sizeof(args[0])==8);'+
                'assert(args[0]==16000&&args[1]==24000&&args[2]==c.bclk&&args[3]==c.ws&&args[4]==c.dout&&args[5]==c.mic_bclk&&args[6]==c.mic_ws&&args[7]==c.din);}\n')
            subprocess.run(shlex.split(os.environ.get('CXX','c++'))+['-std=c++17','-I'+str(directory),str(directory/'test.cc'),'-o',str(directory/'test')],check=True)
            subprocess.run([str(directory/'test')],check=True)
        core=json.loads((ROOT/'catalog/base-boards.json').read_text())
        row=next(v for v in core['variants'] if v['name']==NAME)
        self.assertEqual((row['target'],row['flash_mb'],row['psram'],row['display']),('esp32s3',16,'oct','st7735-160x80'))
        self.assertEqual(row['source_kind'],'local_user_hardware')
        self.assertNotIn(NAME,{v['name'] for v in json.loads((ROOT/'catalog/xiaozhi-boards.json').read_text())['variants']})
        self.assertIn(NAME,{v['name'] for v in json.loads((ROOT/'catalog/xiaozhi-boards.json').read_text())['local_variants']})


class LocalCatalogTests(unittest.TestCase):
    def collect_fixture(self, mutate=None):
        spec=importlib.util.spec_from_file_location('local_sync',ROOT/'scripts/sync_xiaozhi_catalog.py')
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as temporary:
            folder=Path(temporary);(folder/'catalog').mkdir();(folder/'main/boards').mkdir(parents=True)
            (folder/'main/boards/adapters.json').write_bytes((ROOT/'main/boards/adapters.json').read_bytes())
            local=json.loads((ROOT/'catalog/local-boards.json').read_text())
            if mutate:mutate(local)
            (folder/'catalog/local-boards.json').write_text(json.dumps(local))
            upstream=folder/'upstream';(upstream/'scripts').mkdir(parents=True)
            parent={'board':'bread-compact-wifi-lcd','name':'bread-compact-wifi-lcd','type':'bread-compact-wifi-lcd','target':'esp32s3','config':{},'full_name':'bread-compact-wifi-lcd'}
            camera=dict(parent,board='bread-compact-wifi-s3cam',name='bread-compact-wifi-s3cam',
                        type='bread-compact-wifi-s3cam',full_name='bread-compact-wifi-s3cam')
            echoear=dict(parent,board='espressif/esp-vocat',name='esp-vocat',
                         type='esp-vocat',full_name='espressif-esp-vocat')
            (upstream/'scripts/build.py').write_text(
                'def _collect_variants(idf_version):return '+repr([parent,camera,echoear])+'\n')
            with mock.patch.object(module,'ROOT',folder),mock.patch.object(module.subprocess,'check_output',return_value=module.UPSTREAM_COMMIT+'\n'):
                return module.collect(upstream)

    def test_local_variant_is_separate_from_locked_upstream(self):
        result=self.collect_fixture()
        self.assertEqual(result['variant_count'],3)
        self.assertEqual(result['local_variant_count'],len(json.loads((ROOT/'catalog/local-boards.json').read_text())['variants']))
        self.assertNotIn(NAME,{r['name'] for r in result['variants']})
        self.assertEqual(result['local_variants'][0]['name'],NAME)
        self.assertFalse(result['local_variants'][0]['hardware_verified'])
        vocat=next(r for r in result['local_variants'] if r['name']=='esp-vocat-v1.0')
        self.assertEqual(vocat['parent_upstream_variant'],'esp-vocat')
        self.assertEqual(vocat['base_adapter'],next(
            r['base_adapter'] for r in result['variants'] if r['name']=='esp-vocat'))

    def test_local_variants_cannot_shadow_or_change_parent_baseline(self):
        for mutation in [lambda d:d.update(upstream_commit='wrong'),
                         lambda d:d['variants'][0].update(name='bread-compact-wifi-lcd'),
                         lambda d:d['variants'][0].update(parent_upstream_variant='unknown'),
                         lambda d:d['variants'][0].update(target='esp32c3'),
                         lambda d:d['variants'].append(dict(d['variants'][0]))]:
            with self.subTest(mutation=mutation):
                with self.assertRaises(ValueError):self.collect_fixture(mutation)


if __name__=='__main__':unittest.main()
