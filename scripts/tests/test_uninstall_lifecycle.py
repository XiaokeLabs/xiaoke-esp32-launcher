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
            "bool align_up(", "esp_partition_subtype_t data_subtype(", "bool protected_entry(",
            "bool valid_table_geometry(", "bool recovery_boundaries_match(",
            "bool find_install_cache(", "bool plan_app_partitions(", "uint32_t layout_crc(",
            "bool build_dynamic_table(", "bool planned_layout_pending(", "bool erase_installed_partition(",
            "bool erase_package_cache(", "bool claimed_by_app(", "bool remove_previous_layout(",
            "static bool install_matches_registry(", "static bool app_install_committed(", "static bool complete_app_install(",
            "bool removal_sector_blank(", "bool http_uninstall_artifact(", "bool http_cancel_install(",
            "void http_cleanup_failed_install(", "const char *http_handle_failed_install(", "void http_recover_committed_install(",
        ))
        production = ('#include "app_manager/AppDisplayPartition.hpp"\n'
                      '#include "app_manager/PoolAllocator.hpp"\n'
                      '#include "network/InstallPackageCache.hpp"\n' +
                      function(source, "struct DynamicPlan") + ";\n" +
                      function(source, "struct LayoutRequirements") + ";\n" + production)
        adapter = r'''
#include "app_manager/AppRegistry.hpp"
#include "app_manager/InstallTask.hpp"
#include "network/http_client.h"
#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>
#include <zlib.h>
constexpr char APP_PARTITION_NAME[] = "app";
constexpr uint8_t ESP_PARTITION_SUBTYPE_APP_OTA_MIN = 16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX = 32;
enum class Fault { None, RunningApp, CoreUpdate, RegistryRead, Pending, TableRead, BadLabel, BadSize,
                   BadResource, BootSelection, DisplayCleanup, EraseApp, TableWrite, RegistryRemove, RequestClear, PhaseWrite,
                   ReceiptWrite };
struct State {
  Fault fault = Fault::None;
  AppRegistry registry;
  PendingLayout pending;
  bool queued = false, cancelling = false;
  ManifestApp manifest{};
  InstallTask task{};
  bool journal_read_error = false, journal_clear_error = false;
  int erase_failure_after = -1;
  bool fail_read = false, stuck_bit = false;
  std::vector<uint8_t> flash;
  std::vector<unsigned> progress;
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
  bool take_pending_install(ManifestApp* app, InstallTask* task) {
    *app = state.manifest; *task = state.task; return state.queued;
  }
  bool cancellation_requested(bool* valid) const { *valid = true; return state.cancelling; }
  bool set_install_phase(InstallPhase phase) {
    if(phase==InstallPhase::Space || phase==InstallPhase::Replace) { state.task.phase=phase; return true; }
    assert(phase == InstallPhase::Cancelling);
    if (state.fault == Fault::PhaseWrite) return false;
    state.cancelling = true; return true;
  }
  bool clear_pending_layout() { if (state.journal_clear_error) return false; state.pending = {}; return true; }
  bool save_pending_layout(const PendingLayout& pending) { state.pending = pending; return true; }
  bool load_pending_layout(PendingLayout* output, bool* absent = nullptr) const {
    if (state.journal_read_error) { if (absent) *absent = false; return false; }
    if (absent) *absent = state.fault != Fault::Pending && !state.pending.app_id[0];
    *output = state.pending;
    return state.fault == Fault::Pending || state.pending.app_id[0];
  }
  bool clear_install_request(bool = false) {
    state.events.push_back("clear");
    if (state.fault == Fault::RequestClear) return false;
    state.pending = {};
    state.queued = state.cancelling = false;
    return true;
  }
};
uint32_t esp_crc32_le(uint32_t seed, const uint8_t* data, size_t size) { return crc32(seed, data, size); }
namespace partition_table { bool CurrentChecksummed(){ return true; } }
#define ESP_LOGW(...) ((void)0)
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
int esp_flash_read(void*, void* data, uint32_t address, size_t size) {
  assert(address >= fixed[3].address + fixed[3].size && address + size <= physical_flash);
  if (state.fail_read) return 1;
  if (!state.flash.empty()) {
    memcpy(data, state.flash.data() + address, size);
  } else {
    bool erased = std::any_of(state.erased.begin(), state.erased.end(), [&](const auto& range) {
      return address >= range.first && address + size <= range.first + range.second;
    });
    memset(data, erased ? 0xff : 0, size);
  }
  return ESP_OK;
}
int esp_flash_erase_region(void*, uint32_t address, uint32_t size) {
  assert(address >= fixed[3].address + fixed[3].size);
  state.events.push_back("erase");
  if (state.fault == Fault::EraseApp || state.erase_failure_after == 0) return 1;
  if (state.erase_failure_after > 0) --state.erase_failure_after;
  if (!state.flash.empty()) {
    assert(size == kSector && address + size <= state.flash.size());
    memset(state.flash.data() + address, 0xff, size);
    if (state.stuck_bit) state.flash[address + size - 1] = 0xfe;
  }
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
bool app_registry_forget_display(const char*) {
  state.events.push_back("display");
  return state.fault != Fault::DisplayCleanup;
}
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
  std::vector<std::pair<uint32_t, uint32_t>> expected_erases;
  for (uint32_t offset = 0; offset < 0x30000; offset += kSector)
    expected_erases.emplace_back(base + offset, kSector);
  for (unsigned i = 0; i < resources; ++i)
    expected_erases.emplace_back(base + 0x30000 + i * 0x1000, 0x1000);
  if (fault == Fault::None || fault >= Fault::BootSelection) expected.push_back("factory");
  if (fault == Fault::None || fault > Fault::BootSelection) expected.push_back("display");
  if (fault == Fault::None || fault >= Fault::EraseApp)
    expected.insert(expected.end(), expected_erases.size() / 16, "yield");
  if (fault == Fault::EraseApp) expected.push_back("erase");
  if (fault == Fault::None || fault >= Fault::TableWrite) {
    for (size_t i = 0; i < expected_erases.size(); ++i) {
      expected.push_back("erase");
      expected.push_back("yield");
    }
    expected.insert(expected.end(), (expected_erases.size() + 15) / 16, "yield");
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
  // The UI must be able to present the final frame before it restarts.
  assert(state.events == expected);
  assert(state.registry.count == (result ? 1u : 2u));
  assert(app_registry_find(state.registry, "peer"));

  if (fault == Fault::DisplayCleanup || fault == Fault::EraseApp ||
      fault == Fault::TableWrite || fault == Fault::RegistryRemove) {
    const auto peer = *app_registry_find(state.registry, "peer");
    if (!state.replacement.empty()) state.current = state.replacement;
    state.events.clear();
    state.erased.clear();
    state.fault = Fault::None;
    assert(http_uninstall_artifact("selected", &manager));
    assert(state.registry.count == 1 && !app_registry_find(state.registry, "selected"));
    assert(same_record(app_registry_find(state.registry, "peer"), peer));
    if (fault == Fault::RegistryRemove) {
      const std::vector<std::string> retry_events{"factory", "display", "registry"};
      assert(state.events == retry_events && state.erased.empty());
    } else {
      assert(state.erased == expected_erases);
    }
    assert(state.replacement.size() == fixed.size() + 1 && same_label(state.replacement.back(), "app_peer"));
  }
}
static void removal_progress(int percent, void *context) {
  assert(context == &state && percent >= -1 && percent < 100);
  if (percent < 0) {
    assert(state.progress.empty());
    return;
  }
  if (state.progress.empty()) assert(percent == 0);
  else assert(static_cast<unsigned>(percent) >= state.progress.back());
  state.progress.push_back(percent);
}
static void uninstall_sparse_and_recover() {
  AppManager manager;
  prepare(true, 1, Fault::None);
  state.flash.assign(physical_flash, 0xff);
  const auto base = state.registry.apps[0].address;
  const auto end = base + state.registry.apps[0].size + kSector;
  // Only two dirty sectors. Include a single zero bit at the very end.
  state.flash[base] = state.flash[end - 1] = 0xfe;
  state.flash[base - 1] = state.flash[end] = 0x5a;
  state.fail_read = true;
  assert(!http_uninstall_artifact("selected", &manager, removal_progress, &state));
  assert(state.erased.empty() && state.replacement.empty() && state.progress.empty());
  state.fail_read = false;
  state.progress.clear();
  state.stuck_bit = true;
  assert(!http_uninstall_artifact("selected", &manager, removal_progress, &state));
  assert(state.erased.size() == 1 && state.replacement.empty() && state.progress.back() == 0);
  assert(state.pending.version == PendingLayout::Removing && state.registry.count == 2);
  state.stuck_bit = false;
  state.erased.clear();
  state.progress.clear();
  state.erase_failure_after = 1;
  assert(!http_uninstall_artifact("selected", &manager, removal_progress, &state));
  assert(state.erased.size() == 1 && state.erased.front().first == base);
  assert(state.progress.back() == 45 && state.replacement.empty());
  state.erase_failure_after = -1;
  state.erased.clear();
  state.progress.clear();
  state.events.clear();
  assert(http_uninstall_artifact("selected", &manager, removal_progress, &state));
  assert(state.erased.size() == 1 && state.erased.front().first == end - kSector);
  assert(std::count(state.events.begin(), state.events.end(), "yield") == 8);
  assert(state.progress.size() == 6 && state.progress.back() == 99);
  assert(std::all_of(state.flash.begin() + base, state.flash.begin() + end,
                     [](uint8_t value) { return value == 0xff; }));
  assert(state.flash[base - 1] == 0x5a && state.flash[end] == 0x5a);
  assert(app_registry_find(state.registry,"peer") && !state.pending.app_id[0]);
}
static void uninstall_each_interruption() {
  // The interrupted sector can be almost blank. Neither a prefix check nor
  // skipping the interrupted erase on restart would be sufficient.
  constexpr unsigned resources = 2, display_sectors = 2;
  prepare(true, resources, Fault::None);
  const auto target = state.registry.apps[0], peer = state.registry.apps[1];
  const auto label = app_display_partition::label(target.address);
  const uint32_t display = peer.address + peer.size + kSector;
  // A matching display label is insufficient if the slot overlaps a peer.
  state.current.push_back(entry(label.data(), 1, app_display_partition::subtype,
                                peer.address + kSector, display_sectors * kSector));
  AppManager manager;
  assert(!http_uninstall_artifact("selected", &manager));
  assert(state.events.empty() && state.erased.empty() && !state.pending.app_id[0]);
  state.current.back().pos.offset = display;
  const auto initial = state;
  const unsigned contiguous = target.size / kSector + resources;
  const auto address = [&](unsigned i) {
    return i < contiguous ? target.address + i * kSector : display + (i - contiguous) * kSector;
  };
  const unsigned count = contiguous + display_sectors;
  // Guard every byte outside these ranges, including the peer and both gaps.
  const std::vector<uint8_t> before(display + (display_sectors + 1) * kSector, 0xa5);
  auto expected = before;
  for (unsigned i = 0; i < count; ++i)
    std::fill_n(expected.begin() + address(i), kSector, 0xff);
  for (unsigned cut = 0; cut < count; ++cut) {
    state = initial;
    state.flash = before;
    state.erase_failure_after = cut;
    assert(!http_uninstall_artifact("selected", &manager, removal_progress, &state));
    assert(state.erased.size() == cut && state.pending.version == PendingLayout::Removing);
    assert(state.registry.count == 2 && state.replacement.empty());
    std::fill_n(state.flash.begin() + address(cut), kSector, 0xff);
    state.flash[address(cut) + kSector - 1] = 0xfe;
    state.erase_failure_after = -1;
    state.progress.clear();
    AppManager restarted;
    http_recover_committed_install(&restarted);
    assert(state.flash == expected && state.erased.size() == count);
    assert(state.events.back() == "restart" && !state.pending.app_id[0]);
    assert(state.registry.count == 1 && same_record(app_registry_find(state.registry, "peer"), peer));
    assert(state.replacement.size() == fixed.size() + 1 && same_label(state.replacement.back(), peer.label));
  }
}
static void uninstall_final_sweep() {
  AppManager manager;
  for (bool io_error : {false, true}) {
    prepare(true, 1, Fault::None);
    const auto& selected = state.registry.apps[0];
    const auto last = selected.address + selected.size + kSector - 1;
    state.flash.assign(physical_flash, 0xff);
    state.flash[selected.address] = 0;
    state.flash[last + 1] = 0xa5;
    auto late_fault = [](int progress, void *ctx) {
      if (progress != 90) return;
      auto &app = state.registry.apps[0];
      if (*static_cast<bool*>(ctx)) state.fail_read = true;
      else state.flash[app.address + app.size + kSector - 1] = 0xfe;
    };
    assert(!http_uninstall_artifact("selected", &manager, late_fault, &io_error));
    assert(state.erased.size() == 1 && state.registry.count == 2 && state.replacement.empty());
    assert(state.pending.version == PendingLayout::Removing);
    state.fail_read = false;
    state.erased.clear();
    http_recover_committed_install(&manager);
    assert(state.events.back() == "restart" && state.registry.count == 1 && !state.pending.app_id[0]);
    assert(state.erased.size() == (io_error ? 0u : 1u));
    assert(state.flash[last] == 0xff && state.flash[last + 1] == 0xa5);
  }
  // A missing data partition or a stale app record is not a completed removal.
  for (unsigned resources : {0u, 1u}) {
    prepare(true, resources, Fault::None);
    state.current.erase(state.current.begin() + fixed.size() + resources);
    assert(!http_uninstall_artifact("selected", &manager));
    assert(state.events.empty() && state.registry.count == 2 && state.replacement.empty());
  }
}
static void uninstall_owned_display_partition() {
  prepare(true, 1, Fault::None);
  const auto installed = *app_registry_find(state.registry, "selected");
  const auto peer = *app_registry_find(state.registry, "peer");
  const auto owned = app_display_partition::label(installed.address);
  const auto retained = app_display_partition::label(peer.address);
  constexpr uint32_t owned_address = 0x400000, retained_address = 0x402000, size = 0x2000;
  state.current.push_back(entry(owned.data(), 1, app_display_partition::subtype, owned_address, size));
  state.current.push_back(entry(retained.data(), 1, app_display_partition::subtype, retained_address, size));
  AppManager manager;
  assert(http_uninstall_artifact("selected", &manager));
  assert(state.erased[state.erased.size() - 2] == std::make_pair(owned_address, kSector));
  assert(state.erased.back() == std::make_pair(owned_address + kSector, kSector));
  assert(std::none_of(state.replacement.begin(), state.replacement.end(),
                      [&](const auto& part) { return same_label(part, owned.data()); }));
  assert(std::any_of(state.replacement.begin(), state.replacement.end(),
                     [&](const auto& part) { return same_label(part, retained.data()); }));

  prepare(true, 1, Fault::EraseApp);
  state.current.push_back(entry(owned.data(), 1, app_display_partition::subtype, owned_address, size));
  state.current.push_back(entry(retained.data(), 1, app_display_partition::subtype, retained_address, size));
  state.registry.apps[0] = peer; state.registry.count = 1;
  PendingLayout pending{};
  std::strcpy(pending.previous_label, installed.label);
  std::strcpy(pending.app_label, peer.label);
  pending.previous_data_count = 1;
  std::strcpy(pending.previous_data_labels[0], installed.data_labels[0]);
  bool changed = false;
  assert(!remove_previous_layout(pending, changed) && state.replacement.empty());
  state.fault = Fault::None;
  assert(remove_previous_layout(pending, changed) && changed);
  assert(state.erased.back() == std::make_pair(owned_address, size));
  assert(std::any_of(state.replacement.begin(), state.replacement.end(),
                     [&](const auto& part) { return same_label(part, retained.data()); }));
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
  std::vector<std::string> sequence{"factory"};
  for (unsigned i = 0; i < 3 + resources; ++i)
    sequence.insert(sequence.end(), {"erase", "yield"});
  const auto table = sequence.size();
  sequence.push_back("table");
  if (upgrade) sequence.push_back("registry");
  sequence.insert(sequence.end(), {"clear", "restart"});
  size_t expected = 0;
  switch (fault) {
    case Fault::None: expected = sequence.size(); break;
    case Fault::BootSelection: expected = 1; break;
    case Fault::TableWrite: expected = table + 1; break;
    case Fault::RegistryRemove: expected = upgrade ? table + 2 : sequence.size(); break;
    case Fault::RequestClear: expected = sequence.size() - 1; break;
    default: break;
  }
  assert(state.events == std::vector<std::string>(sequence.begin(), sequence.begin() + expected));
  assert(state.erased.size() == (expected > table ? 3 + resources : 0) && state.queued == !result);
  if (expected > table && fault != Fault::TableWrite) verify_replacement();
  else assert(state.replacement.empty());
  assert(same_record(app_registry_find(state.registry, "peer"), peer));
  assert(bool(app_registry_find(state.registry, "selected")) == (upgrade && expected < table + 3));

  if (fault == Fault::TableWrite || (upgrade && fault == Fault::RegistryRemove) || fault == Fault::RequestClear) {
    const bool table_changed = !state.replacement.empty();
    if (table_changed) {
      state.current = state.replacement;
      sequence.erase(sequence.begin() + 1, sequence.begin() + table);
    }
    state.events.clear();
    state.erased.clear();
    state.fault = Fault::None;
    if (upgrade && fault == Fault::RequestClear) sequence.erase(sequence.begin() + 2);
    assert(http_cancel_install(&manager, nullptr) && state.events == sequence && !state.queued);
    assert(state.erased.size() == (table_changed ? 0 : 3 + resources));
    verify_replacement();
    assert(same_record(app_registry_find(state.registry, "peer"), peer));
    assert(!app_registry_find(state.registry, "selected"));
  }
}
// With all 16 OTA subtypes in use the old label must be reused, but a
// larger executable can only fit at another address. Capture a real split
// package and interrupt replacement on either side of the table commit.
static void cancel_split_replacement(uint32_t phase, bool published) {
  prepare(true, 0, Fault::None);
  state.current.resize(fixed.size());
  state.registry.count = XIAOKE_MAX_INSTALLED_APPS;
  uint32_t cursor = fixed[3].address + fixed[3].size;
  for (unsigned i = 0; i < state.registry.count; ++i) {
    auto& r = state.registry.apps[i];
    r.valid = 1;
    r.subtype = 16 + i;
    r.address = cursor;
    r.size = !i ? 0x30000 : (i == 15 ? 0x120000 : 0xe0000);
    if (i) {
      snprintf(r.id, sizeof(r.id), "peer%u", i);
      snprintf(r.label, sizeof(r.label), "app%u", i);
    }
    state.current.push_back(entry(r.label, 0, r.subtype, cursor, r.size));
    cursor += r.size;
  }
  const auto peer = state.registry.apps[1];
  auto& old = state.registry.apps[0];
  old.data_count = 1;
  strcpy(old.data_labels[0], "private");
  strcpy(old.source_labels[0], "nvs");
  state.current.push_back(entry("private", 1, 2, cursor, 0x6000));
  assert(valid_table_geometry(state.current, physical_flash) && recovery_boundaries_match(state.current));
  auto& app = state.manifest;
  strcpy(app.id, old.id); strcpy(app.version, "2.0.0");
  app.size = app.app_image_size = app.app_partition_size = 0x70000;
  app.install_partition_count = 1;
  auto& nvs = app.install_partitions[0];
  strcpy(nvs.type, "data"); strcpy(nvs.subtype, "nvs"); strcpy(nvs.label, "nvs");
  nvs.partition_size = 0x6000;
  DynamicPlan keep{}, replacement{};
  assert(!build_dynamic_table(app, physical_flash, &keep, true, 0x2000));
  assert(build_dynamic_table(app, physical_flash, &replacement, false, 0x2000));
  assert(valid_table_geometry(replacement.entries, physical_flash) && recovery_boundaries_match(replacement.entries));
  InstallPackageCache cache(app, 0x8000);
  assert(find_install_cache(replacement, fixed[3].address + fixed[3].size, physical_flash, cache));
  assert(cache.app_slot && cache.app_slot != old.address && cache.app_slot == replacement.app.pos.offset);
  assert(!replacement.replaced.empty() && replacement.preserved_data == 1);
  std::vector<uint8_t> flash(physical_flash, 0xff), image(app.size, 0x4e), buffer(kSector);
  assert(cache.capture(0, image.data(), image.size(), buffer.data(), [&](uint32_t at, const uint8_t* bytes) {
    assert(at + kSector <= physical_flash);
    memcpy(&flash[at], bytes, kSector);
    return true;
  }));
  assert(size_t(std::count(flash.begin(), flash.end(), 0x4e)) == app.size);
  auto& p = state.pending;
  p.version = phase; p.write_started = 1;
  p.original_table_crc = layout_crc(state.current);
  p.planned_table_crc = layout_crc(replacement.entries);
  p.subtype = replacement.app.subtype;
  p.address = replacement.app.pos.offset; p.size = replacement.app.pos.size;
  p.data_count = 1; p.preserved_data = replacement.preserved_data;
  strcpy(p.data_labels[0], replacement.data_labels[0].c_str());
  strcpy(p.app_id, app.id); strcpy(p.app_label, old.label); strcpy(p.release_version, app.version);
  p.cached_in_app_slot = 1; p.cache_address = cache.address; p.cache_size = cache.size;
  p.install_user = 1; p.install_device = 2;
  state.queued = true;
  AppManager manager;
  if (published) {
    state.current = replacement.entries;
    const auto& display = replacement.display.pos;
    assert(display.size == 0x2000);
    std::fill_n(flash.begin() + display.offset, display.size, 0x4e);
  } else {
    // A stale handoff must never erase another registered slot.
    p.address = peer.address;
    assert(!http_cancel_install(&manager) && state.erased.empty() && state.queued);
    p.address = cache.app_slot;
  }
  state.erase_failure_after = 1;
  assert(!http_cancel_install(&manager) && state.queued && state.cancelling);
  assert(state.replacement.empty() && state.pending.version == phase);
  state.erase_failure_after = -1;
  http_recover_committed_install(&manager);
  assert(!state.queued && !state.cancelling && !state.pending.app_id[0]);
  assert(state.registry.count == 15 && same_record(app_registry_find(state.registry, peer.id), peer));
  for (auto range : state.erased) {
    const auto end = range.first + range.second;
    assert(end <= peer.address || range.first >= cursor);
    assert(published || range.first < cache.app_slot || range.first >= cache.app_slot + kSector);
    std::fill_n(flash.begin() + range.first, range.second, 0xff);
  }
  assert(std::all_of(flash.begin(), flash.end(), [](uint8_t value) { return value == 0xff; }));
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
static void failed_attempt_recovery() {
  prepare(true, 2, Fault::None);
  AppManager manager;
  const auto old = state.registry.apps[0];
  auto& p = state.pending;
  strcpy(p.app_id,old.id); strcpy(p.release_version,"2"); strcpy(p.app_label,"staged");
  strcpy(p.artifact_sha256,"hash"); strcpy(p.previous_label,old.label);
  p.install_user=1; p.install_device=2;
  p.address=0x360000; p.size=0x20000;
  p.data_count=1; p.preserved_data=1; strcpy(p.data_labels[0],old.data_labels[0]);
  state.current.push_back(entry(p.app_label,0,18,p.address,p.size));
  state.queued=true;
  auto& manifest=state.manifest;
  strcpy(manifest.id,old.id); strcpy(manifest.version,"2"); strcpy(manifest.sha256,"hash");
  state.task=InstallTask{1,2};
  const InstallTask foreign{2,2};
  http_cleanup_failed_install(manifest,&manager,&foreign);
  assert(state.erased.empty() && !state.cancelling && state.events.empty());
  auto& peer=state.registry.apps[1];
  peer.data_count=1; strcpy(peer.data_labels[0],"peer_storage");
  state.current.push_back(entry("peer_storage",1,0x82,0x480000,0x1000));
  strcpy(p.data_labels[0], "peer_storage"); p.preserved_data=0;
  assert(!http_cancel_install(&manager) && state.erased.empty());
  strcpy(p.data_labels[0],old.data_labels[0]); p.preserved_data=1;
  state.erase_failure_after=1;
  http_cleanup_failed_install(manifest,&manager,&state.task);
  assert(state.erased.size()==1 && state.cancelling && state.queued && state.replacement.empty());
  state.erase_failure_after=-1;
  http_recover_committed_install(&manager);
  assert(!state.queued && !state.cancelling && !state.pending.app_id[0] && state.registry.count==2);
  assert(same_record(app_registry_find(state.registry,old.id),old));
  for(const auto& range:state.erased) assert(range.first>=0x360000 && range.first+range.second<=0x380000);
  for(unsigned i=0;i<old.data_count;++i)
    assert(std::any_of(state.replacement.begin(),state.replacement.end(),[&](const auto& e){return same_label(e,old.data_labels[i]);}));
  state.queued=true;
  http_cleanup_failed_install(manifest,&manager,&foreign);
  assert(state.queued);
  http_cleanup_failed_install(manifest,&manager,&state.task);
  assert(!state.queued);
}
void failure_disposition_for_both_sources() {
  for (bool local : {false,true}) {
    prepare(true,1,Fault::None);
    AppManager manager;
    state.queued=true;
    state.task=local ? InstallTask{} : InstallTask{5,9};
    auto app=state.manifest;
    strcpy(app.id,"sample"); strcpy(app.version,"1.2"); memset(app.sha256,'a',64); app.sha256[64]=0;
    strcpy(app.bin_url,local ? kLANInstallSource : "https://example.test/bin");
    state.manifest=app; memset(state.manifest.sha256,'A',64);
    const auto *owner=local ? nullptr : &state.task;
    auto decision=[&](const char* error) {return std::string(http_handle_failed_install(app,&manager,owner,error));};
    auto other=app; strcpy(other.version,"2");
    assert(!strcmp(http_handle_failed_install(other,&manager,owner,kInstallReplaceRequired),"pending"));
    assert(decision("App slots full. Remove one")=="space" && state.task.phase==InstallPhase::Space);
    assert(decision("Not enough space. Remove app")=="space");
    assert(decision(kInstallReplaceRequired)=="replace" && state.task.phase==InstallPhase::Replace);
    assert(state.queued && state.erased.empty());
  }
}
int main() {
  cancel_split_replacement(PendingLayout::Replacing, false);
  cancel_split_replacement(PendingLayout::Staged, false);
  cancel_split_replacement(PendingLayout::Staged, true);
  failure_disposition_for_both_sources();
  failed_attempt_recovery();
  AppManager manager;
  prepare(true, 1, Fault::None);
  state.queued = true;
  state.journal_read_error = true;
  assert(!http_cancel_install(&manager) && !http_uninstall_artifact("selected", &manager));
  assert(state.events.empty() && state.queued && state.registry.count == 2);
  state.journal_read_error = false;
  state.erase_failure_after = 1;
  assert(!http_uninstall_artifact("selected", &manager) && state.pending.version == PendingLayout::Removing);
  assert(state.erased.size() == 1 && state.registry.count == 2 && state.replacement.empty());
  assert(!http_uninstall_artifact("peer", &manager) && !http_cancel_install(&manager));
  state.erase_failure_after = -1;
  state.journal_clear_error = true;
  assert(!http_uninstall_artifact("selected", &manager) && state.pending.version == PendingLayout::Removing);
  state.current = state.replacement;
  state.journal_clear_error = false;
  state.erased.clear();
  state.cancelling = true; // A separate queued install can also be awaiting cancellation.
  http_recover_committed_install(&manager);
  assert(state.erased.empty() && !state.pending.app_id[0]);
  assert(state.queued && app_registry_find(state.registry,"peer") && !app_registry_find(state.registry,"selected"));
  assert(state.events.back() == "restart");
  uninstall_sparse_and_recover();
  uninstall_each_interruption();
  uninstall_final_sweep();
  uninstall_owned_display_partition();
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
  std::puts("Uninstall ownership, display cleanup and I/O failure retries passed");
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
