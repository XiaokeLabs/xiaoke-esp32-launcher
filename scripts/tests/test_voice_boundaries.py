"""Bounded DSP, bus ownership and native TLS selection without real hardware."""
import os,shutil,subprocess,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
class VoiceBoundaries(unittest.TestCase):
 def test_native_voice_socket_latency_option_and_failure(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'lwip').mkdir()
   (p/'esp_transport.h').write_text('#pragma once\nusing esp_transport_handle_t=void*;inline int fd=3;inline int esp_transport_get_socket(void*){return fd;}\n')
   (p/'lwip/tcp.h').write_text('#pragma once\nconstexpr int TCP_NODELAY=1;\n')
   (p/'lwip/sockets.h').write_text('''#pragma once
#include <cassert>
constexpr int IPPROTO_TCP=6;
inline int socket_calls=0,socket_result=0;
inline int setsockopt(int socket,int level,int option,const void*value,unsigned size){assert(socket==3&&level==6&&option==1&&size==sizeof(int)&&*static_cast<const int*>(value)==1);++socket_calls;return socket_result;}
''')
   self.run_cpp(p,r'''
#include "voice/socket_options.hpp"
#include <cassert>
int main(){assert(VoiceLowLatencySocket(nullptr)&&socket_calls==1);socket_result=-1;assert(!VoiceLowLatencySocket(nullptr)&&socket_calls==2);fd=-1;assert(!VoiceLowLatencySocket(nullptr)&&socket_calls==2);}
''')
 def test_websocket_messages_set_fin_and_propagate_short_writes(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)
   (p/'esp_transport_ws.h').write_text('''#pragma once
using esp_transport_handle_t=void*;
enum ws_transport_opcodes_t {WS_TRANSPORT_OPCODES_TEXT=1,WS_TRANSPORT_OPCODES_BINARY=2,WS_TRANSPORT_OPCODES_CLOSE=8,WS_TRANSPORT_OPCODES_PING=9,WS_TRANSPORT_OPCODES_PONG=10,WS_TRANSPORT_OPCODES_FIN=128};
inline int wire_opcode=0,result=-999,calls=0,read_opcode=0;
inline int esp_transport_ws_send_raw(void*,ws_transport_opcodes_t op,const char*,int size,int){wire_opcode=op;++calls;return result==-999?size:result;}
inline int esp_transport_ws_get_read_opcode(void*){return read_opcode;}
''')
   self.run_cpp(p,r'''
#include "voice/ws_frame.hpp"
#include <cassert>
int main(){
 assert(VoiceSendMessage(nullptr,WS_TRANSPORT_OPCODES_TEXT,"{}",2,1000));assert(wire_opcode==0x81);
 assert(VoiceSendMessage(nullptr,WS_TRANSPORT_OPCODES_BINARY,"pcm",3,1000));assert(wire_opcode==0x82);
 result=2;assert(!VoiceSendMessage(nullptr,WS_TRANSPORT_OPCODES_BINARY,"pcm",3,1000));
 result=-1;assert(!VoiceSendMessage(nullptr,WS_TRANSPORT_OPCODES_TEXT,"{}",2,1000));
 const int previous=calls;assert(!VoiceSendMessage(nullptr,static_cast<ws_transport_opcodes_t>(0),"",0,1000));assert(calls==previous);
 read_opcode=WS_TRANSPORT_OPCODES_PING;assert(!VoiceReadEnded(nullptr,0));
 read_opcode=WS_TRANSPORT_OPCODES_PONG;assert(!VoiceReadEnded(nullptr,0));
 read_opcode=WS_TRANSPORT_OPCODES_TEXT;assert(!VoiceReadEnded(nullptr,0));
 assert(!VoiceReadEnded(nullptr,1280));assert(VoiceReadEnded(nullptr,-1));
 read_opcode=WS_TRANSPORT_OPCODES_CLOSE;assert(VoiceReadEnded(nullptr,0));
}
''')
 def run_cpp(self,p,code,extra=()):
  (p/'main.cpp').write_text(code);compiler=os.environ.get('CXX') or shutil.which('c++')
  subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-I'+str(p),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/boards/common'),*extra,str(p/'main.cpp'),'-o',str(p/'test')],check=True)
  subprocess.run([str(p/'test')],check=True)
 def test_pdm_resampler_passband_alias_rejection_and_reset(self):
  with tempfile.TemporaryDirectory() as d:
   self.run_cpp(Path(d),r'''
#include "voice/decimate.hpp"
#include <cassert>
#include <cmath>
#include <vector>
double response(double frequency){VoiceDecimate2 d;double sum=0;int count=0;int16_t out=0;for(int i=0;i<32000;++i)if(d.Push(std::lround(12000*std::sin(2*3.141592653589793*frequency*i/32000)),out)&&i>100){sum+=double(out)*out;++count;}return std::sqrt(sum/count)/(12000/std::sqrt(2.0));}
int main(){assert(response(1000)>.95&&response(6000)>.80);assert(response(10000)<.015&&response(14000)<.01);
 VoiceDecimate2 a,b;int16_t x=0,y=0;std::vector<int16_t> samples;
 for(int i=0;i<640;++i)if(a.Push(i-320,x))samples.push_back(x);assert(samples.size()==320);
 size_t at=0;for(int chunk=0;chunk<64;++chunk)for(int i=0;i<10;++i)if(b.Push(chunk*10+i-320,y))assert(samples[at++]==y);assert(at==320);
 b.Reset();for(int i=0;i<100;++i)if(b.Push(0,y))assert(y==0);
 for(int i=0;i<100;++i)b.Push(-32768,y);assert(y==-32768);
}
''')
 def test_tls_factory_uses_verified_native_transport_without_ssl_cast(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'esp_transport_ssl.h').write_text('''#pragma once
using esp_transport_handle_t=void*;inline int ssl_created=0,bundles=0;inline bool fail_ssl=false;
inline void*esp_transport_ssl_init(){++ssl_created;return fail_ssl?nullptr:reinterpret_cast<void*>(1);}
inline void esp_transport_ssl_crt_bundle_attach(void *h,void(*fn)()){if(h!=reinterpret_cast<void*>(1))__builtin_trap();++bundles;fn();}
''');(p/'esp_crt_bundle.h').write_text('#pragma once\ninline void esp_crt_bundle_attach(){}\n')
   self.run_cpp(p,r'''
#include "voice/transport.hpp"
#include <cassert>
struct Board{bool custom;void *handle;int calls=0;bool NeedsHttpTransport(){return custom;}void*CreateHttpTransport(){++calls;return handle;}};
int main(){Board at{true,reinterpret_cast<void*>(23)};assert(CreateVoiceTransport(at)==at.handle);assert(at.calls==1&&ssl_created==0&&bundles==0);
 at.handle=nullptr;assert(CreateVoiceTransport(at)==nullptr);assert(at.calls==2&&ssl_created==0);
 Board wifi{false,nullptr};assert(CreateVoiceTransport(wifi)==reinterpret_cast<void*>(1));assert(wifi.calls==0&&ssl_created==1&&bundles==1);
 fail_ssl=true;assert(CreateVoiceTransport(wifi)==nullptr);assert(bundles==1);
}
''')
 def test_i2c_bus_reuse_by_physical_pins_and_unknown_occupancy(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);stub=(ROOT/'scripts/tests/voice_driver_stubs.hpp').read_text()
   (p/'stubs.hpp').write_text(stub)
   for f in ['driver/i2c_master.h','soc/soc_caps.h']:
    q=p/f;q.parent.mkdir(parents=True,exist_ok=True);q.write_text('#include "stubs.hpp"\n')
   self.run_cpp(p,r'''
#include "i2c_registry.hpp"
#include <cassert>
int main(){codec_enabled=true;i2c_master_bus_config_t c{};c.i2c_port=0;c.sda_io_num=45;c.scl_io_num=0;void *screen=nullptr;assert(base_i2c::Create(&c,&screen)==0);
 void *audio=nullptr;int port=-1;bool owned=true;assert(base_i2c::Acquire(45,0,1,audio,port,owned)&&audio==screen&&port==0&&!owned&&bus_creates==1);
 assert(base_i2c::Acquire(38,39,0,audio,port,owned)&&audio!=screen&&port==1&&owned&&bus_creates==2);assert(base_i2c::Find(38,39)==audio);
 assert(base_i2c::Delete(audio)==0&&base_i2c::Find(38,39)==nullptr);assert(base_i2c::Delete(screen)==0);
 native_buses[0]=reinterpret_cast<void*>(77);assert(base_i2c::Acquire(1,2,0,audio,port,owned)&&port==1&&owned);assert(audio!=native_buses[0]);
 assert(!base_i2c::Acquire(3,4,0,screen,port,owned));assert(!base_i2c::Acquire(-1,-1,0,screen,port,owned));assert(base_i2c::Delete(audio)==0);
}
''')
