"""Build real Core HTTP handlers + Wi-Fi settings with simulated ESP radio/NVS.
Only SDK IO is replaced. No copied business-handler implementation is maintained.
"""
import argparse
from pathlib import Path
import subprocess
ROOT=Path(__file__).resolve().parents[2]
HERE=Path(__file__).resolve().parent
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--output',type=Path,default=ROOT/'.cache/wifi-portal')
OUT=parser.parse_args().output.resolve();OUT.mkdir(parents=True,exist_ok=True)
source=(ROOT/'main/network/wifi_manager.cpp').read_text()
# The host web server serves the exact embedded gzip bytes. Compile the captive
# redirect and HTTP handlers from the production source.
start=source.index('static esp_err_t portal_scan(')
end=source.index('static void register_uri(',start)
json_fn=source[source.index('static esp_err_t send_json('):source.index('static esp_err_t portal_captive(httpd_req_t *req);')]
captive_fn=source[source.index('static esp_err_t portal_captive(httpd_req_t *req) {'):start]
aliases=source[source.index('const char *captive[] = {'):source.index('for (const char *u : captive)')]
notice=source[source.index('enum class PortalNotice'):source.index('static base_ui::StatusTone portal_tone()')]
text='\n'.join(['#include "sdk_stubs.hpp"',notice,json_fn,captive_fn,aliases,source[start:end],(HERE/'runner.cc').read_text()])
(OUT/'handlers.cc').write_text(text)
subprocess.run(['clang','-c',str(ROOT/'components/cjson/cJSON.c'),'-o',str(OUT/'cjson.o')],check=True)
subprocess.run(['clang','-c',str(ROOT/'main/i18n/i18n_strings.c'),'-o',str(OUT/'i18n.o')],check=True)
subprocess.run(['clang++','-std=c++17','-g','-fsanitize=address,undefined','-I'+str(HERE),'-I'+str(ROOT/'main/network'),'-I'+str(ROOT/'main/i18n'),'-I'+str(ROOT/'components/cjson'),str(OUT/'handlers.cc'),str(ROOT/'main/network/wifi_settings.cpp'),str(OUT/'cjson.o'),str(OUT/'i18n.o'),'-o',str(OUT/'backend')],check=True)
print(OUT/'backend')
