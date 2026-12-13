"""Exercise production microphone gestures and actual voice event/action parsing."""
from pathlib import Path
import os, shutil, subprocess, tempfile, unittest
from host_prefix import library_flags
ROOT=Path(__file__).resolve().parents[2]
def write_voice_stubs(p):
    (p/'freertos').mkdir()
    (p/'freertos/FreeRTOS.h').write_text('#pragma once\n#define portMAX_DELAY 0\n#define pdPASS 1\n#define pdMS_TO_TICKS(x) (x)\n')
    (p/'freertos/semphr.h').write_text('#pragma once\nusing SemaphoreHandle_t=void*;inline void* xSemaphoreCreateMutex(){return (void*)1;}inline void xSemaphoreTake(void*,int){} inline void xSemaphoreGive(void*){}\n')
    (p/'freertos/task.h').write_text('#pragma once\nusing TaskHandle_t=void*;inline int xTaskCreate(void(*)(void*),const char*,int,void*,int,void**){return 0;} inline void vTaskDelete(void*){} inline unsigned waited_ms=0;inline void(*delay_hook)()=nullptr;inline void vTaskDelay(int ms){waited_ms+=ms;if(delay_hook)delay_hook();}\n')
    for name in ['board.h','market_auth.h','AppRegistry.hpp','config.h','QueryValue.hpp','esp_timer.h']:(p/name).write_text('#pragma once\n')
    (p/'esp_timer.h').write_text('#pragma once\n#include <cstdint>\ninline int64_t now_us=0;\ninline int64_t esp_timer_get_time(){return now_us;}\n')
    (p/'market_auth.h').write_text('#pragma once\n#include <cstring>\ninline bool market_auth_clear_if(const char* token){return token && !std::strcmp(token,"current");}\n')

