"""SDK protection is restored on each real partition-table commit path."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class PartitionTableWriteTests(unittest.TestCase):
    def test_scoped_protection_factory_only_bounds_and_readback(self):
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            (folder / 'esp_private').mkdir()
            (folder / 'esp_flash.h').write_text(r'''
#pragma once
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
constexpr int ESP_OK=0,ESP_PARTITION_TYPE_APP=0,ESP_PARTITION_SUBTYPE_APP_FACTORY=0;
struct esp_flash_t{};
inline esp_flash_t chip,*esp_flash_default_chip=&chip;
struct esp_partition_t{int type=0,subtype=0;};
inline esp_partition_t running;
inline bool protected_now=true,fail_disable=false,fail_erase=false,fail_write=false,fail_read=false,corrupt_read=false;
inline int toggles=0,erases=0,writes=0,reads=0;
inline std::array<uint8_t,4096> flash{};
inline int esp_flash_set_dangerous_write_protection(esp_flash_t*c,bool protect){assert(c==&chip);++toggles;if(!protect&&fail_disable)return -1;protected_now=protect;return 0;}
inline int esp_flash_erase_region(esp_flash_t*c,uint32_t offset,size_t size){assert(c==&chip&&!protected_now&&offset==0x8000&&size==4096);++erases;flash.fill(255);return fail_erase?-1:0;}
inline int esp_flash_write(esp_flash_t*c,const void*p,uint32_t offset,size_t size){assert(c==&chip&&!protected_now&&offset==0x8000&&size==4096);++writes;std::memcpy(flash.data(),p,size);return fail_write?-1:0;}
inline int esp_flash_read(esp_flash_t*c,void*p,uint32_t offset,size_t size){assert(c==&chip&&protected_now&&offset>=0x8000&&offset+size<=0x9000);++reads;std::memcpy(p,flash.data()+offset-0x8000,size);if(corrupt_read)static_cast<uint8_t*>(p)[0]^=1;return fail_read?-1:0;}
''')
            (folder / 'esp_ota_ops.h').write_text('#pragma once\n#include "esp_flash.h"\ninline const esp_partition_t* esp_ota_get_running_partition(){return &running;}\n')
            (folder / 'esp_private/esp_flash_internal.h').write_text('#include "esp_flash.h"\n')
            (folder / 'test.cpp').write_text(r'''
#include "app_manager/PartitionTableWrite.hpp"
int main(){
 std::array<uint8_t,4096> bytes{};bytes.fill(42);
 assert(partition_table::Write(bytes.data(),bytes.size()));assert(protected_now&&toggles==2&&erases==1&&writes==1&&reads==64&&bytes==flash);
 int previous=toggles;assert(!partition_table::Write(nullptr,4096));assert(!partition_table::Write(bytes.data(),4095));assert(!partition_table::Write(bytes.data(),4097));assert(toggles==previous);
 running.subtype=16;assert(!partition_table::Write(bytes.data(),4096));assert(toggles==previous);running.subtype=0;
 running.type=1;assert(!partition_table::Write(bytes.data(),4096));assert(toggles==previous);running.type=0;
 esp_flash_default_chip=nullptr;assert(!partition_table::Write(bytes.data(),4096));assert(toggles==previous);esp_flash_default_chip=&chip;
 fail_disable=true;assert(!partition_table::Write(bytes.data(),4096));assert(protected_now&&erases==1);fail_disable=false;
 previous=writes;fail_erase=true;assert(!partition_table::Write(bytes.data(),4096));assert(protected_now&&writes==previous);fail_erase=false;
 fail_write=true;assert(!partition_table::Write(bytes.data(),4096));assert(protected_now);fail_write=false;
 fail_read=true;assert(!partition_table::Write(bytes.data(),4096));assert(protected_now);fail_read=false;
 corrupt_read=true;assert(!partition_table::Write(bytes.data(),4096));assert(protected_now);corrupt_read=false;
 assert(partition_table::Write(bytes.data(),4096));assert(protected_now&&bytes==flash);
}
''')
            subprocess.run([shutil.which('c++'), '-std=c++17', '-Wall', '-Wextra',
                            '-Werror', '-fsanitize=address,undefined',
                            '-I' + str(folder), '-I' + str(ROOT / 'main'),
                            str(folder / 'test.cpp'), '-o', str(folder / 'test')], check=True)
            subprocess.run([str(folder / 'test')], check=True)
