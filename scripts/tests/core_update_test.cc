#include "CoreUpdate.hpp"
#include "AppRegistry.hpp"
#include "esp_ota_ops.h"
#include "esp_image_format.h"
#include "PartitionTableRead.hpp"
#include "nvs.h"
#include "psa/crypto.h"
#undef psa_crypto_init
extern "C" psa_status_t psa_crypto_init(void);
bool crypto_init_fail=false;
extern "C" psa_status_t core_test_crypto_init(void){return crypto_init_fail?PSA_ERROR_GENERIC_ERROR:psa_crypto_init();}
#include "core_update_cleanup.hpp"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <map>
#include <string>
#include <vector>

using Bytes = std::vector<unsigned char>;
esp_partition_t factory{0x20000,0x180000,0,0,"factory"};
esp_partition_t stage{0x1a0000,0x20000,0,16,"app"};
esp_partition_t other{0x1c0000,0x20000,0,17,"other"};
const esp_partition_t *running=&factory,*boot=&factory;
esp_app_desc_t current{"xiaoke-base","2.0"};
std::map<uint32_t,Bytes> flash;
std::map<std::string,Bytes> persisted,pending;
std::map<int,std::string> handles;
Bytes good,old;
bool commit_fail=false,read_fail=false,boot_fail=false,copy_fail=false,stage_present=true,restarted=false;
bool copy_corrupt=false,final_boot_fail=false;
unsigned copies=0,boot_writes=0;
bool table_fail=false,clear_request_fail=false;
bool table_checksum_present=true;
std::vector<esp_partition_info_t> table;
constexpr uint32_t image_size=0x12340;
bool AppManager::running_from_factory() const{return running==&factory;}
PendingLayout install_layout{};
bool handoff_unreadable=false, scratch_erased=false, scratch_erase_fail=false, stage_erase_fail=false;
bool AppManager::load_pending_layout(PendingLayout* out, bool* absent) const {
    *absent=!handoff_unreadable && !install_layout.address;
    *out=install_layout;
    return !handoff_unreadable && install_layout.address;
}
bool erase_package_cache(const PendingLayout& p) {
    assert(p.address==stage.address && running==&factory);
    scratch_erased=!scratch_erase_fail;
    return scratch_erased;
}
bool erase_installed_partition(const esp_partition_info_t& entry) {
    assert(running==&factory && boot==&factory && entry.pos.offset==stage.address && entry.pos.size==stage.size);
    if (stage_erase_fail) return false;
    auto& bytes=flash.at(stage.address);
    std::fill(bytes.begin(),bytes.end(),0xff);
    return true;
}
bool AppManager::clear_install_request(){
    if (clear_request_fail) return false;
    install_layout={};
    return true;
}
int esp_flash_get_size(void*,uint32_t* size){*size=0x400000;return ESP_OK;}
int esp_flash_read(void*,void* out,uint32_t address,size_t size){
    assert(address==partition_table::kOffset&&size==sizeof(partition_table::RawTable));
    auto* entries=static_cast<esp_partition_info_t*>(out);
    std::copy(table.begin(),table.end(),entries);
    entries[table.size()].magic=table_checksum_present?ESP_PARTITION_MAGIC_MD5:0xFFFF;
    return ESP_OK;
}
int esp_partition_table_verify(const esp_partition_info_t*,bool,int* count){*count=table.size();return ESP_OK;}
bool read_current_table(std::vector<esp_partition_info_t>* output,uint32_t){*output=table;return true;}
bool write_dynamic_table(const std::vector<esp_partition_info_t>& next){
    assert(running==&factory&&boot==&factory);
    assert(!next.empty()&&next[0].pos.offset==factory.address&&next[0].pos.size==factory.size);
    if(table_fail)return false;table=next;return true;
}

