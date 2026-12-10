"""Run the actual journal erasure sequence across every interruption point."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


class CommittedJournalTests(unittest.TestCase):
    def test_restart_after_each_erase_and_storage_error(self):
        source = (ROOT / 'main/app_manager/AppManager.cpp').read_text()
        adapter = r'''
#include <cassert>
#include <cstring>
#include <mutex>
#include <set>
#include <string>

using nvs_handle_t = int;
using esp_err_t = int;
constexpr int ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_NVS_NOT_FOUND = 1, NVS_READWRITE_PURGE = 2;
std::set<std::string> keys;
int remaining = -1;
bool cut_power = false;
struct Reset {};
int nvs_open(const char* ns, int mode, int* h) {
    assert(!strcmp(ns, "xiaoke_handoff") && mode == NVS_READWRITE_PURGE);
    *h = 1;
    return ESP_OK;
}
int nvs_erase_key(int, const char* key) {
    if (remaining == 0) {
        if (cut_power) throw Reset{};
        return ESP_FAIL;
    }
    --remaining;
    return keys.erase(key) ? ESP_OK : ESP_ERR_NVS_NOT_FOUND;
}
int nvs_commit(int) { return ESP_OK; }
int nvs_purge_all(int) { return ESP_OK; }
void nvs_close(int) {}
class AppManager {
    std::mutex install_phase_mutex_;
public:
    bool release_committed_manifest();
    bool clear_install_request(bool);
};
'''
        cases = r'''
int main() {
    for (bool manifest_reclaimed : {false, true}) {
        for (bool reset : {false, true}) {
            for (int step = 0; step <= 3; ++step) {
                AppManager manager;
                keys = {"pending_v3", "install_phase", "layout_v3", "unrelated"};
                remaining = -1;
                if (manifest_reclaimed) {
                    assert(manager.release_committed_manifest());
                    assert(manager.release_committed_manifest());
                    assert(keys.count("layout_v3") && keys.count("install_phase"));
                }
                remaining = step;
                cut_power = reset;
                try {
                    assert(manager.clear_install_request(true) == (step == 3));
                } catch (Reset&) {
                    assert(reset && step < 3);
                }
                assert(keys.count("unrelated"));
                if (keys.size() > 1) assert(keys.count("layout_v3"));
                remaining = -1;
                assert(manager.clear_install_request(true));
                assert(keys == std::set<std::string>{"unrelated"});
            }
        }
    }
}
'''
        methods = '\n'.join(function(source, f'bool AppManager::{name}(')
                            for name in ('release_committed_manifest', 'clear_install_request'))
        with tempfile.TemporaryDirectory() as directory:
            folder = Path(directory)
            (folder / 'test.cpp').write_text(adapter + methods + cases)
            binary = folder / 'test'
            subprocess.run([shutil.which('c++'), '-std=c++17', '-Wall', '-Wextra',
                            '-Werror', str(folder / 'test.cpp'), '-o', str(binary)], check=True)
            subprocess.run([binary], check=True)

    def test_layout_status_and_compact_removal_across_reopen(self):
        source = (ROOT / 'main/app_manager/AppManager.cpp').read_text()
        header = (ROOT / 'main/app_manager/AppManager.hpp').read_text()
        adapter = r'''
#include "AppRegistry.hpp"
#include <cassert>
#include <cstring>
#include <vector>
using nvs_handle_t = int;
using esp_err_t = int;
constexpr int ESP_OK=0, ESP_FAIL=1, ESP_ERR_NVS_NOT_FOUND=2, NVS_READONLY=0, NVS_READWRITE_PURGE=2;
constexpr int ESP_PARTITION_SUBTYPE_APP_OTA_MIN=16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX=32;
std::vector<uint8_t> blob;
int open_error=0, read_error=0;
int nvs_open(const char*,int,int*) { return open_error; }
int nvs_get_blob(int,const char*,void* out,size_t* size) {
    if (read_error) return read_error;
    if (blob.empty()) return ESP_ERR_NVS_NOT_FOUND;
    if (*size < blob.size()) return ESP_FAIL;
    memcpy(out,blob.data(),blob.size());
    *size=blob.size();
    return ESP_OK;
}
namespace nvs_cache {
int write_required(int,const char*,const void* data,size_t size) {
    auto b=static_cast<const uint8_t*>(data);
    blob.assign(b,b+size);
    return ESP_OK;
}
}
void nvs_close(int) {}
int nvs_commit(int) { return ESP_OK; }
struct AppManager {
    bool save_pending_layout(const PendingLayout&);
    bool load_pending_layout(PendingLayout*,bool*) const;
};
'''
        cases = r'''
int main() {
    AppManager manager;
    PendingLayout in{}, out{};
    bool absent=false;
    for (auto* fault : {&open_error,&read_error}) {
        *fault=ESP_ERR_NVS_NOT_FOUND;
        assert(!manager.load_pending_layout(&out,&absent) && absent);
        *fault=ESP_FAIL;
        assert(!manager.load_pending_layout(&out,&absent) && !absent);
        *fault=0;
    }
    strcpy(in.app_id,"application"); strcpy(in.app_label,"app");
    in.address=0x260000; in.size=0x20000; in.subtype=16;
    in.receipt_nonce[0]=19;
    strcpy(in.release_version,"1"); memset(in.artifact_sha256,'a',64);
    for (auto version : {PendingLayout::Staged,PendingLayout::Downloading,PendingLayout::Replacing,PendingLayout::Removing}) {
        in.version=version;
        assert(manager.save_pending_layout(in));
        const auto saved=blob;
        assert(blob.size()==(version==PendingLayout::Removing ? sizeof(RemovalRecord) : sizeof(PendingLayout)));
        assert(sizeof(RemovalRecord)<=112);
        assert(manager.load_pending_layout(&out,&absent) && !absent && out.version==version);
        assert(out.address==in.address && out.size==in.size && !strcmp(in.app_label,out.app_label));
        assert(!strcmp(in.app_id,out.app_id) && out.receipt_nonce[0]==19);
        blob.pop_back();
        assert(!manager.load_pending_layout(&out,&absent) && !absent);
        blob=saved; blob[0]=0xff;
        assert(!manager.load_pending_layout(&out,&absent) && !absent);
    }
}
'''
        program = '#include <cstdint>\n#include "AppRegistry.hpp"\n' + function(header, 'struct PendingLayout') + ';\n'
        program += adapter + function(source, 'struct RemovalRecord') + ';\n' + function(source, 'bool terminated(')
        for name in ('save_pending_layout', 'load_pending_layout'):
            program += '\n' + function(source, f'bool AppManager::{name}(')
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / 'test.cc').write_text(program + cases)
            subprocess.run([shutil.which('c++'), '-std=c++17', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-I'+str(ROOT/'main/app_manager'),
                            '-I'+str(ROOT/'main/manifest'), str(path/'test.cc'), '-o', str(path/'test')], check=True)
            subprocess.run([str(path/'test')], check=True)
