// Host adapters only. SDK binary CRC is checked independently before this layer.

#include "manifest_parser.h"
#include <array>
#include <vector>
#include <cstring>
#include <cassert>
using esp_partition_subtype_t=uint8_t;
constexpr uint32_t kSector=4096,kAppAlignment=65536;
[[maybe_unused]] constexpr uint32_t kPartitionTableSize=4096;
[[maybe_unused]] constexpr size_t ESP_PARTITION_TABLE_MAX_LEN=0xc00;
constexpr int ESP_OK=0;
constexpr uint16_t ESP_PARTITION_MAGIC=0x50aa;
constexpr uint8_t ESP_PARTITION_TYPE_APP=0,ESP_PARTITION_TYPE_DATA=1;
constexpr uint8_t ESP_PARTITION_SUBTYPE_APP_FACTORY=0,ESP_PARTITION_SUBTYPE_APP_OTA_0=16;
constexpr uint8_t ESP_PARTITION_SUBTYPE_DATA_NVS=2,ESP_PARTITION_SUBTYPE_DATA_OTA=0,ESP_PARTITION_SUBTYPE_DATA_PHY=1;
constexpr uint8_t ESP_PARTITION_SUBTYPE_DATA_COREDUMP=3;
constexpr uint8_t ESP_PARTITION_SUBTYPE_DATA_SPIFFS=0x82,ESP_PARTITION_SUBTYPE_DATA_LITTLEFS=0x83,ESP_PARTITION_SUBTYPE_DATA_FAT=0x81,ESP_PARTITION_SUBTYPE_ANY=255;
struct Position{uint32_t offset,size;};
struct esp_partition_info_t{uint16_t magic;uint8_t type,subtype;Position pos;uint8_t label[16];uint32_t flags;};
static_assert(sizeof(esp_partition_info_t)==32);
namespace partition_table {
using RawTable = std::array<esp_partition_info_t, kPartitionTableSize / sizeof(esp_partition_info_t)>;
}
struct esp_partition_t{uint8_t type,subtype;uint32_t address,size;char label[17];bool encrypted=false;void* flash_chip=nullptr;};
std::array<esp_partition_t,4> fixed{{{1,2,0x9000,0x6000,"nvs"},{1,0,0xf000,0x2000,"otadata"},
    {1,1,0x11000,0x1000,"phy_init"},{0,0,0x20000,0x160000,"factory"}}};
uint32_t physical_flash=0x400000;
const esp_partition_t* esp_partition_find_first(uint8_t type,uint8_t subtype,const char* label){
    for(const auto& part:fixed)if(part.type==type && part.subtype==subtype && (!label||!std::strcmp(label,part.label)))return &part;
    return nullptr;
}
int esp_flash_get_size(void*,uint32_t* size){*size=physical_flash;return ESP_OK;}
// Geometry tests only: SDK binary CRC/MD5 is independently checked by the
// artifact verifier and actual gen_esp32part.py runs, not emulated here.
int esp_partition_table_verify(const esp_partition_info_t* entries,bool,int* count){
    *count=0;while(*count<96 && entries[*count].magic==ESP_PARTITION_MAGIC)++*count;return ESP_OK;
}
