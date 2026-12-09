"""Native modem baud transitions must support the PCM stream's wire rate."""
import shutil,subprocess,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
class Ml307BaudTests(unittest.TestCase):
 def test_existing_fast_rate_upgrade_ack_and_recheck_failures(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);(p/'main.cpp').write_text(r'''
#include "Ml307Baud.hpp"
#include <cassert>
#include <vector>
struct Modem {int module=115200,host=0,upgrades=0;bool upgrade_ok=true,verify_ok=true,select_ok=true;std::vector<int>selected;
 bool Run(){return ml307::ConfigureBaud([&](int rate){if(!select_ok)return false;host=rate;selected.push_back(rate);return true;},[&]{return host==module&&(upgrades==0||verify_ok);},[&]{assert(host==module&&host==115200);++upgrades;if(!upgrade_ok)return false;module=921600;return true;});}};
int main(){Modem fast;fast.module=921600;assert(fast.Run());assert(fast.upgrades==0&&fast.selected==std::vector<int>{921600});
 Modem slow;assert(slow.Run());assert(slow.module==921600&&slow.host==921600&&slow.upgrades==1);assert((slow.selected==std::vector<int>{921600,115200,921600}));
 Modem rejected;rejected.upgrade_ok=false;assert(!rejected.Run());assert(rejected.host==115200&&rejected.module==115200&&rejected.upgrades==1);
 Modem unresponsive;unresponsive.module=9600;assert(!unresponsive.Run()&&unresponsive.upgrades==0);
 Modem recheck;recheck.verify_ok=false;assert(!recheck.Run()&&recheck.host==921600&&recheck.upgrades==1);
 Modem no_uart;no_uart.select_ok=false;assert(!no_uart.Run()&&no_uart.upgrades==0&&no_uart.selected.empty());
}
''')
   compiler=shutil.which('c++');subprocess.run([compiler,'-std=c++17','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(ROOT/'main/network'),str(p/'main.cpp'),'-o',str(p/'test')],check=True);subprocess.run([str(p/'test')],check=True)
