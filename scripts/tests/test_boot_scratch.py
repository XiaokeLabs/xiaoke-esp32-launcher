"""Run production boot scratch cleanup against a byte-addressable flash model."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]

SDK = r'''
#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
#include <array>
constexpr int ESP_OK=0, ESP_PARTITION_TYPE_APP=0, ESP_PARTITION_SUBTYPE_APP_FACTORY=0;
constexpr uint16_t ESP_PARTITION_MAGIC_MD5=0xebeb;
struct esp_partition_info_t {
    uint16_t magic;
    uint8_t type,subtype;
    struct {uint32_t offset,size;} pos;
    char label[16];
    uint32_t flags;
};
struct Running {int type,subtype; uint32_t address,size;} running{0,0,0x20000,0x200000};
auto esp_ota_get_running_partition(){return &running;}
void *esp_flash_default_chip=nullptr;
int esp_flash_set_dangerous_write_protection(void*,bool){assert(false);return -1;}
int esp_flash_write(void*,const void*,unsigned,unsigned){assert(false);return -1;}
std::array<uint8_t,0x14000> flash;
unsigned fail_at, interrupted, corrupt, erases;
int esp_flash_read(void*,void *dst,unsigned at,unsigned n){
    assert(at+n<=flash.size());
    if(at==fail_at)return -1;
    memcpy(dst,flash.data()+at,n);return 0;
}
int esp_flash_erase_region(void*,unsigned at,unsigned n){
    assert((at==0x12000 || at==0x13000) && n==4096);
    if(at==0x12000)for(unsigned i=0x13000;i<flash.size();i++)assert(flash[i]==255);
    ++erases;
    memset(flash.data()+at,255,interrupted==at?n/2:n);
    if(corrupt==at)flash[at+n-1]=1;
    return interrupted==at?-1:0;
}
int esp_partition_table_verify(const esp_partition_info_t *p,bool,int *count){
    *count=0;
    while(*count<127 && p[*count].magic==0x50aa)++*count;
    return *count?0:-1;
}
'''

TEST = r'''
#include "BootScratch.hpp"
using native_boot::clear_retired;
int main(){
    flash.fill(255);
    partition_table::RawTable table{};
    table[0]={0x50aa,0,0,{running.address,running.size},{},0};
    table[1]={0x50aa,1,0,{0x11000,4096},{},0};
    table[2].magic=ESP_PARTITION_MAGIC_MD5;
    auto live=[&]{memcpy(flash.data()+XK_TABLE,&table,sizeof(table));};
    live();
    auto clean=flash;
    assert(clear_retired() && erases==0);
    memset(flash.data()+XK_BACKUP,0,8192);
    auto stale=flash;
    uint32_t armed=XK_BOOT_MAGIC;
    memcpy(flash.data()+XK_HANDOFF,&armed,sizeof(armed));
    assert(!clear_retired() && erases==0);
    flash=stale;
    running.subtype=16;assert(!clear_retired());running.subtype=0;
    table[1].pos.size++;live();assert(!clear_retired());table[1].pos.size--;
    table[0].pos.offset++;live();assert(!clear_retired());table[0].pos.offset--;
    table[2].magic=0xffff;live();assert(!clear_retired());
    table[0].magic=0;live();assert(!clear_retired());
    flash=stale;
    fail_at=XK_HANDOFF;assert(!clear_retired() && erases==0);fail_at=0;
    for(unsigned address : {XK_HANDOFF,XK_BACKUP}){
        for(unsigned *fault : {&interrupted,&corrupt}){
            flash=stale;
            *fault=address;
            assert(!clear_retired());
            if(address==XK_HANDOFF)assert(!memcmp(flash.data()+XK_BACKUP,stale.data()+XK_BACKUP,4096));
            *fault=0;
            assert(clear_retired() && flash==clean);
            auto before=erases;
            assert(clear_retired() && erases==before);
        }
    }
}
'''


def build(folder, program):
    (folder / 'esp_private').mkdir()
    for header in ('esp_ota_ops', 'esp_flash_partitions', 'esp_private/esp_flash_internal'):
        (folder / (header + '.h')).write_text('#include "esp_flash.h"\n')
    (folder / 'esp_flash.h').write_text(SDK)
    (folder / 'test.cc').write_text(program)
    binary = folder / 'test'
    subprocess.run(['c++', '-std=c++17', '-Wall', '-Werror', '-I', folder,
                    '-I', ROOT / 'main/app_manager', folder / 'test.cc', '-o', binary], check=True)
    return binary


class BootScratchTest(unittest.TestCase):
    def test_retired_handoff(self):
        with tempfile.TemporaryDirectory() as folder:
            subprocess.run([build(Path(folder), TEST)], check=True)
