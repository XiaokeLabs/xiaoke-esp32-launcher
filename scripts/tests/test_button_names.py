"""Execute the production labels for every distinct exact-board naming profile."""
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class PhysicalButtonNames(unittest.TestCase):
    def test_all_profiles_keep_boot_rst_and_localize_only_generic_roles(self):
        boards = json.loads((ROOT/'catalog/button-names.json').read_text())['boards']
        variants = json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']
        self.assertEqual(set(boards), {variant['name'] for variant in variants})
        profiles = {tuple(row['labels'][key] for key in ('confirm','back','previous','next')) +
                    (int(row['dedicated_back']), int(row['voice_button']),int(row.get('back_direction',0)),
                     int(row['selection_back'])) for row in boards.values()}
        profiles.add(('RST','RST','','',0,1,0,0))
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            (folder/'board.h').write_text('''#pragma once
struct Board {bool touch=false;const char *hint="Up/down: choose; confirm: open; hold confirm: return";
static Board &GetInstance(){static Board board;return board;}
bool HasPointer()const{return touch;}bool HasPhysicalColumnGesture()const{return true;}
int DisplayWidth()const{return 320;}int DisplayHeight()const{return 320;}
const char *name()const{return "test";} const char *PrimaryControlLabel()const{return nullptr;}
const char *NextControlLabel()const{return nullptr;}const char*PhysicalNavigationHint()const{return hint;}};
''')
            (folder/'test.cpp').write_text(r'''
#include "button_names.hpp"
#include <cassert>
#include <string>
int main(){
 for(const char*locale:{"en","zh-CN","ja"}){
  i18n_set_lang(locale);Board &b=Board::GetInstance();b=Board{};
  for(auto role:{base_ui::KeyName::Confirm,base_ui::KeyName::Back,base_ui::KeyName::Previous,base_ui::KeyName::Next}){
   const char*expected=role==base_ui::KeyName::Confirm?XIAOKE_CONFIRM_KEY_NAME:role==base_ui::KeyName::Back?XIAOKE_BACK_KEY_NAME:role==base_ui::KeyName::Previous?XIAOKE_PREVIOUS_KEY_NAME:XIAOKE_NEXT_KEY_NAME;
   std::string got=base_ui::key_name(role);assert(!got.empty());if(*expected)assert(got==i18n_text(expected));
  }
  std::string hint=base_ui::navigation_hint(b);
  if(*XIAOKE_CONFIRM_KEY_NAME){assert(hint.find(base_ui::primary_key_name())!=std::string::npos);
   if(std::string(XIAOKE_CONFIRM_KEY_NAME)=="BOOT"||std::string(XIAOKE_CONFIRM_KEY_NAME)=="RST")
    assert(hint.find(i18n_text("confirm button"))==std::string::npos);
  }
  for(const char*source:{"Click: next; double-click: open; hold: return","Next: choose; confirm: open; hold confirm: return","Previous: choose; confirm: open; hold confirm: return"}){
   b.hint=source;hint=base_ui::navigation_hint(b);if(*XIAOKE_CONFIRM_KEY_NAME)assert(hint.find(base_ui::primary_key_name())!=std::string::npos);
  }
  if(XIAOKE_VOICE_BUTTON)assert(std::string(base_ui::voice_hint(b)).find(base_ui::primary_key_name())!=std::string::npos);
  b.touch=false;b.hint="Up/down: choose; confirm: open; hold confirm: return";
  assert(base_ui::show_column_key_hint(b,true));
  assert(!base_ui::show_column_key_hint(b,false));
  assert(*base_ui::column_key_hint(b));
  b.touch=true;
  assert(!base_ui::show_column_key_hint(b,true));
  assert(std::string(base_ui::navigation_hint(b)).size()>0);
  if(!XIAOKE_VOICE_BUTTON)assert(std::string(base_ui::voice_hint(b))==i18n_text("Hold microphone to start or end conversation"));
 }
}
''')
            for index, profile in enumerate(sorted(profiles)):
                with self.subTest(profile=profile):
                    defines = [f'-DXIAOKE_{role}_KEY_NAME="{label}"' for role,label in
                               zip(('CONFIRM','BACK','PREVIOUS','NEXT'), profile[:4])]
                    defines += [f'-DXIAOKE_DEDICATED_BACK={profile[4]}',f'-DXIAOKE_VOICE_BUTTON={profile[5]}',
                                f'-DXIAOKE_BACK_DIRECTION={profile[6]}',f'-DXIAOKE_SELECTION_BACK={profile[7]}']
                    binary = folder/str(index)
                    subprocess.run(shlex.split(os.environ.get('CXX','c++')) + ['-x', 'c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                        '-I'+str(folder),'-I'+str(ROOT/'main/ui'),'-I'+str(ROOT/'main/i18n'),*defines,
                        str(folder/'test.cpp'),str(ROOT/'main/i18n/i18n_strings.c'),'-o',str(binary)], check=True, capture_output=True)
                    subprocess.run([str(binary)], check=True, capture_output=True)
