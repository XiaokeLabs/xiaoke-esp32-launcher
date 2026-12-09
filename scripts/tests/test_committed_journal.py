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
constexpr int ESP_OK = 0, ESP_FAIL = -1, ESP_ERR_NVS_NOT_FOUND = 1, NVS_READWRITE = 2;
std::set<std::string> keys;
int remaining = -1;
bool cut_power = false;
struct Reset {};
int nvs_open(const char* ns, int mode, int* h) {
    assert(!strcmp(ns, "xiaoke_handoff") && mode == NVS_READWRITE);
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
