"""Exercise the production multi-codec adapter and partial-open cleanup."""
import os,shutil,subprocess,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
class VoiceCodecs(unittest.TestCase):
 def test_formats_channels_samples_and_failure_cleanup(self):
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'stubs.hpp').write_text((ROOT/'scripts/tests/voice_driver_stubs.hpp').read_text())
   for f in ['driver/i2c_master.h','driver/i2s_std.h','driver/i2s_tdm.h','driver/i2s_pdm.h','driver/gpio.h','esp_codec_dev.h','esp_codec_dev_defaults.h','freertos/FreeRTOS.h','freertos/task.h','soc/soc_caps.h','esp_rom_gpio.h','soc/gpio_sig_map.h']:
    q=p/f;q.parent.mkdir(parents=True,exist_ok=True);q.write_text('#include "stubs.hpp"\n')
   (p/'main.cpp').write_text(r'''
#include "voice/audio.hpp"
#include "i2c_registry.hpp"
#include <cassert>
void released(){assert(live_data==0&&live_control==0&&live_gpio==0&&live_codec==0&&live_device==0);assert(!base_i2c::Find(8,18));}
int main(){codec_enabled=true;VoiceAudioConfig c;c.sda=8;c.scl=18;c.mclk=2;c.bclk=17;c.ws=47;c.dout=15;c.din=16;c.input_codec=VoiceAudioConfig::InputCodec::Es7210;c.input_slots=4;c.input_gain=30;
 for(int stage=0;stage<8;++stage){factory_step=0;fail_factory=stage;{VoiceAudio audio;assert(!audio.Open(c));}released();}
 fail_factory=-1;factory_step=0;control_addresses.clear();opened_channels.clear();opened_masks.clear();opened_bits.clear();
 {VoiceAudio audio;assert(audio.Open(c));assert(control_addresses.size()==2&&control_addresses[0]==0x30&&control_addresses[1]==0x80);
 assert(input_config.mic_selected==15&&output_config.codec_mode==ESP_CODEC_DEV_WORK_MODE_DAC);
 assert(opened_channels.size()==2&&opened_channels[0]==1&&opened_channels[1]==4&&opened_masks[1]==1);assert(captured_gain==30);
 int16_t pcm[320];assert(audio.Read(pcm,320)==320);fail_codec_read=true;assert(audio.Read(pcm,320)==-1);fail_codec_read=false;
 audio.Recording(false);pcm[0]=1234;assert(audio.Write(pcm,1));assert(codec_write.size()==2);fail_codec_write=true;assert(!audio.Write(pcm,1));fail_codec_write=false;
 }released();
 c.input_codec=VoiceAudioConfig::InputCodec::Same;c.input_slots=1;c.codec=VoiceAudioConfig::Codec::Es8389;opened_channels.clear();
 {VoiceAudio audio;assert(audio.Open(c));assert(opened_channels[0]==2&&opened_channels[1]==1);audio.Recording(false);int16_t pcm=-1234;assert(audio.Write(&pcm,1));int16_t stereo[2];assert(codec_write.size()==4);std::memcpy(stereo,codec_write.data(),4);assert(stereo[0]==pcm&&stereo[1]==pcm);}released();
 c.codec=VoiceAudioConfig::Codec::Es8388;{VoiceAudio audio;assert(audio.Open(c));assert(output_config.master_mode);}released();
 c.codec=VoiceAudioConfig::Codec::Es8374;{VoiceAudio audio;assert(audio.Open(c));}released();
 c.codec=VoiceAudioConfig::Codec::Es8311;c.input_codec=VoiceAudioConfig::InputCodec::Es7243e;c.input_slots=2;c.input_slot=1;c.input_address=0x28;opened_masks.clear();
 {VoiceAudio audio;assert(audio.Open(c));assert(opened_masks[1]==2&&control_addresses.back()==0x28);}released();
 c.codec=VoiceAudioConfig::Codec::RawSpeaker;c.input_slots=4;c.input_slot=0;c.input_address=0x23;c.input_gain=37.5;opened_bits.clear();
 {VoiceAudio audio;assert(audio.Open(c));assert(opened_bits[0]==32&&opened_bits[1]==16&&captured_gain==37.5);audio.Recording(false);int16_t pcm=-32768;assert(audio.Write(&pcm,1));int32_t stereo[2];assert(codec_write.size()==8);std::memcpy(stereo,codec_write.data(),8);assert(stereo[0]==-536870912&&stereo[1]==-536870912);}released();
}
''')
   compiler=os.environ.get('CXX') or shutil.which('c++')
   subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(p),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/boards/common'),str(ROOT/'main/voice/audio.cpp'),str(p/'main.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
