#pragma once
#include <string>
#include <map>
#include <cstring>
using esp_err_t=int;
using nvs_handle_t=int;
constexpr int ESP_OK=0,ESP_FAIL=-1,ESP_ERR_NO_MEM=-2,ESP_ERR_NVS_NOT_FOUND=0x1102,NVS_READONLY=1,NVS_READWRITE_PURGE=3;
inline std::map<std::string,std::string> db,pending;
inline bool fail_commit=false;
inline int nvs_open(const char*,int,nvs_handle_t*h){*h=1;pending=db;return ESP_OK;}
inline void nvs_close(int){}
inline int nvs_get_str(int,const char*key,char*out,size_t*size){auto it=db.find(key);if(it==db.end())return ESP_ERR_NVS_NOT_FOUND;size_t need=it->second.size()+1;if(!out){*size=need;return ESP_OK;}if(*size<need)return ESP_FAIL;memcpy(out,it->second.c_str(),need);*size=need;return ESP_OK;}
inline int nvs_set_str(int,const char*key,const char*value){pending[key]=value;return ESP_OK;}
inline int nvs_commit(int){if(fail_commit)return ESP_FAIL;db=pending;return ESP_OK;}
