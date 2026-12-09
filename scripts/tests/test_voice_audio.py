"""Run the production raw-I2S adapter with deterministic DMA/codec boundaries."""
import os, shutil, subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
class VoiceAudioTests(unittest.TestCase):
 def test_raw_i2s_ports_conversion_and_bounds(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp)
   stub=(ROOT/'scripts/tests/voice_driver_stubs.hpp').read_text()
   (p/'stubs.hpp').write_text(stub)
   for f in ['driver/i2c_master.h','driver/i2s_pdm.h','driver/i2s_tdm.h','esp_rom_gpio.h','soc/gpio_sig_map.h','driver/i2s_std.h','driver/gpio.h','esp_codec_dev.h','esp_codec_dev_defaults.h','freertos/FreeRTOS.h','freertos/task.h','soc/soc_caps.h']:
    q=p/f;q.parent.mkdir(parents=True,exist_ok=True);q.write_text('#include "stubs.hpp"\n')
   (p/'main.cpp').write_text(r'''
#include "voice/audio.hpp"
#include <cassert>
int main(){VoiceAudioConfig c;c.codec=VoiceAudioConfig::Codec::I2sSimplex;c.bclk=15;c.ws=16;c.dout=7;c.mic_bclk=5;c.mic_ws=4;c.din=6;c.speaker_slot_mask=3;c.microphone_slot_mask=2;
 VoiceAudio audio;assert(audio.Open(c));assert(codec_calls==0);
 assert(configured[0].gpio_cfg.bclk==15 && configured[0].gpio_cfg.ws==16 && configured[0].gpio_cfg.dout==7 && configured[0].gpio_cfg.din==-1);
 assert(configured[1].gpio_cfg.bclk==5 && configured[1].gpio_cfg.ws==4 && configured[1].gpio_cfg.din==6 && configured[1].gpio_cfg.dout==-1);
 assert(configured[0].slot_cfg.slot_mask==3 && configured[1].slot_cfg.slot_mask==2);
 assert(configured[0].clk_cfg.sample_rate_hz==16000 && configured[1].slot_cfg.data_bit_width==32);
 struct{int16_t before=1234;int16_t samples[5]{};int16_t after=5678;} b;
 assert(audio.Read(b.samples,5)==5);assert(b.before==1234 && b.after==5678);
 assert(b.samples[0]==-32768 && b.samples[1]==-1 && b.samples[2]==0 && b.samples[3]==1 && b.samples[4]==32767);
 audio.Recording(false);assert(audio.Read(b.samples,1)==-1);
 int16_t output[641];for(auto &v:output)v=-32768;assert(audio.Write(output,641));assert(write_count==5);
 fail_write=true;assert(!audio.Write(output,1));assert(audio.Write(output,0));
 fail_write=false;c.codec=VoiceAudioConfig::Codec::I2sDuplex;c.bclk=10;c.ws=11;c.dout=12;c.din=13;
 VoiceAudio duplex;assert(duplex.Open(c));assert(codec_calls==0);
 assert(configured[0].gpio_cfg.bclk==10 && configured[0].gpio_cfg.ws==11 && configured[0].gpio_cfg.dout==-1 && configured[0].gpio_cfg.din==13);
 assert(duplex.Read(b.samples,1)==1);assert(b.before==1234 && b.after==5678);duplex.Recording(false);assert(duplex.Write(output,160));
}
''')
   compiler=os.environ.get('CXX') or shutil.which('c++')
   subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-I'+str(p),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/boards/common'),str(ROOT/'main/voice/audio.cpp'),str(p/'main.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
   (p/'single.cpp').write_text(r'''
#include "voice/audio.hpp"
#include <cassert>
int main(){VoiceAudioConfig c;c.codec=VoiceAudioConfig::Codec::I2sSimplex;VoiceAudio simplex;assert(!simplex.Open(c));c.codec=VoiceAudioConfig::Codec::I2sDuplex;VoiceAudio duplex;assert(duplex.Open(c));assert(codec_calls==0);}
''')
   subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-DSOC_I2S_NUM=1','-I'+str(p),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/boards/common'),str(ROOT/'main/voice/audio.cpp'),str(p/'single.cpp'),'-o',str(p/'single')],check=True)
   subprocess.run([str(p/'single')],check=True)
