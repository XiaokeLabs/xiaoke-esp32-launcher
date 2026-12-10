"""Production factory promotion across failures, resets and untrusted staging rejection."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from host_prefix import library_flags

ROOT = Path(__file__).resolve().parents[2]


class CoreUpdateTests(unittest.TestCase):
    def test_production_preflight_uses_device_capacity_without_requiring_unused_reserve(self):
        source=(ROOT/'main/network/http_client.cpp').read_text()
        start=source.index('bool http_install_artifact(')
        end=source.index('    PendingLayout pending{};',start)
        # Execute the real policy before the first queue/download/layout
        # operation; schema and later writes are covered by their own gates.
        prefix=source[start:end]+'    (void)progress; (void)context; (void)replace; (void)install_icon; return true;\n}\n'
        with tempfile.TemporaryDirectory() as temporary:
            folder=Path(temporary)
            program=r'''
#include "http_client.h"
#include <cassert>
#include <atomic>
#include <cstring>
#define CONFIG_IDF_TARGET "esp32s3"
#define XIAOKE_LAYOUT_ID "test-layout"
constexpr int ESP_OK=0,ESP_PARTITION_TYPE_APP=0,ESP_PARTITION_SUBTYPE_APP_FACTORY=0;
bool from_factory=true,active=false,schema=true,flash_ok=true,has_factory=true;
struct esp_partition_t {uint32_t size;};
esp_partition_t factory{0x1c0000};
struct Board {static Board& GetInstance(){static Board b;return b;}const char* name(){return "board";}};
class AppManager {public: bool running_from_factory(){return from_factory;}};
const char* install_error=nullptr;
const std::atomic<bool>*install_cancel=nullptr;
bool install_cancelled(){return install_cancel&&install_cancel->load();}
bool market_auth_binding(uint64_t&,uint64_t&){return false;}
bool core_update_active(){return active;}
namespace partition_table { bool CurrentChecksummed(){return true;} }
#define ESP_LOGE(...) ((void)0)
const esp_partition_t* esp_partition_find_first(int,int,const char*){return has_factory?&factory:nullptr;}
int esp_flash_get_size(void*,uint32_t* size){*size=0x1000000;return flash_ok?ESP_OK:1;}
bool manifest_validate_artifact(const ManifestApp*,size_t,const char*,const char*,const char*){return schema;}
'''+prefix+r'''
int main(){
 AppManager manager;ManifestApp app{};app.is_base=true;bool restart=true;
 app.app_image_size=0x1b0000;assert(http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));
 assert(!restart);
 // Existing 1.75MiB device may consume its initial 128KiB growth reserve.
 assert(app.app_image_size+128*1024>factory.size);
 app.app_image_size=factory.size;assert(http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));
 ++app.app_image_size;assert(!http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));
 assert(std::strstr(install_error,"Full recovery"));
 app.app_image_size=1024;app.install_partition_count=1;assert(!http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));
 app.install_partition_count=0;has_factory=false;assert(!http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));has_factory=true;
 app.is_base=false;app.app_image_size=0x300000;
 assert(http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr)); // App is allocated in the pool, not factory.
 active=true;assert(!http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));active=false;
 from_factory=false;assert(!http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));from_factory=true;
 flash_ok=false;assert(!http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));flash_ok=true;
 schema=false;assert(!http_install_artifact(app,&manager,restart,nullptr,nullptr,nullptr));
 assert(!http_install_artifact(app,nullptr,restart,nullptr,nullptr,nullptr));
}
'''
            (folder/'test.cc').write_text(program)
            subprocess.run([os.environ.get('CXX') or shutil.which('c++'),'-std=c++17','-O1',
                '-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
                '-I'+str(ROOT/'main/manifest'),'-I'+str(ROOT/'main/network'),
                '-I'+str(ROOT/'main/app_manager'),str(folder/'test.cc'),'-o',str(folder/'test')],check=True)
            subprocess.run([str(folder/'test')],check=True)

    def test_promotion_power_loss_marker_required(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            (folder / 'esp_partition.h').write_text(r'''
#pragma once
#include <cstdint>
#include <cstddef>
using esp_err_t=int;
constexpr int ESP_OK=0, ESP_ERR_NOT_FOUND=1, ESP_FAIL=2, ESP_ERR_NVS_NOT_FOUND=3;
constexpr int ESP_PARTITION_TYPE_APP=0, ESP_PARTITION_SUBTYPE_APP_FACTORY=0;
constexpr int ESP_PARTITION_SUBTYPE_ANY=255, ESP_PARTITION_SUBTYPE_APP_OTA_MIN=16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX=32;
struct esp_partition_t {uint32_t address,size;uint8_t type,subtype;char label[17];uint32_t erase_size=4096;};
const esp_partition_t* esp_partition_find_first(int,int,const char*);
int esp_partition_read(const esp_partition_t*,size_t,void*,size_t);
int esp_partition_erase_range(const esp_partition_t*,size_t,size_t);
int esp_partition_copy(const esp_partition_t*,uint32_t,const esp_partition_t*,uint32_t,size_t);
''')
            (folder / 'nvs.h').write_text(r'''
#pragma once
#include "esp_partition.h"
using nvs_handle_t=int;
constexpr int NVS_READONLY=0,NVS_READWRITE=1,NVS_READWRITE_PURGE=2;
int nvs_open(const char*,int,nvs_handle_t*);
int nvs_get_blob(nvs_handle_t,const char*,void*,size_t*);
int nvs_set_blob(nvs_handle_t,const char*,const void*,size_t);
int nvs_erase_key(nvs_handle_t,const char*);
inline int nvs_purge_all(nvs_handle_t){return ESP_OK;}
int nvs_commit(nvs_handle_t);
void nvs_close(nvs_handle_t);
constexpr int ESP_ERR_NVS_NOT_ENOUGH_SPACE = 4357;
struct nvs_stats_t { size_t available_entries; };
inline int nvs_get_stats(const char*, nvs_stats_t* s) { s->available_entries=630; return ESP_OK; }
inline int nvs_erase_all(nvs_handle_t) { return ESP_ERR_NVS_NOT_FOUND; }
''')
            (folder / 'esp_app_desc.h').write_text(r'''
#pragma once
#include <cstdint>
struct esp_app_desc_t {char project_name[32];char version[32];};
const esp_app_desc_t* esp_app_get_description();
''')
            (folder / 'esp_ota_ops.h').write_text(r'''
#pragma once
#include "esp_partition.h"
#include "esp_app_desc.h"
const esp_partition_t* esp_ota_get_running_partition();
int esp_ota_set_boot_partition(const esp_partition_t*);
int esp_ota_get_partition_description(const esp_partition_t*,esp_app_desc_t*);
void esp_restart();
''')
            (folder / 'esp_image_format.h').write_text(r'''
#pragma once
#include "esp_partition.h"
struct esp_image_header_t {uint8_t data[24];};
struct esp_image_segment_header_t {uint8_t data[8];};
struct esp_partition_pos_t {uint32_t offset,size;};
struct esp_image_metadata_t {uint32_t image_len;};
constexpr int ESP_IMAGE_VERIFY=0;
int esp_image_verify(int,const esp_partition_pos_t*,esp_image_metadata_t*);
''')
            (folder / 'sdkconfig.h').write_text('#define CONFIG_XIAOKE_BASE_CODE "test-launcher"\n'
                                                '#define XIAOKE_OTA_IMAGE_IDENTITY 1\n')
            (folder / 'esp_flash.h').write_text('#pragma once\n#include <cstdint>\n#include <cstddef>\n'
                                                'int esp_flash_read(void*,void*,uint32_t,size_t);\n')
            (folder / 'esp_flash_partitions.h').write_text('#pragma once\n#include "core_update_cleanup.hpp"\n'
                'constexpr int ESP_PARTITION_MAGIC_MD5 = 0xEBEB;\n'
                'int esp_partition_table_verify(const esp_partition_info_t*,bool,int*);\n')
            http = (ROOT/'main/network/http_client.cpp').read_text()
            def function(signature):
                start=http.index(signature); end=http.index('{',start)+1; depth=1
                while depth:
                    depth += (http[end]=='{')-(http[end]=='}'); end+=1
                return http[start:end]
            from test_install_geometry import function as extract
            (folder/'pending_layout.inc').write_text(extract((ROOT/'main/app_manager/AppManager.hpp').read_text(), 'struct PendingLayout')+';')
            (folder/'cleanup.cc').write_text('#include "core_update_cleanup.hpp"\n#include <cstring>\n'+
                '\n'.join(function(s) for s in ['bool same_label(', 'bool dynamic_app(',
                    'bool normalize_ota_subtypes(', 'bool http_finish_core_update(']))
            cxx = os.environ.get('CXX') or shutil.which('c++')
            subprocess.run([
                cxx, '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror',
                '-Dpsa_crypto_init=core_test_crypto_init',
                '-fsanitize=address,undefined', '-fno-omit-frame-pointer',
                '-I'+str(folder), '-I'+str(ROOT/'main/app_manager'), '-I'+str(ROOT/'main/manifest'),
                '-I'+str(ROOT/'scripts/tests'),
                *library_flags('mbedtls', 'mbedcrypto'),
                str(ROOT/'main/app_manager/CoreUpdate.cpp'), str(ROOT/'scripts/tests/local_display_no_flash.cc'),str(ROOT/'main/app_manager/AppRegistry.cpp'),
                str(ROOT/'scripts/tests/core_update_test.cc'), str(folder/'cleanup.cc'),
                '-o', str(folder/'test'),
            ], check=True)
            subprocess.run([str(folder/'test')], check=True)

    def test_factory_budget_rounding_and_fixed_board_profiles(self):
        import json
        import sys
        sys.path.insert(0, str(ROOT/'contracts'))
        from layout import FACTORY_GROWTH_RESERVE, recommended_factory_size, partition_csv
        self.assertEqual(FACTORY_GROWTH_RESERVE, 128*1024)
        for threshold, budget in [(0x160000, 0x180000), (0x160001, 0x1c0000),
                                  (0x1a0000, 0x1c0000), (0x1a0001, 0x200000)]:
            self.assertEqual(recommended_factory_size(threshold, 16), budget)
        self.assertEqual(recommended_factory_size(0x150001, 4, 0x160000), 0x160000)
        for size, flash, compact in [(0,16,None),(0x1e0001,16,None),(0x160001,4,0x160000)]:
            with self.assertRaises(ValueError): recommended_factory_size(size, flash, compact)
        budgets = json.loads((ROOT/'catalog/factory-budgets.json').read_text())['variants']
        catalog = json.loads((ROOT/'catalog/base-boards.json').read_text())['variants']
        self.assertEqual(set(budgets), {v['name'] for v in catalog})
        for profile in catalog:
            budget = budgets[profile['name']]
            self.assertEqual(budget['flash_mb'], profile['flash_mb'])
            partition_csv(profile['flash_mb'], budget['factory_size'])
            if profile['flash_mb'] > 4:
                self.assertIn(budget['factory_size'], (0x180000,0x1c0000,0x200000))
                self.assertGreaterEqual(budget['factory_size']-budget['measured_baseline_bytes'],128*1024)