int nvs_open(const char* ns,int,nvs_handle_t* h){*h=static_cast<int>(handles.size()+1);handles[*h]=ns;return ESP_OK;}
std::string key(nvs_handle_t h,const char* k){return handles.at(h)+"/"+k;}
int nvs_get_blob(nvs_handle_t h,const char* k,void* out,size_t* size){
    auto found=persisted.find(key(h,k));if(found==persisted.end())return ESP_ERR_NVS_NOT_FOUND;
    if(!out){*size=found->second.size();return ESP_OK;}
    if(*size<found->second.size())return ESP_FAIL;
    *size=found->second.size();std::memcpy(out,found->second.data(),*size);return ESP_OK;
}
int nvs_set_blob(nvs_handle_t h,const char* k,const void* in,size_t size){
    const auto* b=static_cast<const unsigned char*>(in);pending[key(h,k)]=Bytes(b,b+size);return ESP_OK;
}
int nvs_erase_key(nvs_handle_t h,const char* k){pending[key(h,k)]={};return ESP_OK;}
int nvs_commit(nvs_handle_t){
    if(commit_fail){pending.clear();return ESP_FAIL;}
    for(const auto& p:pending){if(p.second.empty())persisted.erase(p.first);else persisted[p.first]=p.second;}pending.clear();return ESP_OK;
}
void nvs_close(nvs_handle_t){}
const esp_partition_t* esp_partition_find_first(int,int subtype,const char* label){
    if(subtype==ESP_PARTITION_SUBTYPE_APP_FACTORY)return &factory;
    if(label&&stage_present&&!std::strcmp(label,stage.label))return &stage;
    if(label&&!std::strcmp(label,other.label))return &other;
    return nullptr;
}
const esp_partition_t* esp_ota_get_running_partition(){return running;}
const esp_app_desc_t* esp_app_get_description(){return &current;}
int esp_ota_set_boot_partition(const esp_partition_t* p){
    ++boot_writes;if(boot_fail||(final_boot_fail&&p==&factory))return ESP_FAIL;boot=p;return ESP_OK;
}
void esp_restart(){restarted=true;}
int esp_partition_read(const esp_partition_t* p,size_t offset,void* out,size_t size){
    if(read_fail||offset+size>flash.at(p->address).size())return ESP_FAIL;
    std::memcpy(out,flash.at(p->address).data()+offset,size);return ESP_OK;
}
int esp_ota_get_partition_description(const esp_partition_t* p,esp_app_desc_t* d){return esp_partition_read(p,0,d,sizeof(*d));}
int esp_image_verify(int,const esp_partition_pos_t* p,esp_image_metadata_t* m){
    const auto& data=flash.at(p->offset);
    if(data.size()<image_size||(!std::equal(good.begin(),good.end(),data.begin())&&!std::equal(old.begin(),old.end(),data.begin())))return ESP_FAIL;
    m->image_len=image_size;return ESP_OK;
}
bool tail_erase_fail=false;
int esp_partition_erase_range(const esp_partition_t* target,size_t at,size_t size){
    assert(target==&factory && running==&stage && boot==&stage && at%4096==0 && at+size==factory.size);
    if(tail_erase_fail)return ESP_FAIL;
    auto& bytes=flash.at(target->address);
    std::fill(bytes.begin()+at,bytes.end(),0xff);
    return ESP_OK;
}
int esp_partition_copy(const esp_partition_t* destination,uint32_t,const esp_partition_t* source,uint32_t,size_t size){
    assert(destination==&factory&&source==&stage&&running==&stage&&boot==&stage);
    assert(size<=destination->size&&size<=source->size&&!(size&15));
    ++copies;auto& output=flash.at(destination->address);std::fill_n(output.begin(),(size+4095)/4096*4096,0xff);
    std::copy_n(flash.at(source->address).begin(),copy_fail?size/2:size,output.begin());
    if(copy_corrupt)output[image_size-1]^=1;
    return copy_fail?ESP_FAIL:ESP_OK;
}
std::string hash(const Bytes& b,size_t size){
    unsigned char out[32];size_t count=0;
    assert(psa_hash_compute(PSA_ALG_SHA_256,b.data(),size,out,sizeof(out),&count)==PSA_SUCCESS&&count==32);
    const char* hex="0123456789abcdef";std::string s;
    for(auto c:out){s+=hex[c>>4];s+=hex[c&15];}return s;
}
ManifestApp manifest(){
    ManifestApp m{};m.is_base=true;m.ota_identity=XIAOKE_OTA_LAUNCHER_CODE;std::strcpy(m.version,"2.0");
    m.app_image_size=image_size;std::strcpy(m.app_sha256,hash(good,image_size).c_str());return m;
}
void reset(){
    persisted.clear();pending.clear();handles.clear();running=boot=&factory;
    commit_fail=read_fail=boot_fail=copy_fail=false;stage_present=true;restarted=false;copies=boot_writes=0;
    copy_corrupt=final_boot_fail=false;
    crypto_init_fail=false;
    install_layout={}; handoff_unreadable=scratch_erased=scratch_erase_fail=stage_erase_fail=false;
    stage.address=0x1a0000;stage.size=0x20000;factory.size=0x180000;
    good.assign(image_size,0xa5);std::memcpy(good.data(),&current,sizeof(current));
    constexpr size_t pos=sizeof(esp_image_header_t)+sizeof(esp_image_segment_header_t)+sizeof(esp_app_desc_t);
    std::memcpy(good.data()+pos,"XKOTA001",8);
    good[pos+8]=XIAOKE_OTA_LAUNCHER_CODE;
    std::strcpy(reinterpret_cast<char*>(good.data()+pos+9),"test-launcher");
    auto previous=current;std::strcpy(previous.version,"1.0");old=good;std::memcpy(old.data(),&previous,sizeof(previous));
    flash.clear();flash[factory.address]=Bytes(factory.size,0xff);flash[stage.address]=Bytes(stage.size,0xff);flash[other.address]=Bytes(other.size,0xff);
    std::copy(old.begin(),old.end(),flash[factory.address].begin());std::copy(good.begin(),good.end(),flash[stage.address].begin());
    table_fail=clear_request_fail=false;table_checksum_present=true;table.clear();
    for(const auto* p:{&factory,&stage,&other}){
        esp_partition_info_t e{};e.type=p->type;e.subtype=p->subtype;e.pos={p->address,p->size};
        std::memcpy(e.label,p->label,16);table.push_back(e);
    }
}
int main(){
    assert(psa_crypto_init()==PSA_SUCCESS);
    reset();
    constexpr size_t identity_offset=sizeof(esp_image_header_t)+sizeof(esp_image_segment_header_t)+sizeof(esp_app_desc_t);
    auto staged=current;
    std::strcpy(staged.project_name,"renamed-launcher");
    std::memcpy(good.data(),&staged,sizeof(staged));
    auto set_identity=[&](const char* code) {
        std::memcpy(good.data()+identity_offset,"XKOTA001",8);
        good[identity_offset+8]=XIAOKE_OTA_LAUNCHER_CODE;
        std::strcpy(reinterpret_cast<char*>(good.data()+identity_offset+9),code);
        std::copy(good.begin(),good.end(),flash[stage.address].begin());
        auto update=manifest();update.ota_identity=XIAOKE_OTA_LAUNCHER_CODE;return update;
    };
    auto other_code=set_identity("another-launcher");
    assert(!core_update_prepare(other_code,&stage)&&!core_update_active());
    auto new_identity=set_identity("test-launcher");
    for (uint8_t version : {0,1,3}) {
        auto rejected=new_identity;rejected.ota_identity=version;
        assert(!core_update_prepare(rejected,&stage)&&!core_update_active());
    }
    assert(core_update_prepare(new_identity,&stage)&&core_update_active());
    assert(core_update_resume(nullptr)==CoreUpdateAction::Restart&&boot==&stage);
    current=staged;running=boot;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Restart&&boot==&factory);
    running=boot;CoreUpdateRecord migrated;
    assert(core_update_resume(&migrated)==CoreUpdateAction::Reclaim&&migrated.version==XIAOKE_OTA_LAUNCHER_CODE);
    std::strcpy(current.project_name,"xiaoke-base");
    reset();assert(core_update_resume(nullptr)==CoreUpdateAction::None);assert(!core_update_active());
    crypto_init_fail=true;assert(core_update_resume(nullptr)==CoreUpdateAction::None);crypto_init_fail=false;
    auto m=manifest();assert(core_update_prepare(m,&stage));assert(core_update_active());
    table_checksum_present=false;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!boot_writes&&!copies&&core_update_active());
    running=&stage;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!boot_writes&&!copies&&core_update_active());
    running=&factory;table_checksum_present=true;
    crypto_init_fail=true;assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!copies);crypto_init_fail=false;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Restart&&boot==&stage&&!copies);
    running=boot;tail_erase_fail=true;flash[factory.address].back()=0x42;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Failed && core_update_active() && boot==&stage);
    tail_erase_fail=false;copy_fail=true;assert(core_update_resume(nullptr)==CoreUpdateAction::Failed);
    assert(boot==&stage&&core_update_active()&&copies==1); // reset during partial factory copy
    copy_fail=false;assert(core_update_resume(nullptr)==CoreUpdateAction::Restart&&boot==&factory&&copies==2);
    assert(std::equal(good.begin(),good.end(),flash[factory.address].begin()));
    assert(flash[factory.address].back()==0xff);
    running=boot;CoreUpdateRecord completed;
    assert(core_update_resume(&completed)==CoreUpdateAction::Reclaim&&completed.address==stage.address);
    AppManager manager;
    const uint8_t instance[16]={1};
    auto game=m;std::strcpy(game.id,"game");std::strcpy(game.version,"1.0");
    assert(app_registry_upsert(game,other.label,other.subtype,other.address,other.size,nullptr,0,instance));
    handoff_unreadable=true;
    assert(!http_finish_core_update(&manager) && !scratch_erased && core_update_active());
    handoff_unreadable=false;
    strcpy(install_layout.app_label,stage.label);
    install_layout.address=stage.address; install_layout.size=stage.size-4096;
    assert(!http_finish_core_update(&manager) && !scratch_erased && table.size()==3);
    install_layout.size=stage.size;
    scratch_erase_fail=true;
    assert(!http_finish_core_update(&manager) && !scratch_erased && table.size()==3);
    scratch_erase_fail=false; stage_erase_fail=true;
    assert(!http_finish_core_update(&manager) && scratch_erased && table.size()==3 && core_update_active());
    stage_erase_fail=false;
    table_fail=true;assert(!http_finish_core_update(&manager)&&table.size()==3&&core_update_active());table_fail=false;
    assert(std::all_of(flash[stage.address].begin(),flash[stage.address].end(),[](auto byte){return byte==0xff;}));
    clear_request_fail=true;assert(!http_finish_core_update(&manager)&&table.size()==2&&core_update_active());
    stage_present=false;assert(core_update_resume(nullptr)==CoreUpdateAction::Reclaim); // reset after table reclamation
    clear_request_fail=false;assert(http_finish_core_update(&manager)&&!core_update_active());
    AppRegistry remaining;assert(app_registry_load(&remaining)&&remaining.count==1&&!std::strcmp(remaining.apps[0].id,"game"));
    assert(table[1].pos.offset==other.address&&table[1].pos.size==other.size&&table[1].subtype==16);
    assert(core_update_resume(nullptr)==CoreUpdateAction::None);
    esp_app_desc_t actual{};assert(esp_ota_get_partition_description(boot,&actual)==ESP_OK&&!std::strcmp(actual.version,"2.0"));
    reset();m=manifest();commit_fail=true;assert(!core_update_prepare(m,&stage)&&!core_update_active()&&!copies);commit_fail=false;
    m.app_sha256[0]=m.app_sha256[0]=='0'?'1':'0';assert(!core_update_prepare(m,&stage)&&!boot_writes);
    m=manifest();m.install_partition_count=1;assert(!core_update_prepare(m,&stage));
    m=manifest();m.is_base=false;assert(!core_update_prepare(m,&stage));
    reset();m=manifest();std::strcpy(m.version,"1.0");assert(!core_update_prepare(m,&stage));
    reset();m=manifest();m.app_image_size=128;std::strcpy(m.app_sha256,hash(good,128).c_str());
    assert(!core_update_prepare(m,&stage)); // valid prefix digest cannot truncate an image
    reset();m=manifest();factory.size=0x100000;stage.address=0x110000;
    assert(!core_update_prepare(m,&stage)&&!copies); // staging overlaps protected factory
    reset();m=manifest();m.app_image_size=factory.size+1;assert(!core_update_prepare(m,&stage));
    reset();m=manifest();read_fail=true;assert(!core_update_prepare(m,&stage));read_fail=false;
    assert(core_update_prepare(m,&stage));running=&stage;boot_fail=true;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!copies);boot_fail=false;
    flash[stage.address][image_size-1]^=1;assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!copies);
    reset();m=manifest();assert(core_update_prepare(m,&stage));running=boot=&stage;copy_corrupt=true;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&boot==&stage&&core_update_active());
    copy_corrupt=false;final_boot_fail=true;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&boot==&stage&&core_update_active());
    final_boot_fail=false;assert(core_update_resume(nullptr)==CoreUpdateAction::Restart&&boot==&factory);
    reset();m=manifest();assert(core_update_prepare(m,&stage));running=&other;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!boot_writes&&!copies);
    reset();persisted["xiaoke_core/update_v1"]=Bytes(4,0);assert(core_update_active());
    assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!copies);
    // A registered App is never adopted as an authorized Core update.
    reset();m=manifest();m.is_base=false;std::strcpy(m.id,"xiaoke-base");std::strcpy(m.name,"Core");
    assert(app_registry_upsert(m,stage.label,stage.subtype,stage.address,stage.size,nullptr,0,instance));
    running=boot=&stage;assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!copies&&!boot_writes);
    reset();m=manifest();assert(core_update_prepare(m,&stage));running=&stage;
    assert(core_update_resume(nullptr)==CoreUpdateAction::Restart);running=boot;
    assert(core_update_resume(&completed)==CoreUpdateAction::Reclaim&&completed.image_size==image_size);
    commit_fail=true;assert(!core_update_clear()&&core_update_active());commit_fail=false;
    assert(http_finish_core_update(&manager));AppRegistry empty;assert(app_registry_load(&empty)&&!empty.count);
    reset();running=&stage;assert(core_update_resume(nullptr)==CoreUpdateAction::Failed&&!copies);
}
