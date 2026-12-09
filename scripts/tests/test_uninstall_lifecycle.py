"""Drive production removal and cancellation through protected ranges and I/O faults."""

from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from test_install_geometry import function

ROOT = Path(__file__).resolve().parents[2]


class UninstallLifecycleTest(unittest.TestCase):
    def test_uninstall_orders_resources_and_failures(self):
        source = (ROOT / "main/network/http_client.cpp").read_text()
        manager = (ROOT / "main/app_manager/AppManager.hpp").read_text()
        pending_layout = function(manager, "struct PendingLayout") + ";\n"
        production = "\n".join(function(source, name) for name in (
            "bool same_label(", "bool dynamic_app(", "bool normalize_ota_subtypes(",
            "uint32_t layout_crc(", "bool planned_layout_pending(", "bool remove_previous_layout(",
            "static bool install_matches_registry(", "static bool complete_app_install(",
            "bool http_uninstall_artifact(", "bool http_cancel_install(",
        ))
        production = '#include "app_manager/AppDisplayPartition.hpp"\n' + production
        adapter = r'''
#include "app_manager/AppRegistry.hpp"
#include "app_manager/InstallTask.hpp"
#include "network/http_client.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <zlib.h>
constexpr uint8_t ESP_PARTITION_SUBTYPE_APP_OTA_MIN = 16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX = 32;
enum class Fault { None, RunningApp, CoreUpdate, RegistryRead, Pending, TableRead, BadLabel, BadSize,
                   BadResource, BootSelection, EraseApp, TableWrite, RegistryRemove, RequestClear, PhaseWrite,
                   ReceiptWrite };
struct State {
  Fault fault = Fault::None;
  AppRegistry registry;
  PendingLayout pending;
  bool queued = false;
  std::vector<esp_partition_info_t> current, replacement;
  std::vector<std::string> events;
  std::vector<std::pair<uint32_t, uint32_t>> erased;
};
State state;
const char* install_error = nullptr;
constexpr bool local_install_read = false;

class AppManager {
public:
  bool running_from_factory() const { return state.fault != Fault::RunningApp; }
  bool set_install_phase(InstallPhase phase) {
    assert(phase == InstallPhase::Cancelling);
    return state.fault != Fault::PhaseWrite;
  }
  bool load_pending_layout(PendingLayout* output) const {
    *output = state.pending;
    return state.fault == Fault::Pending || state.pending.app_id[0];
  }
  bool clear_install_request(bool = false) {
    state.events.push_back("clear");
    if (state.fault == Fault::RequestClear) return false;
    state.pending = {};
    state.queued = false;
    return true;
  }
};
uint32_t esp_crc32_le(uint32_t seed, const uint8_t* data, size_t size) { return crc32(seed, data, size); }
bool core_update_active() { return state.fault == Fault::CoreUpdate; }
bool app_registry_load(AppRegistry* output) {
  *output = state.registry;
  return state.fault != Fault::RegistryRead;
}
const InstalledAppRecord* app_registry_find(const AppRegistry& input, const char* id) {
  for (uint32_t i = 0; i < input.count; ++i)
    if (!std::strcmp(input.apps[i].id, id)) return &input.apps[i];
  return nullptr;
}
bool read_current_table(std::vector<esp_partition_info_t>* entries, uint32_t flash) {
  assert(flash == physical_flash);
  *entries = state.current;
  return state.fault != Fault::TableRead;
}
int esp_ota_set_boot_partition(const esp_partition_t* partition) {
  assert(partition == &fixed[3]);
  state.events.push_back("factory");
  return state.fault == Fault::BootSelection ? 1 : ESP_OK;
}
int esp_flash_erase_region(void*, uint32_t address, uint32_t size) {
  assert(address >= fixed[3].address + fixed[3].size);
  state.events.push_back("erase");
  if (state.fault == Fault::EraseApp) return 1;
  state.erased.emplace_back(address, size);
  return ESP_OK;
}
void vTaskDelay(unsigned ticks) {
  assert(ticks == 1);
  state.events.push_back("yield");
}
bool write_dynamic_table(const std::vector<esp_partition_info_t>& replacement) {
  state.events.push_back("table");
  if (state.fault == Fault::TableWrite) return false;
  state.replacement = replacement;
  return true;
}
bool app_registry_remove(const char* id) {
  assert(std::strcmp(id, "selected") == 0);
  state.events.push_back("registry");
  if (state.fault == Fault::RegistryRemove) return false;
  for (uint32_t i = 0; i < state.registry.count; ++i) {
    if (!std::strcmp(state.registry.apps[i].id, id)) {
      state.registry.apps[i] = state.registry.apps[state.registry.count - 1];
      --state.registry.count;
      return true;
    }
  }
  return true;
}
void esp_restart() { state.events.push_back("restart"); }
void app_registry_forget_display(const char*) {}
bool market_stage_install_receipt(const PendingLayout&, AppManager*) {
  state.events.push_back("receipt");
  return state.fault != Fault::ReceiptWrite;
}
void market_retry_install_receipt() { state.events.push_back("send"); }
'''
        cases = r'''
static esp_partition_info_t entry(const char* label, uint8_t type, uint8_t subtype,
                                  uint32_t offset, uint32_t size) {
  esp_partition_info_t result{};
  result.magic = ESP_PARTITION_MAGIC;
  result.type = type;
  result.subtype = subtype;
  result.pos = {offset, size};
  std::strncpy(reinterpret_cast<char*>(result.label), label, sizeof(result.label) - 1);
  return result;
}
static void prepare(bool selected_first, unsigned resources, Fault fault) {
  state = State{};
  state.fault = fault;
  physical_flash = 16u << 20;
  fixed[3].size = 0x1c0000;
  for (const auto& item : fixed)
    state.current.push_back(entry(item.label, item.type, item.subtype, item.address, item.size));
  state.registry.count = 2;
  for (unsigned index = 0; index < 2; ++index) {
    const bool selected = (index == 0) == selected_first;
    auto& app = state.registry.apps[index];
    app.valid = 1;
    app.subtype = static_cast<uint8_t>(16 + index);
    app.address = 0x1e0000 + index * 0x50000;
    app.size = 0x30000;
    std::strcpy(app.id, selected ? "selected" : "peer");
    std::strcpy(app.label, selected ? "app_test" : "app_peer");
    state.current.push_back(entry(app.label, 0, app.subtype, app.address, app.size));
    if (selected) {
      app.data_count = static_cast<uint8_t>(resources);
      for (unsigned n = 0; n < resources; ++n) {
        std::snprintf(app.data_labels[n], sizeof(app.data_labels[n]), "test_data_%u", n);
        state.current.push_back(entry(app.data_labels[n], 1, 0x82, app.address + app.size + n * 0x1000, 0x1000));
      }
      if (fault == Fault::BadLabel) std::strcpy(app.label, "missing");
      if (fault == Fault::BadSize) app.size += 0x1000;
      if (fault == Fault::BadResource) {
        app.data_count = 1;
        std::strcpy(app.data_labels[0], "nvs");
      }
    }
  }
}
static bool same_record(const InstalledAppRecord* actual, const InstalledAppRecord& saved) {
  return actual && actual->valid == saved.valid && actual->subtype == saved.subtype &&
         actual->reserved == saved.reserved && actual->address == saved.address && actual->size == saved.size &&
         !std::strcmp(actual->id, saved.id) && !std::strcmp(actual->version, saved.version) &&
         !std::strcmp(actual->name, saved.name) && !std::strcmp(actual->label, saved.label) &&
         actual->data_count == saved.data_count &&
         !std::memcmp(actual->data_labels, saved.data_labels, sizeof(saved.data_labels));
}
static void uninstall(bool selected_first, unsigned resources, Fault fault) {
  prepare(selected_first, resources, fault);
  const auto saved_table = state.current;
  AppManager manager;
  const bool result = http_uninstall_artifact("selected", &manager);
  assert(result == (fault == Fault::None));
  std::vector<std::string> expected;
  const uint32_t base = selected_first ? 0x1e0000 : 0x230000;
  std::vector<std::pair<uint32_t, uint32_t>> expected_erases{
      {base, 0x10000}, {base + 0x10000, 0x10000}, {base + 0x20000, 0x10000}};
  for (unsigned i = 0; i < resources; ++i)
    expected_erases.emplace_back(base + 0x30000 + i * 0x1000, 0x1000);
  if (fault == Fault::None || fault >= Fault::BootSelection) expected.push_back("factory");
  if (fault == Fault::EraseApp) expected.push_back("erase");
  if (fault == Fault::None || fault >= Fault::TableWrite) {
    for (size_t i = 0; i < expected_erases.size(); ++i) {
      expected.push_back("erase");
      expected.push_back("yield");
    }
    expected.push_back("table");
    assert(state.erased == expected_erases);
  } else {
    assert(state.erased.empty());
  }
  if (fault == Fault::None || fault == Fault::RegistryRemove) {
    expected.push_back("registry");
    assert(state.replacement.size() == fixed.size() + 1);
    assert(std::memcmp(state.replacement.data(), saved_table.data(), fixed.size() * sizeof(saved_table[0])) == 0);
    assert(same_label(state.replacement.back(), "app_peer") && state.replacement.back().subtype == 16);
  } else {
    assert(state.replacement.empty());
  }
  if (result) expected.push_back("restart");
  assert(state.events == expected);
  assert(state.registry.count == (result ? 1u : 2u));
  assert(app_registry_find(state.registry, "peer"));

  if (fault == Fault::EraseApp || fault == Fault::TableWrite || fault == Fault::RegistryRemove) {
    const auto peer = *app_registry_find(state.registry, "peer");
    if (!state.replacement.empty()) state.current = state.replacement;
    state.events.clear();
    state.erased.clear();
    state.fault = Fault::None;
    assert(http_uninstall_artifact("selected", &manager));
    assert(state.registry.count == 1 && !app_registry_find(state.registry, "selected"));
    assert(same_record(app_registry_find(state.registry, "peer"), peer));
    if (fault == Fault::RegistryRemove) {
      const std::vector<std::string> retry_events{"factory", "registry", "restart"};
      assert(state.events == retry_events && state.erased.empty());
    } else {
      assert(state.erased == expected_erases);
    }
    assert(state.replacement.size() == fixed.size() + 1 && same_label(state.replacement.back(), "app_peer"));
  }
}
static void cancel_before_staging(bool selected_first, unsigned resources, Fault fault) {
  prepare(selected_first, resources, fault);
  state.queued = true;
  AppManager manager;
  const auto selected = *app_registry_find(state.registry, "selected");
  const auto peer = *app_registry_find(state.registry, "peer");
  bool completed = true;
  const bool result = http_cancel_install(&manager, &completed);
  assert(!completed);
  assert(result == (fault == Fault::None));
  const std::vector<std::string> expected = fault == Fault::None || fault == Fault::RequestClear
      ? std::vector<std::string>{"clear"} : std::vector<std::string>{};
  assert(state.events == expected && state.queued == !result && state.replacement.empty() && state.erased.empty());
  assert(same_record(app_registry_find(state.registry, "selected"), selected));
  assert(same_record(app_registry_find(state.registry, "peer"), peer));
}
static void reject_orphaned_resource(bool selected_first, unsigned resources) {
  prepare(selected_first, resources, Fault::None);
  state.current.erase(std::remove_if(state.current.begin(), state.current.end(),
      [](const auto& entry) { return same_label(entry, "app_test"); }), state.current.end());
  AppManager manager;
  assert(!http_uninstall_artifact("selected", &manager));
  assert(state.events.empty() && state.erased.empty() && state.registry.count == 2);
}
static void cancel_after_staging(bool selected_first, unsigned resources, bool upgrade, Fault fault) {
  prepare(selected_first, resources, Fault::None);
  state.fault = fault;
  state.queued = true;
  const auto selected = *app_registry_find(state.registry, "selected");
  const auto peer = *app_registry_find(state.registry, "peer");
  auto& pending = state.pending;
  std::strcpy(pending.app_id, selected.id);
  std::strcpy(pending.app_label, selected.label);
  std::strcpy(pending.release_version, "2.0.0");
  pending.address = selected.address;
  pending.size = selected.size;
  pending.subtype = selected.subtype;
  pending.data_count = selected.data_count;
  for (unsigned i = 0; i < resources; ++i) std::strcpy(pending.data_labels[i], selected.data_labels[i]);
  if (!upgrade) {
    state.registry.apps[0] = peer;
    state.registry.count = 1;
  }
  if (fault == Fault::BadSize) pending.size += 0x1000;
  if (fault == Fault::BadResource) {
    pending.data_count = 1;
    std::strcpy(pending.data_labels[0], "nvs");
  }
  const auto saved_table = state.current;
  const auto verify_replacement = [&] {
    assert(state.replacement.size() == fixed.size() + 1);
    assert(std::memcmp(state.replacement.data(), saved_table.data(), fixed.size() * sizeof(saved_table[0])) == 0);
    const auto& part = state.replacement.back();
    assert(same_label(part, "app_peer") && part.subtype == 16 && part.pos.offset == peer.address && part.pos.size == peer.size);
  };
  AppManager manager;
  bool completed = true;
  const bool result = http_cancel_install(&manager, &completed);
  assert(!completed);
  assert(result == (fault == Fault::None || (!upgrade && fault == Fault::RegistryRemove)));
  std::vector<std::string> sequence{"factory", "table"};
  if (upgrade) sequence.push_back("registry");
  sequence.insert(sequence.end(), {"clear", "restart"});
  size_t expected = 0;
  switch (fault) {
    case Fault::None: expected = sequence.size(); break;
    case Fault::BootSelection: expected = 1; break;
    case Fault::TableWrite: expected = 2; break;
    case Fault::RegistryRemove: expected = upgrade ? 3 : sequence.size(); break;
    case Fault::RequestClear: expected = sequence.size() - 1; break;
    default: break;
  }
  assert(state.events == std::vector<std::string>(sequence.begin(), sequence.begin() + expected));
  assert(state.erased.empty() && state.queued == !result);
  if (expected >= 3) verify_replacement();
  else assert(state.replacement.empty());
  assert(same_record(app_registry_find(state.registry, "peer"), peer));
  assert(bool(app_registry_find(state.registry, "selected")) == (upgrade && expected < 4));

  if (fault == Fault::TableWrite || (upgrade && fault == Fault::RegistryRemove) || fault == Fault::RequestClear) {
    if (!state.replacement.empty()) state.current = state.replacement;
    state.events.clear();
    state.fault = Fault::None;
    if (upgrade && fault == Fault::RequestClear) sequence.erase(sequence.begin() + 2);
    assert(http_cancel_install(&manager, nullptr) && state.events == sequence && !state.queued && state.erased.empty());
    verify_replacement();
    assert(same_record(app_registry_find(state.registry, "peer"), peer));
    assert(!app_registry_find(state.registry, "selected"));
  }
}
static void cancel_committed_install(Fault fault) {
  prepare(true, 2, fault);
  std::strcpy(state.registry.apps[0].version, "2.0.0");
  state.registry.apps[0].install_id[0] = 7;
  const auto selected = *app_registry_find(state.registry, "selected");
  std::strcpy(state.pending.app_id, selected.id);
  std::strcpy(state.pending.app_label, selected.label);
  std::strcpy(state.pending.release_version, selected.version);
  state.pending.address = selected.address;
  state.pending.receipt_nonce[0] = 7;
  state.pending.install_user = 1;
  state.pending.install_device = 2;
  state.queued = true;
  AppManager manager;
  bool completed = false;
  if (fault == Fault::ReceiptWrite || fault == Fault::RequestClear) {
    assert(!http_cancel_install(&manager, &completed) && !completed && state.queued);
    std::vector<std::string> expected{"factory", "receipt"};
    if (fault == Fault::RequestClear) expected.push_back("clear");
    assert(state.events == expected);
    state.events.clear();
    state.fault = Fault::None;
  }
  assert(http_cancel_install(&manager, &completed) && completed);
  const std::vector<std::string> expected{"factory", "receipt", "clear"};
  assert(state.events == expected);
  assert(state.replacement.empty() && state.erased.empty() && !state.queued);
  assert(same_record(app_registry_find(state.registry, "selected"), selected));
}
int main() {
  for (auto fault : {Fault::None, Fault::ReceiptWrite, Fault::RequestClear, Fault::PhaseWrite})
    cancel_committed_install(fault);
  for (bool selected_first : {false, true})
    for (unsigned resources : {0u, 1u, 2u}) {
      for (int fault = 0; fault <= static_cast<int>(Fault::RegistryRemove); ++fault)
        uninstall(selected_first, resources, static_cast<Fault>(fault));
      if (resources) reject_orphaned_resource(selected_first, resources);
      for (auto fault : {Fault::None, Fault::RunningApp, Fault::CoreUpdate, Fault::RequestClear})
        cancel_before_staging(selected_first, resources, fault);
      for (bool upgrade : {false, true})
        for (auto fault : {Fault::None, Fault::RunningApp, Fault::CoreUpdate, Fault::TableRead, Fault::BadSize,
                           Fault::BadResource, Fault::BootSelection, Fault::TableWrite, Fault::RegistryRemove,
                           Fault::RequestClear, Fault::PhaseWrite})
          cancel_after_staging(selected_first, resources, upgrade, fault);
    }
  std::puts("78 uninstall order, resource ownership and I/O failure combinations passed");
  std::puts("18 uninstall retries after erase, table write or registry failure passed");
  std::puts("4 incomplete resource layouts rejected without changing flash or registry");
  std::puts("132 staged cancellation combinations, retries and committed preservation passed");
  std::puts("Committed cancellation preserves receipts across persistence and request-clear failures");
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            stub = (ROOT / "scripts/tests/install_geometry_stubs.hpp").read_text()
            (path / "test.cc").write_text(stub + pending_layout + adapter + production + cases)
            subprocess.run([shutil.which("c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                            "-Wno-unused-const-variable",
                            "-fsanitize=address,undefined", "-I" + str(ROOT / "main"),
                            "-I" + str(ROOT / "main/app_manager"),
                            "-I" + str(ROOT / "main/manifest"), str(path / "test.cc"), "-lz", "-o", str(path / "test")],
                           check=True)
            subprocess.run([str(path / "test")], check=True, timeout=20)
