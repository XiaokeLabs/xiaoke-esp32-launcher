"""Execute each production board profile, including exact and runtime variants."""
import json, os, re, shutil, subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
def method(code):
 start=code.index('bool VoiceAudioProfile(');left=code.index('{',start);depth=1;right=left+1
 while depth:
  if code[right]=='{':depth+=1
  if code[right]=='}':depth-=1
  right+=1
 return code[start:right]
class VoiceProfiles(unittest.TestCase):
 def test_exact_profiles_and_runtime_pcb_selection(self):
  adapters=json.loads((ROOT/'main/boards/adapters.json').read_text());classes=[];checks=[];count=0
  for metadata in sorted((ROOT/'main/boards').rglob('port.json')):
   m=json.loads(metadata.read_text());profiles=m.get('voice',{}).get('profiles',{})
   if not profiles:continue
   directory=metadata.parent;sources=list(directory.glob('*.cc'))+list(directory.glob('*.cpp'))+list(directory.glob('*.hpp'))
   for f in list(sources):
    for h in re.findall(r'#include "(.*hardware.hpp)"',f.read_text()):
     p=(f.parent/h).resolve()
     if p.exists() and p not in sources:sources.append(p)
   source=next(f for f in sources if 'bool VoiceAudioProfile(' in f.read_text());body=method(source.read_text());index=len(classes);name='Profile'+str(index)
   classes.append('struct '+name+' : TestBoard { using AtomS3rEchoBaseBoard='+name+'; int revision_=0; bool codec_present_=true;FakeBus audio_bus_; '+body+' };')
   for variant,profile in profiles.items():
    count+=1;checks.append('{ voice_board_name='+json.dumps(variant)+'; '+name+' b; VoiceAudioConfig c; assert(b.VoiceAudioProfile(c));')
    for key,value in profile.items():
     expected='VoiceAudioConfig::Codec::'+value if key=='codec' else 'VoiceAudioConfig::InputCodec::'+value if key=='input_codec' else 'true' if value is True else 'false' if value is False else str(value)+'f' if isinstance(value,float) else str(value)
     checks.append('assert(c.'+key+' == '+expected+');')
    steps=m['voice'].get('power_switches',{}).get(variant,[])
    for i,step in enumerate(steps):
     for k,v in zip(['sda','scl','address','reg','mask','on','off','speaker'],step):checks.append('assert(c.switches['+str(i)+'].'+k+' == '+('true' if v is True else 'false' if v is False else str(v))+');')
    if variant=='otto-robot':checks.append('camera_board=true;assert(b.VoiceAudioProfile(c));assert(c.codec==VoiceAudioConfig::Codec::I2sDuplex&&c.bclk==42&&c.ws==40&&c.dout==39&&c.din==41);camera_board=false;')
    if variant=='esp-vocat':checks.append('b.revision_=1;assert(b.VoiceAudioProfile(c));assert(c.din==3&&c.pa==15);')
    if variant=='atk-dnesp32s3-box':checks.append('b.codec_present_=false;assert(b.VoiceAudioProfile(c));assert(c.codec==VoiceAudioConfig::Codec::I2sDuplex&&c.bclk==21&&c.din==47);')
    if variant=='atoms3r-echo-pyramid':checks.append('assert(c.power&&c.speaker&&c.context==&b);')
    checks.append('}')
  self.assertEqual(count,158)
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'main.cpp').write_text('''#include "voice/profile.hpp"
#include <cassert>
#include <cstring>
const char *voice_board_name="";
#define XIAOKE_BOARD_NAME voice_board_name
bool camera_board=false;
struct TestBoard {virtual bool VoiceAudioProfile(VoiceAudioConfig&)const=0;};
struct FakeBus{void *Get(){return nullptr;}};
struct VoiceRegisters{VoiceRegisters(void*,int){} bool Update(int,int,int){return true;}};
bool PyramidVoicePower(void*,bool){return true;}
'''+ '\n'.join(classes)+'\nint main(){\n'+'\n'.join(checks)+'\n}')
   compiler=os.environ.get('CXX') or shutil.which('c++')
   subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-I'+str(ROOT/'main'),str(p/'main.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
