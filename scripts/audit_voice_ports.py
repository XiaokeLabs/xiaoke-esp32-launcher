#!/usr/bin/env python3
"""Inventory actual Base voice wiring; never equate upstream audio with support."""
import argparse, json, re
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def audit(upstream,local_app=None):
 ports={}
 for p in (ROOT/'main/boards').rglob('port.json'):
  meta=json.loads(p.read_text())
  for name in meta['variants']:ports[name]=(p,meta)
 rows=[]
 for variant in json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']:
  name=variant['name'];p,meta=ports[name];directory=p.parent
  sources=list(directory.glob('*.cc'))+list(directory.glob('*.cpp'))+list(directory.glob('*.hpp'))
  for file in list(sources):
   for included in re.findall(r'#include \"([^\"]+hardware.hpp)\"', file.read_text()):
    header=(file.parent/included).resolve()
    if header.exists() and header not in sources:sources.append(header)
  wired=any('bool VoiceAudioProfile(' in f.read_text() for f in sources)
  declared='voice' in meta
  if wired!=declared:raise ValueError(f'{name}: code/voice metadata disagree')
  if wired and 'profiles' not in meta['voice']:
   for source_file in sources:
    code=source_file.read_text();offset=code.find('bool VoiceAudioProfile(')
    if offset<0:continue
    classes=re.findall(r'class\s+(\w+)[^{]*\{',code[:offset])
    declared_board=re.search(r'DECLARE_BOARD\((\w+)\)',code)
    if not classes or not declared_board or classes[-1]!=declared_board[1]:raise ValueError(f'{name}: profile is not on the registered board')
   for file,required in [('board.cmake','XIAOKE_VOICE_AUDIO=1'),('components.cmake','esp_codec_dev')]:
    if required not in (directory/file).read_text():raise ValueError(f'{name}: missing {required}')
  if wired and 'profiles' in meta['voice']:
   if name not in meta['voice']['profiles']:raise ValueError(f'{name}: missing exact voice profile')
   code='\n'.join(f.read_text() for f in sources)
   for file,required in [('board.cmake','XIAOKE_VOICE_AUDIO=1'),('components.cmake','esp_codec_dev')]:
    if required not in (directory/file).read_text():raise ValueError(f'{name}: missing {required}')
   for key,value in meta['voice']['profiles'][name].items():
    if key=='codec':
     if 'VoiceAudioConfig::Codec::'+value not in code:raise ValueError(f'{name}: missing codec {value}')
    elif key=='input_codec':
     if 'VoiceAudioConfig::InputCodec::'+value not in code:raise ValueError(f'{name}: missing ADC {value}')
    elif not re.search(r'\bc\.'+key+r'\s*=',code):raise ValueError(f'{name}: missing {key}')
  source_root=Path(local_app) if local_app is not None else ROOT.parent/'xiaozhi-esp32'
  if meta.get('source_kind')!='local_user_hardware':source_root=upstream
  source=source_root/'main/boards'/meta.get('source_board',str(directory.relative_to(ROOT/'main/boards')))
  native='\n'.join(f.read_text(errors='replace') for f in source.glob('*.cc'))
  if wired and meta['voice'].get('codec')=='Es8311' and 'pins' in meta['voice']:
   config=(source/'config.h').read_text()
   implementation='\n'.join(f.read_text() for f in sources)
   aggregate=re.search(r'c\s*=\s*\{VoiceAudioConfig::Codec::Es8311,\s*(.*?)\};',implementation,re.S)
   if not aggregate:raise ValueError(f'{name}: review ES8311 profile')
   actual=[int(part.strip(),0) for part in aggregate[1].split(',')[:8]]
   fields=['sda','scl','mclk','bclk','ws','dout','din','pa']
   macros=['AUDIO_CODEC_I2C_SDA_PIN','AUDIO_CODEC_I2C_SCL_PIN','AUDIO_I2S_GPIO_MCLK','AUDIO_I2S_GPIO_BCLK','AUDIO_I2S_GPIO_WS','AUDIO_I2S_GPIO_DOUT','AUDIO_I2S_GPIO_DIN','AUDIO_CODEC_PA_PIN']
   for field,macro,value in zip(fields,macros,actual):
    native_pin=re.findall(r'^\s*#define\s+'+macro+r'\s+GPIO_NUM_(\d+|NC)',config,re.M)
    expected=-1 if native_pin==['NC'] else int(native_pin[0]) if len(native_pin)==1 else None
    if expected is None or expected!=value or meta['voice']['pins'][field]!=value:raise ValueError(f'{name}: native {field} pin mismatch')
  if wired and meta['voice'].get('codec') == 'I2sSimplex':
   # Native constructors can explicitly select the right microphone channel
   # or both speaker slots. A pin-only audit would miss silent hardware.
   match=re.search(r'static NoAudioCodecSimplex\s+\w+\((.*?)\);', native, re.S)
   if not match:raise ValueError(f'{name}: missing native simplex constructor')
   args=[x.strip() for x in re.sub(r'//[^\n]*', '', match[1]).split(',')]
   masks={'I2S_STD_SLOT_LEFT':1,'I2S_STD_SLOT_RIGHT':2,'I2S_STD_SLOT_BOTH':3}
   expected=(masks[args[5]],masks[args[9]]) if len(args)==10 else (1,1)
   if len(args) not in (8,10):raise ValueError(f'{name}: review native constructor')
   implementation='\n'.join(f.read_text() for f in sources)
   config=(source/'config.h').read_text()
   profile=implementation.split('bool VoiceAudioProfile(',1)[1].split('return true;',1)[0]
   for field,macro in [('bclk','SPK_GPIO_BCLK'),('ws','SPK_GPIO_LRCK'),('dout','SPK_GPIO_DOUT'),('mic_bclk','MIC_GPIO_SCK'),('mic_ws','MIC_GPIO_WS'),('din','MIC_GPIO_DIN')]:
    values=re.findall(r'^\s*#define\s+AUDIO_I2S_'+macro+r'\s+GPIO_NUM_(\d+)',config,re.M)
    assigned=re.search(r'\bc\.'+field+r'\s*=\s*(\d+)',profile)
    if len(values)!=1 or not assigned or int(assigned[1])!=int(values[0]):raise ValueError(f'{name}: native {field} pin mismatch')

   for key,value in zip(['speaker_slot_mask','microphone_slot_mask'],expected):
    assigned=re.search(r'\bc\.'+key+r'\s*=\s*(\d+)', implementation)
    actual=int(assigned[1]) if assigned else 1
    if actual!=value or meta['voice'].get(key,1)!=value:raise ValueError(f'{name}: native {key} mismatch')
  codecs=sorted(set(re.findall(r'\b(?:Es\d+AudioCodec|BoxAudioCodec|NoAudioCodec\w*|DummyAudioCodec)\b',native)))
  rows.append(dict(variant=name,target=variant['target'],status='wired_unverified' if wired else 'pending_native_audio_port',upstream_codecs=codecs,source_board=meta.get('source_board'),hardware_verified=False))
 return dict(wired=sum(r['status']=='wired_unverified' for r in rows),pending=sum(r['status']=='pending_native_audio_port' for r in rows),variants=rows)
def main():
 parser=argparse.ArgumentParser();parser.add_argument('--upstream',type=Path,required=True);parser.add_argument('--local-app',type=Path,default=ROOT.parent/'xiaozhi-esp32');parser.add_argument('--output',type=Path,required=True);args=parser.parse_args()
 result=audit(args.upstream,args.local_app);args.output.write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n');print(f"Voice ports: {result['wired']} wired, {result['pending']} pending; no hardware claims")
if __name__=='__main__':main()
