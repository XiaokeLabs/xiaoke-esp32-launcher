"""Run the production one-shot boot hook against sector writes and interrupted resets."""
import subprocess
import tempfile
import unittest
from pathlib import Path

HOOK = Path(__file__).resolve().parents[2] / 'bootloader_components/native_boot'


class NativeBootTest(unittest.TestCase):
    def test_reset_and_interrupted_table_switch(self):
        with tempfile.TemporaryDirectory() as directory:
            p = Path(directory)
            for name in ('bootloader_flash_priv', 'bootloader_utility', 'esp_rom_crc', 'esp_rom_sys', 'esp_flash_partitions'):
                (p / (name + '.h')).write_text('#include "sdk.h"\n')
            (p/'sdk.h').write_text('''#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define ESP_OK 0
#define RESET_REASON_CORE_SW 3
#define RESET_REASON_CPU0_SW 12
#define ESP_PARTITION_MAGIC_MD5 0xebeb
#define PART_TYPE_APP 0
#define PART_SUBTYPE_FACTORY 0
typedef struct { uint16_t magic; uint8_t type,subtype; struct { uint32_t offset,size; } pos; } esp_partition_info_t;
int esp_partition_table_verify(const esp_partition_info_t*,bool,int*);
uint32_t esp_rom_crc32_le(uint32_t,const uint8_t*,uint32_t);
unsigned esp_rom_get_reset_reason(unsigned);
int bootloader_flash_read(size_t,void*,size_t,bool);
int bootloader_flash_write(size_t,void*,size_t,bool);
int bootloader_flash_erase_sector(size_t);
_Noreturn void bootloader_reset(void);
''')
            (p/'test.c').write_text('''
#include "sdk.h"
#include "handoff.h"
#include <assert.h>
#include <setjmp.h>
#include <string.h>
void bootloader_after_init(void);
static uint8_t flash[0x14000], manager[XK_SECTOR], app[XK_SECTOR];
static unsigned reason;
static int cut, writes;
static jmp_buf reset;
unsigned esp_rom_get_reset_reason(unsigned cpu) { (void)cpu;return reason; }
_Noreturn void bootloader_reset(void) { longjmp(reset,1); }
uint32_t esp_rom_crc32_le(uint32_t seed,const uint8_t *p,uint32_t n) {
    while(n--) seed=(seed*16777619u)^*p++; return seed;
}
int bootloader_flash_read(size_t at,void *p,size_t n,bool decrypt) {
    assert(!decrypt && at+n<=sizeof(flash));memcpy(p,flash+at,n);return 0;
}
int bootloader_flash_write(size_t at,void *p,size_t n,bool encrypted) {
    assert(!encrypted && at+n<=sizeof(flash));
    int interrupt=++writes==cut;
    for(size_t i=0;i<(interrupt?n/2:n);++i) flash[at+i]&=((uint8_t*)p)[i];
    if(interrupt) bootloader_reset();return 0;
}
int bootloader_flash_erase_sector(size_t sector) {
    assert(sector==XK_TABLE/XK_SECTOR);memset(flash+sector*XK_SECTOR,255,XK_SECTOR);
    if(++writes==cut) bootloader_reset();return 0;
}
int esp_partition_table_verify(const esp_partition_info_t *p,bool verbose,int *n) {
    (void)verbose;*n=1;return p->magic==0x50aa && p[1].magic==ESP_PARTITION_MAGIC_MD5?0:-1;
}
static void prepare(void) {
    memset(flash,255,sizeof(flash));
    esp_partition_info_t descriptor={.magic=0x50aa,.type=0,.subtype=0,.pos={0x20000,0x100000}};
    memset(manager,255,sizeof(manager));memcpy(manager,&descriptor,sizeof(descriptor));
    ((esp_partition_info_t *)manager)[1].magic=ESP_PARTITION_MAGIC_MD5;
    memcpy(app,manager,sizeof(app));((esp_partition_info_t *)app)->subtype=16;
    memcpy(flash+XK_BACKUP,manager,XK_SECTOR);memcpy(flash+XK_TABLE,app,XK_SECTOR);
    xk_boot_handoff_t state={XK_BOOT_MAGIC,esp_rom_crc32_le(0,manager,XK_SECTOR),esp_rom_crc32_le(0,app,XK_SECTOR),UINT32_MAX};
    memcpy(flash+XK_HANDOFF,&state,sizeof(state));cut=writes=0;
}
int main(void) {
    prepare();reason=RESET_REASON_CORE_SW;bootloader_after_init();
    assert(!memcmp(flash+XK_TABLE,app,XK_SECTOR));
    bootloader_after_init();assert(!memcmp(flash+XK_TABLE,manager,XK_SECTOR));
    for(cut=1;cut<=3;) {
        int fault=cut;prepare();reason=1;cut=fault;
        if(setjmp(reset)==0) bootloader_after_init();
        cut=0;bootloader_after_init();
        assert(!memcmp(flash+XK_TABLE,manager,XK_SECTOR));cut=fault+1;
    }
    prepare();reason=RESET_REASON_CPU0_SW;memset(flash+XK_TABLE,255,40);bootloader_after_init();
    assert(!memcmp(flash+XK_TABLE,manager,XK_SECTOR));
    prepare();reason=1;memcpy(flash+XK_TABLE,manager,XK_SECTOR);memset(flash+XK_BACKUP,0,100);
    bootloader_after_init();assert(!memcmp(flash+XK_TABLE,manager,XK_SECTOR));
}
''')
            subprocess.run(['cc','-std=c11','-I'+str(p),'-I'+str(HOOK),str(HOOK/'hooks.c'),str(p/'test.c'),'-o',str(p/'test')],check=True)
            subprocess.run([str(p/'test')],check=True)