class VoiceTests(unittest.TestCase):
 def test_hold_cancels_failed_sample_and_drag(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'main.cc').write_text(r'''
#include "voice/hold.hpp"
#include <cassert>
using namespace voice_input;
int main(){Hold h;assert(h.Update(true,true,true,0)==Edge::None);
 assert(h.Update(true,true,true,349999)==Edge::None);
 assert(h.Update(true,true,true,350000)==Edge::Begin);
 assert(h.Update(true,true,true,500000)==Edge::None);
 assert(h.Update(true,false,true,550000)==Edge::End);
 assert(h.Update(true,false,true,600000)==Edge::None);
 h.Update(true,true,true,700000);h.Update(true,true,true,1100000);
 assert(h.Update(false,false,false,1200000)==Edge::Cancel);
 assert(h.Update(true,true,true,1800000)==Edge::None);
 assert(h.Update(true,false,true,1900000)==Edge::None);
 h.Update(true,true,true,2000000);h.Update(true,true,true,2400000);
 assert(h.Update(true,true,false,2500000)==Edge::Cancel);
 assert(h.Update(true,false,true,2600000)==Edge::None);
 h.Update(true,true,true,3000000);assert(h.Update(true,false,true,3100000)==Edge::None);
}
''');self.compile_run(p,[str(p/'main.cc')])
 def compile_run(self,p,sources,extra=()):
  compiler=os.environ.get('CXX') or shutil.which('c++')
  subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-I'+str(p),'-I'+str(ROOT/'main'),'-I'+str(ROOT/'main/i18n'),*sources,*extra,'-o',str(p/'test')],check=True)
  subprocess.run([str(p/'test')],check=True)
 def test_real_parser_rejects_stale_wrong_hash_and_uninstall(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);write_voice_stubs(p)
   (p/'main.cc').write_text(r'''
#define private public
#include "voice/client.hpp"
#undef private
#include <cassert>
#include <cstring>
#include "esp_timer.h"
int main(){auto &c=VoiceClient::Instance();VoiceSnapshot snapshot;snapshot.count=7;
 c.Snapshot(snapshot);assert(snapshot.count==0&&snapshot.page==1);
 c.mutex_=(void*)1;c.active_=true;c.allow_actions_=true;
 assert(c.Event(R"({"type":"ready","sample_rate":16000,"format":"pcm_s16le","channels":1})"));
 assert(c.Event(R"({"type":"results","generation":1,"selection":{"mode":"install","revision":4,"total":1,"page":1,"apps":[{"id":"game","name":"游戏","version":"1","sha256":"abc"}]}})"));
 c.Displayed(4);
 c.Snapshot(snapshot);
 const uint64_t accepted_results=snapshot.results_changed;
 assert(!c.Event(R"({"type":"results","generation":1,"selection":{"revision":5,"apps":{}}})"));
 assert(!c.Event(R"({"type":"results","generation":1,"selection":{"revision":6,"apps":[],"filter":[]}})"));
 c.Snapshot(snapshot);
 assert(snapshot.results_changed==accepted_results&&snapshot.revision==4&&snapshot.count==1);
 assert(c.Event(R"({"type":"action","generation":0,"action":{"kind":"install","id":"game","version":"1","sha256":"abc","revision":4}})"));VoiceAction ignored;assert(!c.TakeAction(ignored));

 assert(!c.Event(R"({"type":"action","generation":1,"action":{"kind":"install","id":"game","version":"1","sha256":"evil","revision":4}})"));
 assert(!c.Event(R"({"type":"action","generation":1,"action":{"kind":"install","id":"game","version":"1","sha256":"abc","revision":3}})"));
 assert(!c.Event(R"({"type":"action","generation":1,"action":{"kind":"uninstall","id":"game"}})"));
 assert(c.Event(R"({"type":"action","generation":1,"action":{"kind":"install","id":"game","version":"1","sha256":"abc","revision":4}})"));
 VoiceAction a;assert(!c.TakeAction(a)&&c.action_pending_);
 assert(c.Event(R"({"type":"idle","turn":1})"));
 assert(!c.TakeAction(a)&&c.action_pending_);
 assert(c.Event(R"({"type":"idle","turn":0})"));
 now_us=99999;assert(!c.TakeAction(a)&&c.action_pending_);
 now_us=100000;assert(c.TakeAction(a));assert(!strcmp(a.id,"game"));assert(!c.TakeAction(a));
 assert(c.Event(R"({"type":"action","generation":1,"action":{"kind":"install","id":"game","version":"1","sha256":"abc","revision":4}})"));
 c.Close();assert(!c.TakeAction(a)&&!c.playback_allowed_);
 c.active_=true;assert(c.Event(R"({"type":"action","generation":1,"action":{"kind":"install","id":"game","version":"1","sha256":"abc","revision":4},"turn":0})"));assert(!c.TakeAction(a));c.turn_=0;c.allow_actions_=true;
 assert(c.Event(R"({"type":"results","generation":1,"selection":{"mode":"open","revision":5,"total":1,"page":1,"apps":[{"id":"game","name":"游戏","version":"1"}]}})"));
 c.Snapshot(snapshot);assert(snapshot.installed_mode);
 assert(!c.Event(R"({"type":"ready","sample_rate":24000,"format":"opus","channels":1})"));
 const char* revoked=R"({"type":"error","message":"registration_required"})";
 assert(!c.Event(revoked,"stale"));c.Snapshot(snapshot);assert(!snapshot.registration_required);
 assert(c.Event(revoked,"current"));c.Snapshot(snapshot);assert(snapshot.registration_required);
 assert(!c.Event("bad json"));c.Close();assert(!c.TakeAction(a));
 c.task_=(void*)1;assert(!c.CloseAndWait(20));assert(waited_ms==20&&!c.active_);assert(!c.TakeAction(a));
 waited_ms=0;delay_hook=[](){if(waited_ms>=30)VoiceClient::Instance().task_=nullptr;};
 assert(c.CloseAndWait(12000));assert(waited_ms==30);delay_hook=nullptr;
 waited_ms=0;assert(c.CloseAndWait(0));assert(waited_ms==0);

 // Automatic mode: release is not part of the state machine; processing stops
 // capture, idle requests playback acknowledgement, and session close discards actions.
 c.active_=true;c.turn_=8;
 strcpy(c.focus_,"tap-target");c.state_.ready=true;
 assert(!c.Favorite("other",true));assert(c.Favorite("tap-target",true));assert(c.favorite_==1&&!strcmp(c.favorite_id_,"tap-target"));assert(!c.Favorite("tap-target",false));
 c.Browse(2);assert(c.browse_==2);
 c.View("mine",c.generation_+1,true,"different");assert(!c.browse_);
 assert(c.at_root_);const auto old_view=c.view_revision_;
 c.View("mine",c.generation_,false,"different");assert(!c.at_root_&&c.view_revision_>old_view);assert(c.favorite_==0&&c.Conversing());
 const auto list_view=c.view_revision_;
 c.View("mine",c.generation_,false,"different",nullptr,0,0,0,nullptr,0,"","","",true);
 assert(c.app_detail_&&c.view_revision_>list_view&&c.focus_dirty_&&c.Conversing());
 c.View("mine",c.generation_,false,"different");
 assert(!c.app_detail_&&c.view_revision_>list_view+1);
 assert(c.Favorite("different",false));assert(c.favorite_==-1);c.Browse(3);c.Close();assert(!c.favorite_&&!c.browse_);
 c.active_=true;c.turn_=8;c.generation_=1;c.allow_actions_=true;

 assert(c.Event(R"({"type":"ready","sample_rate":16000,"format":"pcm_s16le","channels":1})"));
 assert(c.next_turn_&&c.Conversing());c.next_turn_=false;
 assert(c.Event(R"({"type":"listening","turn":8})"));c.Snapshot(snapshot);assert(snapshot.listening);
 assert(c.Event(R"({"type":"processing","turn":8})"));c.Snapshot(snapshot);assert(!snapshot.listening);
 assert(c.Event(R"({"type":"idle","turn":7})"));assert(!c.playback_ack_);
 assert(c.Event(R"({"type":"action","generation":1,"turn":8,"action":{"kind":"favorite","id":"tap-target"}})"));
 assert(c.Event(R"({"type":"idle","turn":8})"));assert(c.playback_ack_);
 assert(!c.TakePlaybackAck()&&c.playback_ack_);assert(c.TakeAction(a)&&!strcmp(a.kind,"favorite"));
 assert(c.TakePlaybackAck()&&!c.playback_ack_);assert(!c.TakePlaybackAck());
 assert(c.Event(R"({"type":"action","generation":1,"turn":8,"action":{"kind":"next_screen","revision":4}})"));
 assert(c.TakeAction(a)&&!strcmp(a.kind,"next_screen")&&a.revision==4);
 assert(c.Event(R"({"type":"action","generation":1,"turn":8,"action":{"kind":"prev_screen","revision":4}})"));
 assert(c.TakeAction(a)&&!strcmp(a.kind,"prev_screen")&&a.revision==4);
 c.action_pending_=true;c.allow_actions_=true;strcpy(c.state_.text,"old response");
 assert(c.Event(R"({"type":"session_end","reason":"idle_timeout"})"));
 assert(!c.Conversing()&&!c.active_&&!c.allow_actions_&&!c.TakeAction(a));
 c.Snapshot(snapshot);char status[160];c.StatusText(status,sizeof(status));
 assert(!snapshot.text[0]&&!strcmp(status,"Conversation ended after silence"));
 c.active_=true;c.action_pending_=true;c.allow_actions_=true;
 assert(!c.ToggleConversation());assert(!c.Conversing()&&!c.TakeAction(a));
 c.active_=true;c.state_.ready=true;c.state_.listening=true;c.playback_allowed_=true;
 const auto changed=c.state_.changed;VoiceClient::Task(&c);
 assert(!c.active_&&!c.state_.ready&&!c.state_.listening&&!c.playback_allowed_&&c.state_.changed>changed);

}
''')
   flags=library_flags('cjson','cjson')
   self.compile_run(p,[str(ROOT/'main/voice/client.cpp'),str(p/'main.cc')],flags)
