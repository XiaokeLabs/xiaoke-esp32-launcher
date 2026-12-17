"""Exercise production HTTP installer geometry without network or flash I/O."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[2]


def function(source,signature):
    start=source.index(signature);brace=source.index('{',start);depth=1;end=brace+1
    while depth:
        depth+=(source[end]=='{')-(source[end]=='}');end+=1
    return source[start:end]


class InstallGeometryTests(unittest.TestCase):
    def test_real_source_validator_and_protected_destination_are_independent(self):
        source=(ROOT/'main/network/http_client.cpp').read_text()
        production='\n'.join(function(source,signature) for signature in [
            'esp_partition_subtype_t data_subtype(', 'bool valid_table_geometry(',
            'bool recovery_boundaries_match(', 'bool source_table_matches('])
        with tempfile.TemporaryDirectory() as temporary:
            path=Path(temporary)
            stub=(ROOT/'scripts/tests/install_geometry_stubs.hpp').read_text()
            (path/'esp_flash.h').write_text('int esp_flash_read(void*, void*, uint32_t, size_t);\n')
            (path/'esp_flash_partitions.h').write_text('constexpr uint16_t ESP_PARTITION_MAGIC_MD5=0xebeb;\n')
            main=r'''
esp_partition_info_t entry(const char* label,uint8_t type,uint8_t subtype,uint32_t offset,uint32_t size){
    esp_partition_info_t result{};result.magic=ESP_PARTITION_MAGIC;result.type=type;result.subtype=subtype;result.pos={offset,size};
    std::strncpy(reinterpret_cast<char*>(result.label),label,15);return result;
}
std::vector<esp_partition_info_t> base(){
    std::vector<esp_partition_info_t> result;
    for(const auto& part:fixed)result.push_back(entry(part.label,part.type,part.subtype,part.address,part.size));return result;
}
bool check_source(const std::vector<esp_partition_info_t>& entries,const ManifestApp& app){
    partition_table::RawTable raw{};
    std::memcpy(raw.data(), entries.data(), entries.size() * sizeof(raw[0]));
    raw[entries.size()].magic = 0xffff;
    return source_table_matches(raw,app);
}
int main(){
    ManifestApp app{};app.is_base=true;app.app_source_offset=0x120000;app.app_partition_size=0x2e0000;app.install_partition_count=1;
    auto& data=app.install_partitions[0];std::strcpy(data.type,"data");std::strcpy(data.subtype,"spiffs");std::strcpy(data.label,"assets");
    data.source_offset=0x30000;data.partition_size=0xad000;
    auto source=base();source[3].pos.size=0x10000;
    source.push_back(entry("assets",1,0x82,0x30000,0xf0000));source.push_back(entry("app",0,16,0x120000,0x2e0000));
    assert(check_source(source,app)); // source bookkeeping must not equal live factory size
    auto corrupted=source;corrupted[3].flags=1;assert(!check_source(corrupted,app));
    corrupted=source;corrupted[4].pos.offset=0x20000;assert(!check_source(corrupted,app));
    corrupted=source;corrupted[0].pos.size=0x5000;assert(!check_source(corrupted,app));
    auto target=base();target.push_back(entry("app",0,16,0x180000,0x1d3000));target.push_back(entry("assets",1,0x82,0x353000,0xad000));
    assert(valid_table_geometry(target,physical_flash));assert(recovery_boundaries_match(target));
    corrupted=target;corrupted[3].pos.size=0x10000;assert(!recovery_boundaries_match(corrupted));
    corrupted=target;corrupted[4].pos.offset-=4096;assert(!valid_table_geometry(corrupted,physical_flash));
    corrupted=target;corrupted[5].pos.offset-=4096;assert(!valid_table_geometry(corrupted,physical_flash));
    // A legacy source envelope remains accepted on a compact device.
    physical_flash=0x1000000;source=base();source[3].pos.size=0x200000;
    source.push_back(entry("app",0,16,0x220000,0x600000));source.push_back(entry("assets",1,0x82,0x820000,0x7e0000));
    app.app_source_offset=0x220000;app.app_partition_size=0x600000;data.source_offset=0x820000;
    assert(check_source(source,app));
    // Stock XiaoZhi 16M table: OTA payload before the Core boundary, resources after unused OTA_1.
    ManifestApp stock{}; stock.app_source_offset=0x20000; stock.app_partition_size=0x3f0000;
    std::strcpy(stock.source_app_label,"ota_0");
    source={entry("nvs",1,2,0x9000,0x4000),entry("otadata",1,0,0xd000,0x2000),
        entry("phy_init",1,1,0xf000,0x1000),entry("ota_0",0,16,0x20000,0x3f0000),
        entry("ota_1",0,17,0x410000,0x3f0000),entry("assets",1,0x82,0x800000,0x800000)};
    for (auto index : {0,2,5}) {
        auto &p=stock.install_partitions[stock.install_partition_count++];
        const auto &e=source[index];std::strcpy(p.label,reinterpret_cast<const char *>(e.label));
        std::strcpy(p.subtype,index==0?"nvs":index==2?"phy":"spiffs");p.source_offset=e.pos.offset;p.partition_size=e.pos.size;
    }
    assert(check_source(source,stock));
    // A diagnostic reservation is checked like every other row, but never installed.
    source.back().pos.size-=0x10000;
    stock.install_partitions[2].partition_size-=0x10000;
    source.push_back(entry("errors",1,3,0xff0000,0x10000));
    assert(check_source(source,stock));
    auto bad=source;bad.back().flags=1;assert(!check_source(bad,stock));
    bad=source;bad.back().pos.offset-=0x1000;assert(!check_source(bad,stock));
    bad=source;bad.back().pos.size+=0x1000;assert(!check_source(bad,stock));
    bad=source;bad.back()=entry("coredump",1,4,0xff0000,0x10000);assert(!check_source(bad,stock));
    stock.install_partition_count--;assert(!check_source(source,stock));
}
'''
            (path/'test.cc').write_text(stub+'\n#include "PartitionTableRead.hpp"\n'+production+main)
            subprocess.run([shutil.which('c++'),'-std=c++17','-O1','-Wall','-Wextra','-Werror',
                '-fsanitize=address,undefined','-fno-omit-frame-pointer','-I'+str(path),
                '-I'+str(ROOT/'main/manifest'),'-I'+str(ROOT/'main/app_manager'),
                str(path/'test.cc'),'-o',str(path/'test')],check=True)
            subprocess.run([str(path/'test')],check=True)
