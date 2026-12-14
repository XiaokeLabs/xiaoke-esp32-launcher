"""Exercise the installed display records with real flash alignment and interrupted writes."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class LocalDisplayTests(unittest.TestCase):
    def test_install_repair_and_restart(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            shutil.copyfile(ROOT/'scripts/tests/registry_nvs_fixture.hpp', path/'nvs.h')
            (path / 'esp_partition.h').write_text('''#pragma once
#include <cstddef>
#include <cstdint>
using esp_partition_subtype_t=uint8_t;
#include "nvs.h"
constexpr int ESP_PARTITION_SUBTYPE_APP_FACTORY=0, ESP_PARTITION_TYPE_APP=0, ESP_PARTITION_TYPE_DATA=1, ESP_PARTITION_SUBTYPE_ANY=255;
constexpr int ESP_PARTITION_SUBTYPE_APP_OTA_MIN=16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX=32;
struct esp_partition_t { uint32_t address, size; uint8_t type,subtype; };
const esp_partition_t *esp_partition_find_first(int,int,const char*);
int esp_partition_read(const esp_partition_t*,uint32_t,void*,size_t);
int esp_partition_read_raw(const esp_partition_t*,uint32_t,void*,size_t);
int esp_partition_write(const esp_partition_t*,uint32_t,const void*,size_t);
int esp_partition_erase_range(const esp_partition_t*,uint32_t,size_t);
''')
            (path / 'esp_image_format.h').write_text('''#pragma once
#include <cstdint>
struct esp_image_metadata_t {uint32_t image_len;};
struct esp_partition_pos_t {uint32_t address,size;};
constexpr int ESP_IMAGE_VERIFY_SILENT=0;
int esp_image_verify(int,const esp_partition_pos_t*,esp_image_metadata_t*);
''')
            (path / 'esp_rom_crc.h').write_text('''#pragma once
#include <zlib.h>
inline uint32_t esp_rom_crc32_le(uint32_t crc,const uint8_t*p,size_t n){return crc32(crc,p,n);}
''')
            (path / 'test.cc').write_text(r'''
#include "LocalAppDisplay.hpp"
#include "esp_image_format.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

esp_partition_t part{0x220000,0x10000,0,16};
uint32_t image_length = 30000;
unsigned width;
bool fail_verify = false;
std::vector<uint8_t> flash(part.size);
int erased_blocks = 0, fail_erase = -1, corrupt_erase = -1;
int writes = 0, fail_write = -1, fail_read_offset = -1;
unsigned device_card_icon_side() {return width;}
esp_partition_t companion{0x320000,0,ESP_PARTITION_TYPE_DATA,0x40};
std::vector<uint8_t> companion_flash;
const esp_partition_t *esp_partition_find_first(int type,int subtype,const char* label) {
    if (type==ESP_PARTITION_TYPE_DATA)
        return companion.size && subtype==companion.subtype && !strcmp(label,"xkd00220000") ? &companion : nullptr;
    return !strcmp(label,"app5") ? &part : nullptr;
}
std::vector<uint8_t> &storage(const esp_partition_t *p) {
    assert(p==&part || p==&companion);
    return p==&part ? flash : companion_flash;
}
int esp_partition_read(const esp_partition_t* p,uint32_t offset,void*dest,size_t n) {
    auto &data=storage(p);
    if (int(offset) == fail_read_offset) {fail_read_offset = -1; return 1;}
    assert(offset+n<=data.size());memcpy(dest,data.data()+offset,n);return 0;
}
int esp_partition_read_raw(const esp_partition_t* p,uint32_t offset,void*dest,size_t n) {
    return esp_partition_read(p,offset,dest,n);
}
int esp_partition_write(const esp_partition_t* p,uint32_t offset,const void*src,size_t n) {
    auto &data=storage(p);
    assert((p!=&part || offset>=image_length) && offset+n<=data.size() && offset%16==0 && n%16==0);
    if (++writes==fail_write) return 1;
    memcpy(data.data()+offset,src,n); return 0;
}
int esp_partition_erase_range(const esp_partition_t* p,uint32_t offset,size_t n) {
    auto &data=storage(p);
    assert((p!=&part || offset>=image_length) && offset+n<=data.size() && !(offset%4096) && !(n%4096));
    if (++erased_blocks == fail_erase) return 1;
    memset(data.data()+offset,255,n);
    if (erased_blocks == corrupt_erase) data[offset+n-1]=0;
    return 0;
}
int esp_image_verify(int,const esp_partition_pos_t*,esp_image_metadata_t*out) {
    out->image_len=image_length;return fail_verify ? 1 : 0;
}
namespace local_display {
bool icon(const InstalledAppRecord &app, CardIcon &icon) {
    InstalledDisplay display;
    if (!read(app,display) || display.icon.state==CardIcon::Unspecified) return false;
    icon=display.icon;
    return true;
}
bool save_icon(const InstalledAppRecord &app, const CardIcon &icon) {
    InstalledDisplay display;
    display.icon=icon;
    return repair(app,display,0)==WriteResult::Saved;
}
bool summary(const InstalledAppRecord &app,char* text,size_t n,char* publisher,size_t m) {
    InstalledDisplay display;
    if (!read(app,display)||(!display.description[0]&&!display.publisher[0])) return false;
    snprintf(text,n,"%s",display.description);
    if(publisher) snprintf(publisher,m,"%s",display.publisher);
    return true;
}
}
int main() {
#if XIAOKE_CARD_ARTWORK
    for (unsigned side : CardIcon::sizes) {
        width=side;
        std::fill(flash.begin(),flash.end(),255);
        std::fill(flash.begin(),flash.begin()+image_length,123);
        InstalledAppRecord record{};
        record.valid=1;record.install_id[0]=88;record.address=part.address;record.size=part.size;
        strcpy(record.id,"arcade");strcpy(record.label,"app5");strcpy(record.version,"1.0.0");
        ManifestApp app{};
        strcpy(app.id,record.id);strcpy(app.version,record.version);app.app_image_size=image_length;
        assert(local_display::required_space(app,nullptr)==0);
        strcpy(app.description,"推力缓降简介");
        CardIcon icon;
        icon.state=CardIcon::Available;icon.side=width;
        size_t bytes=CardIcon::bytes(width);
        icon.data.reset(new uint8_t[bytes]);
        memset(icon.data.get(),73,bytes);
        const auto space=local_display::required_space(app,&icon);
        assert(space>=2*4096 && space<=4*4096);
        // A manifest can extend beyond the ESP image. Do not touch the last
        // partial program sector, even when the remainder contains data.
        const uint32_t tail = 9*4096;
        app.app_image_size=tail-1;
        std::fill(flash.begin()+image_length,flash.begin()+tail,0xa4);
        std::fill(flash.begin()+tail,flash.end(),0x5a);
        const auto tail_before=flash;
        auto clean = [&](local_display::VerifyTailOwner verify = nullptr) {
            return local_display::reconcile_tail(&part,app,record.install_id,verify);
        };
        assert(!clean([](const esp_partition_t*,const ManifestApp&){return false;}) && flash==tail_before);
        fail_read_offset=tail;
        assert(!clean() && flash==tail_before);
        fail_erase=erased_blocks+2;
        assert(!clean());
        assert(std::all_of(flash.begin()+tail,flash.begin()+tail+4096,[](uint8_t b){return b==255;}));
        corrupt_erase=erased_blocks+1;
        assert(!clean());
        assert(clean() && std::equal(flash.begin(),flash.begin()+tail,tail_before.begin()));
        const int finished=erased_blocks;
        assert(std::all_of(flash.begin()+tail,flash.end(),[](uint8_t b){return b==255;}));
        assert(clean([](const esp_partition_t*,const ManifestApp&){return false;}) && erased_blocks==finished);
        std::fill(flash.begin()+image_length,flash.end(),255);
        // Use the real storage implementation across both kinds of display
        // area and all native sizes. No catalog or secondary NVS is involved.
        for (bool separate : {false,true}) {
            companion.size = separate ? space : 0;
            companion_flash.assign(companion.size,255);
            app.app_image_size = separate ? part.size : image_length;
            const auto *area = separate ? &companion : &part;
            CardIcon cached, omitted, missing;
            missing.state = CardIcon::Missing;
            assert(local_display::stage_icon(area,app,record.install_id,icon));
            const int staged_writes = writes;
            const auto intact = storage(area);
            const uint32_t bank = area->size-space;
            storage(area)[bank+space/2-1]=0;
            fail_read_offset=int(bank+space/2);
            assert(!clean());
            assert(clean() && intact==storage(area));
            const auto erased = erased_blocks;
            assert(clean() && erased==erased_blocks);
            assert(local_display::save(&part,app,record.install_id,&omitted,false));
            assert(local_display::save(&part,app,record.install_id,&missing,false));
            assert(writes == staged_writes);
            // Losing a single flash read must not hide the available staged copy
            // behind a metadata-only record with the same sequence number.
            fail_read_offset = int(area->size - space/2);
            assert(local_display::save(&part,app,record.install_id,&omitted,false));
            assert(fail_read_offset == -1);
            assert(local_display::icon(record,cached) && cached.side == width &&
                   !memcmp(cached.data.get(),icon.data.get(),bytes));
            record.install_id[0]++;
            assert(!local_display::icon(record,cached));
            record.install_id[0]--;
            assert(std::all_of(flash.begin(),flash.begin()+image_length,[](uint8_t v){return v==123;}));
            if (separate) assert(!local_display::stage_icon(&part,app,record.install_id,icon));
            auto &area_bytes = storage(area);
            std::fill(area_bytes.end()-space,area_bytes.end(),255);
            fail_write=writes+2;
            assert(!local_display::stage_icon(area,app,record.install_id,icon));
            assert(std::all_of(area_bytes.end()-space,area_bytes.end(),[](uint8_t v){return v==255;}));
            assert(!local_display::icon(record,cached));
            fail_write=-1;
            assert(local_display::save(&part,app,record.install_id,&icon,false));
            assert(local_display::icon(record,cached) && !memcmp(cached.data.get(),icon.data.get(),bytes));
            std::fill(area_bytes.end()-space,area_bytes.end(),255);
        }
        app.app_image_size = image_length;
        companion.size = 0;
        // A failed write can leave a Missing record in Flash and verified pixels in NVS.
        // Exercise both stores through the production registry, including cleanup on retry.
        CardIcon missing;
        missing.state = CardIcon::Missing;
        write_budget = 8192;
        // The same verified image fills its slot. LAN provides its exact length,
        // while catalog backfill relies on the verified length from Flash.
        const auto original_length = image_length;
        image_length = part.size;
        const auto unchanged = flash;
        const auto before = writes;
        assert(!app_registry_save_display(record,app.description,"author",&icon,image_length-1));
        assert(!app_registry_save_display(record,app.description,"author",&icon,image_length+1));
        fail_verify = true;
        for (const auto length : {image_length, 0u})
            assert(!app_registry_save_display(record,app.description,"author",&icon,length));
        fail_verify = false;
        record.address += 0x10000;
        assert(!app_registry_save_display(record,app.description,"author",&icon,image_length));
        record.address = part.address;
        cache_available = 200;
        assert(!app_registry_save_display(record,app.description,"author",&icon,image_length));
        cache_available = 630;
        assert(durable.empty());
        Bytes web_blob;
        for (const auto length : {image_length, 0u}) {
            assert(app_registry_save_display(record,app.description,"author",&icon,length));
            const auto &blob = durable.at("icon/app5");
            if (web_blob.empty()) web_blob = blob;
            assert(web_blob == blob && writes == before && flash == unchanged);
            InstalledDisplay restart;
            app_registry_display(record,restart,true);
            assert(restart.icon.data && !memcmp(restart.icon.data.get(),icon.data.get(),bytes));
            assert(durable.count("icon/app5"));
            assert(!app_registry_save_display(record,"invalid","author",&icon,image_length-1));
            assert(durable.at("icon/app5") == web_blob);
            assert(app_registry_forget_display(record.label));
        }
        auto other = record;
        ++other.install_id[0];
        assert(app_registry_save_display(other,app.description,"author",&icon,image_length));
        const auto other_install = durable.at("icon/app5");
        assert(app_registry_forget_display(other.label));
        image_length = original_length;
        assert(local_display::save(&part,app,record.install_id,&missing,false));
        fail_write = writes+1;
        assert(app_registry_save_display(record,app.description,"author",&icon));
        assert(durable.count("icon/app5"));
        InstalledDisplay restored;
        app_registry_display(record,restored,true);
        assert(durable.count("icon/app5")); // NVS still supplies pixels and publisher.
        assert(restored.icon.state==CardIcon::Available && !memcmp(restored.icon.data.get(),icon.data.get(),bytes));
        assert(!strcmp(restored.publisher,"author") && !strcmp(restored.description,app.description));
        ++record.install_id[0];
        app_registry_display(record,restored);
        assert(!restored.description[0] && !restored.icon.data);
        --record.install_id[0];
        open_error = 7;
        assert(!app_registry_save_display(record,"new",nullptr,&missing));
        open_error = 0;
        fail_write = -1;
        erase_error = 7;
        assert(!app_registry_save_display(record,app.description,"author",&missing));
        assert(durable.count("icon/app5"));
        erase_error = 0;
        // An offline boot retries a failed cleanup without fetching or rewriting
        // artwork. Never erase on a transient read failure or a reused label.
        const auto repaired_writes = writes;
        const auto backup = durable.at("icon/app5");
        app_registry_display(record,restored);
        assert(durable.count("icon/app5"));
        fail_read_offset = int(part.size-space/2);
        app_registry_display(record,restored,true);
        assert(fail_read_offset == -1 && durable.count("icon/app5") && restored.icon.data);
        durable["icon/app5"] = other_install;
        app_registry_display(record,restored,true);
        assert(durable.count("icon/app5"));
        durable["icon/app5"] = backup;
        open_error = 7;
        app_registry_display(record,restored,true);
        assert(durable.count("icon/app5"));
        open_error = 0;
        for (auto *fault : {&erase_error,&purge_error,&fail_commit}) {
            *fault = fault == &fail_commit ? commits+1 : 7;
            app_registry_display(record,restored,true);
            assert(durable.count("icon/app5") && restored.icon.data);
            *fault = 0;
        }
        durable["icon/other"] = {42};
        app_registry_display(record,restored,true);
        assert(!durable.count("icon/app5") && durable.count("icon/other"));
        durable.erase("icon/other");
        const auto cleaned = erases;
        app_registry_display(record,restored,true);
        assert(erases == cleaned && writes == repaired_writes && durable.empty());
        assert(app_registry_save_display(record,app.description,"author",&missing));
        assert(durable.empty());
        app_registry_display(record,restored);
        assert(restored.icon.state==CardIcon::Available && !memcmp(restored.icon.data.get(),icon.data.get(),bytes));
        assert(!app_registry_save_display(record,app.description,"author",&icon,image_length-1));
        // Even when Flash has pixels, a fallback may be the only source of text.
        std::fill(flash.end()-space,flash.end(),255);
        assert(local_display::save(&part,app,record.install_id,&icon,false));
        fail_write = writes+1;
        assert(app_registry_save_display(record,app.description,"author",&icon,image_length));
        fail_write = -1;
        app_registry_display(record,restored,true);
        assert(durable.count("icon/app5") && !strcmp(restored.publisher,"author"));
        assert(app_registry_save_display(record,app.description,"author",&icon));
        assert(durable.empty());
        // Non-erased alignment padding is never available for repair.
        std::fill(flash.end()-space,flash.end(),0x5a);
        const auto legacy=flash;
        assert(!local_display::save(&part,app,record.install_id,&icon,true) && flash==legacy);
        assert(local_display::save(&part,app,record.install_id,&icon,false));
        assert(std::equal(legacy.begin(),legacy.end()-space,flash.begin()));
        std::fill(flash.end()-space,flash.end(),255);
        assert(!local_display::icon(record,icon));
        fail_write=writes+2;
        assert(!local_display::save(&part,app,record.install_id,&icon,true));
        fail_write=-1;
        assert(local_display::save(&part,app,record.install_id,&icon,true));
        CardIcon stored;
        char text[128];
        assert(local_display::icon(record,stored) && stored.side==width && !memcmp(stored.data.get(),icon.data.get(),bytes));
        assert(local_display::summary(record,text,sizeof(text),nullptr,0) && !strcmp(text,app.description));
        int saved=writes;
        assert(local_display::save(&part,app,record.install_id,&icon,true) && writes==saved);
        strcpy(app.description,"更新后的简介");
        icon.data[0]++;
        fail_write=writes+2;
        assert(!local_display::save(&part,app,record.install_id,&icon,true));
        assert(local_display::summary(record,text,sizeof(text),nullptr,0) && !strcmp(text,"推力缓降简介"));
        fail_write=-1;
        assert(local_display::save(&part,app,record.install_id,&icon,true));
        assert(local_display::summary(record,text,sizeof(text),nullptr,0) && !strcmp(text,app.description));
        record.install_id[0]++;
        assert(!local_display::summary(record,text,sizeof(text),nullptr,0));
        assert(!local_display::save(&part,app,record.install_id,&icon,true));
        assert(!memcmp(flash.data(),std::vector<uint8_t>(image_length,123).data(),image_length));
        app.app_image_size=image_length-1;
        assert(!local_display::save(&part,app,record.install_id,&icon,false));
        part.subtype=0;
        assert(!local_display::save(&part,app,record.install_id,&icon,false));
        part.subtype=16;

        // Never reclaim a different installation, even if its record validates.
        auto &version = record.version;
        strcpy(version,"2.0.0");
        std::fill(flash.end()-space/2,flash.end(),0x61);
        const auto old_slot=flash;
        const size_t first=flash.size()-space;
        assert(!local_display::icon(record,stored));
        auto preserved=[&] {
            const auto snapshot=flash;
            assert(!local_display::save_icon(record,icon) && flash==snapshot);
        };
        strcpy(record.id,"other"); preserved(); strcpy(record.id,app.id);
        flash[first+336]^=1; preserved(); flash=old_slot;
        flash[first+space/2-1]=0x41; preserved(); flash=old_slot;
        preserved();
        assert(flash==old_slot);
        icon.data[0]=37;
        strcpy(app.version,version);

        // The original executable fills its slot. Both generations live in the owned data range.
        const auto existing_flash=flash;
        companion.size=space;
        companion_flash.assign(space,255);
        app.app_image_size=part.size;
        assert(local_display::save(&part,app,record.install_id,&icon,false));
        assert(local_display::icon(record,stored) && !memcmp(stored.data.get(),icon.data.get(),bytes));
        strcpy(app.description,"companion update");
        fail_write=writes+2;
        assert(!local_display::save(&part,app,record.install_id,&icon,true));
        assert(local_display::summary(record,text,sizeof(text),nullptr,0) && strcmp(text,app.description));
        fail_write=-1;
        assert(local_display::save(&part,app,record.install_id,&icon,true));
        assert(local_display::summary(record,text,sizeof(text),nullptr,0) && !strcmp(text,app.description));
        assert(flash==existing_flash);
        std::fill(companion_flash.begin(), companion_flash.end(), 255);
        assert(local_display::save(&part,app,record.install_id,&icon,false));
        assert(local_display::icon(record,stored) && !memcmp(stored.data.get(),icon.data.get(),bytes));
        assert(local_display::summary(record,text,sizeof(text),nullptr,0) && !strcmp(text,app.description));
        icon.data[0]++;
        assert(local_display::save_icon(record,icon));
        assert(local_display::icon(record,stored) && !memcmp(stored.data.get(),icon.data.get(),bytes));
        assert(flash==existing_flash);
        companion.size=0;
    }
#else
    InstalledAppRecord record{};
    record.valid=1; record.address=part.address; record.size=part.size; record.install_id[0]=88;
    strcpy(record.id,"arcade"); strcpy(record.version,"1.0.0"); strcpy(record.label,"app5");
    ManifestApp app{};
    strcpy(app.id,record.id); strcpy(app.version,record.version);
    strcpy(app.publisher,"街机作者");
    const auto space=local_display::required_space(app,nullptr);
    assert(space==2*4096);
    for (bool separate : {false,true}) {
        companion.size=separate ? space : 0;
        companion_flash.assign(companion.size,255);
        app.app_image_size=image_length=separate ? part.size : 30000;
        std::fill(flash.begin(),flash.end(),255);
        std::fill_n(flash.begin(),image_length,123);
        strcpy(app.description,"推力缓降简介");
        assert(local_display::save(&part,app,record.install_id,nullptr,false));
        char description[128]{}, publisher[64]{};
        const auto read=[&] { return local_display::summary(record,description,sizeof(description),publisher,sizeof(publisher)); };
        assert(read() && !strcmp(description,app.description) && !strcmp(publisher,app.publisher));
        strcpy(app.description,"更新后的简介");
        fail_write=writes+1;
        assert(!local_display::save(&part,app,record.install_id,nullptr,true));
        assert(read() && !strcmp(description,"推力缓降简介"));
        fail_write=-1;
        assert(local_display::save(&part,app,record.install_id,nullptr,true));
        assert(read() && !strcmp(description,app.description));
        record.install_id[0]++;
        assert(!read());
        assert(std::all_of(flash.begin(),flash.begin()+image_length,[](uint8_t value){ return value==123; }));
    }
#endif
}
''')
            for artwork in (0, 1):
                with self.subTest(artwork=artwork):
                    subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror',
                                    '-fsanitize=address,undefined', f'-DXIAOKE_CARD_ARTWORK={artwork}', '-I'+tmp,
                                    '-I'+str(ROOT/'main/app_manager'), '-I'+str(ROOT/'main/manifest'),
                                    str(ROOT/'main/app_manager/LocalAppDisplay.cpp'),
                                    str(ROOT/'main/app_manager/AppRegistry.cpp'), str(path/'test.cc'),
                                    '-lz', '-o', str(path/'test')], check=True)
                    subprocess.run([str(path/'test')], check=True)
