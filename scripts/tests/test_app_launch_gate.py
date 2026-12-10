"""Verify that a staged update cannot boot an App before its resources finish."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


class AppLaunchGateTest(unittest.TestCase):
    def test_staged_target_and_peer_launch(self):
        source = (ROOT / "main/app_manager/AppManager.cpp").read_text()
        header = (ROOT / "main/app_manager/AppManager.hpp").read_text()
        adapter = r'''
#include <cstdio>
#include <memory>
#include "AppRegistry.hpp"
#include <string>
constexpr unsigned ESP_PARTITION_SUBTYPE_APP_OTA_MIN = 16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX = 32;
constexpr int NVS_READWRITE_PURGE = 1;
using nvs_handle_t = unsigned;
constexpr esp_partition_t target{0, 16, 0x1e0000, 0x230000, "app_xiaozhi"};
constexpr esp_partition_t peer{0, 17, 0x510000, 0x40000, "app_counter"};
struct State {
  const char* pending = nullptr;
  std::string remembered;
  bool valid_header = true, allow_boot = true;
  const esp_partition_t* boot = nullptr;
  std::vector<std::string> events;
} state;

struct AppManager {
  const esp_partition_t* find_app_partition(const char* label) const {
    for (auto part : std::array<const esp_partition_t*, 3>{&target, &peer, &fixed[3]})
      if (!strcmp(label, part->label)) return part;
    return nullptr;
  }
  bool load_pending_layout(PendingLayout* pending, bool* absent) const {
    *absent = !state.pending;
    state.events.emplace_back("pending");
    if (!state.pending) return false;
    std::strcpy(pending->app_label, state.pending);
    return true;
  }
  bool running_from_factory() const { return true; }
  const esp_partition_t* factory_partition() const { return &fixed[3]; }
  bool app_startable(const char* label) const;
  bool switch_to_app(const char* label, const char* remember_id);
};
bool core_update_active() { return false; }
bool app_registry_load(AppRegistry* registry) {
  registry->count=2;
  std::strcpy(registry->apps[0].label,target.label);
  std::strcpy(registry->apps[1].label,peer.label);
  return true;
}
namespace native_boot {
bool launch(const InstalledAppRecord& app) {
  state.boot=!std::strcmp(app.label,target.label)?&target:&peer;
  state.events.emplace_back("restart");
  return true;
}
}
bool image_header_ok(const esp_partition_t*) {
  state.events.emplace_back("header");
  return state.valid_header;
}
int esp_ota_set_boot_partition(const esp_partition_t* part) {
  state.events.emplace_back("boot");
  if (!state.allow_boot) return 1;
  assert(part == &fixed[3]);
  return ESP_OK;
}
int nvs_open(const char* name, int mode, nvs_handle_t* handle) {
  assert(!strcmp(name, "xiaoke_ui") && mode == NVS_READWRITE_PURGE);
  state.events.emplace_back("nvs-open");
  *handle = 1;
  return ESP_OK;
}
int nvs_set_blob(nvs_handle_t handle, const char* key, const void* data, size_t size) {
  assert(handle == 1 && !strcmp(key, "last_app_id"));
  assert(size > 1 && static_cast<const char*>(data)[size - 1] == 0);
  state.remembered.assign(static_cast<const char*>(data), size - 1);
  state.events.emplace_back("nvs-write");
  return ESP_OK;
}
int nvs_commit(nvs_handle_t handle) {
  assert(handle == 1);
  state.events.emplace_back("nvs-commit");
  return ESP_OK;
}
void nvs_close(nvs_handle_t handle) { assert(handle == 1); state.events.emplace_back("nvs-close"); }
void esp_restart() { state.events.emplace_back("restart"); }
'''
        cases = r'''
int main() {
  AppManager manager;
  unsigned cases = 0;
  for (auto part : {&target, &peer}) {
    for (const char* pending : {static_cast<const char*>(nullptr), target.label, peer.label}) {
      for (bool valid : {false, true}) for (bool allow_boot : {false, true}) for (bool remember : {false, true}) {
        state = State{};
        state.pending = pending;
        state.valid_header = valid;
        state.allow_boot = allow_boot;
        const bool pending_target = pending && strcmp(pending, part->label) == 0;
        const char* id = part == &target ? "xiaozhi" : "counter";
        const bool result = manager.switch_to_app(part->label, remember ? id : nullptr);
        assert(result == (valid && !pending && allow_boot));
        assert(state.boot == (result ? part : nullptr));
        assert(state.remembered == (result && remember ? id : ""));
        std::vector<std::string> expected{"header"};
        if (valid) expected.push_back("pending");
        if (valid && !pending_target) expected.push_back("pending");
        if (valid && !pending) expected.push_back("boot");
        if (result && remember) expected.insert(expected.end(), {"nvs-open", "nvs-write", "nvs-commit", "nvs-close"});
        if (result) expected.push_back("restart");
        assert(state.events == expected);
        ++cases;
      }
    }
  }
  for (const char* label : {"missing", "factory"}) {
    state = State{};
    assert(!manager.switch_to_app(label, "xiaozhi") && state.events.empty() && !state.boot);
    ++cases;
  }
  std::printf("%u staged target and peer boot combinations passed\n", cases);
}
'''
        pending = function(header, "struct PendingLayout") + ";\n"
        launch = '\n'.join(function(source, name) for name in (
            "bool AppManager::app_startable(", "bool AppManager::switch_to_app("))
        stubs = (ROOT / "scripts/tests/install_geometry_stubs.hpp").read_text()
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / "test.cc").write_text(stubs + pending + adapter + launch + cases)
            subprocess.run([shutil.which("c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                            "-Wno-unused-const-variable", "-fsanitize=address,undefined",
                            "-I" + str(ROOT / "main/manifest"), "-I" + str(ROOT / "main/app_manager"), str(path / "test.cc"), "-o", str(path / "test")],
                           check=True)
            subprocess.run([str(path / "test")], check=True, timeout=20)
