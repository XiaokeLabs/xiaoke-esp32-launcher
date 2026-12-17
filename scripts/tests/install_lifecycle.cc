#include "install_geometry_stubs.hpp"
#include "pending_layout.inc"
#include "http_client.h"
#include "card_icon.hpp"
#include "InstallPackageCache.hpp"
#include "PoolAllocator.hpp"
#include "AppRegistry.hpp"

#include <atomic>
#include <cstdio>
#include <memory>
#include <string>

constexpr char APP_PARTITION_NAME[] = "app";
constexpr uint32_t kPartitionTableOffset = 0x8000;
constexpr int PSA_SUCCESS = 0, PSA_ALG_SHA_256 = 1;
constexpr const char *CONFIG_IDF_TARGET = "esp32s3";
constexpr int XIAOKE_LAYOUT_ID = 1;
#define ESP_LOGE(...) ((void)0)
#define ESP_LOGW(...) ((void)0)

enum class Fault {
    None, WrongBoard, CancelInitially, CoreUpdate, UncheckedTable, SourceFetch, SourceTable,
    PackageTransfer, PackageHashSetup, PackageHashUpdate, PackageHashFinish, MergedHash, DiagnosticData,
    CancelDuringVerification, RebindDuringVerification, FactorySelection, Allocate, TableWrite, SaveLayout, SaveReplacement,
    MissingApp, TailErase, BeginApp, StreamApp, AppHash, MissingResource, ResourceErase,
    ResourceHashSetup, StreamResource, ResourceHash, CancelAtEnd, Registry,
    ReturnToFactory, ReceiptPersistence, ClearRequest, ForeignPending,
};

struct State {
    Fault fault = Fault::None;
    bool table_committed = false;
    bool queued = false;
    bool registered = false;
    bool app_verified = false;
    bool resource_verified = false;
    bool receipt_pending = false;
    bool is_base = false;
    bool cleanup_restarts = false;
    bool app_committed = false;
    bool display_planned = false;
    bool display_saved = false;
    unsigned boots = 0, boot_selections = 0, aborts = 0, receipts = 0, whole_package_reads = 0;
    bool requires_replacement = false;
    bool display_forgotten = false;
    std::atomic<bool> cancelled{false};
    PendingLayout pending;
};
State state;
LocalInstallRead local_install_read = nullptr;
void *local_install_context = nullptr;
bool fail_display_write = false, no_display_space = false;
CardIcon staged_display;
CardIcon persisted_display;
std::string persisted_version;
const std::atomic<bool> *install_cancel = nullptr;
const char *install_error = nullptr;
const esp_partition_t candidate{0, 16, 0x1e0000, 0x40000, "app_test"};
esp_partition_t resource{1, 0x82, 0x220000, 0x2000, "test_assets"};
unsigned resource_erases = 0;
bool retire_volume = false;

bool fails(Fault fault) { return state.fault == fault; }
bool install_cancelled() {
    if (!install_cancel || !install_cancel->load()) return false;
    install_error = "Installation cancelled";
    return true;
}
bool core_update_active() { return fails(Fault::CoreUpdate); }
uint64_t binding_user = 1;
bool market_auth_binding(uint64_t &user, uint64_t &device) {
    user = binding_user;
    device = 2;
    return true;
}
void esp_fill_random(void *out, size_t size) { std::memset(out, 7, size); }
bool core_update_prepare(const ManifestApp &, const esp_partition_t *) { return false; }
namespace partition_table {
using RawTable = std::array<esp_partition_info_t, 4096 / sizeof(esp_partition_info_t)>;
bool CurrentChecksummed() { return !fails(Fault::UncheckedTable); }
}

struct Board {
    static Board GetInstance() { return {}; }
    const char *name() const { return "bread-compact-wifi-lcd-st7735-80x160-3key"; }
};

bool manifest_validate_artifact(const ManifestApp *, uint32_t bytes, const char *board,
                                const char *target, int layout) {
    assert(bytes == physical_flash && !std::strcmp(board, Board::GetInstance().name()));
    assert(!std::strcmp(target, CONFIG_IDF_TARGET) && layout == XIAOKE_LAYOUT_ID);
    return !fails(Fault::WrongBoard);
}

class AppManager {
public:
    bool running_from_factory() const { return true; }
    bool take_pending_install(ManifestApp *, InstallTask *, bool *absent) const {
        *absent = !state.queued;
        return state.queued;
    }
    bool clear_pending_layout() { state.pending = {}; return true; }
    bool cancellation_requested(bool* valid) const { *valid = true; return false; }
    bool load_pending_layout(PendingLayout *pending, bool *absent = nullptr) const {
        if (absent) *absent = !state.pending.app_id[0];
        *pending = state.pending;
        return pending->app_id[0] != 0;
    }
    bool set_install_phase(InstallPhase phase) {
        assert(phase == InstallPhase::Restart);
        return true;
    }
    bool save_pending_layout(const PendingLayout &pending) {
        if (fails(Fault::SaveLayout) ||
            (fails(Fault::SaveReplacement) && pending.version == PendingLayout::Replacing)) return false;
        state.pending = pending;
        return true;
    }
    const esp_partition_t *find_app_partition(const char *label) const {
        assert(std::strcmp(label, candidate.label) == 0);
        return state.table_committed && !fails(Fault::MissingApp) ? &candidate : nullptr;
    }
    bool begin_write(const esp_partition_t *target, size_t size) {
        assert(target == &candidate && size > 0 && size <= target->size);
        state.app_verified = false;
        return !fails(Fault::BeginApp);
    }
    bool finish_write(const char *) {
        state.app_verified = !fails(Fault::AppHash);
        return state.app_verified;
    }
    void abort_write() { ++state.aborts; }
    bool record_install(const ManifestApp &app, const char *label, uint8_t subtype,
                        uint32_t address, uint32_t size, const char *const *labels,
                        size_t count, const uint8_t *install_id, const CardIcon *) {
        assert(state.app_verified && (!app.install_partition_count || state.resource_verified));
        assert(std::strcmp(label, candidate.label) == 0 && subtype == candidate.subtype);
        assert(address == candidate.address && size == candidate.size);
        assert(count == static_cast<size_t>(app.install_partition_count));
        assert(count == 0 || std::strcmp(labels[0], resource.label) == 0);
        assert(install_id[0] == state.pending.receipt_nonce[0]);
        if (fails(Fault::Registry)) return false;
        state.registered = true;
        return true;
    }
    bool clear_install_request(bool = false) {
        if (fails(Fault::ClearRequest)) return false;
        state.pending = {};
        state.queued = false;
        return true;
    }
};

std::vector<uint8_t> scratch(16u << 20);
struct PowerCut {};
int fail_after_cache_writes = -1, fail_after_erases = -1;
uint8_t package_byte(uint32_t at) {
    if (fails(Fault::DiagnosticData)) {
        // A dump in the uncached tail must fail before choosing a boot slot.
        static const esp_partition_info_t dump{ESP_PARTITION_MAGIC, ESP_PARTITION_TYPE_DATA,
            ESP_PARTITION_SUBTYPE_DATA_COREDUMP, {0x70000, 0x1000}, "dump", 0};
        if (at >= kPartitionTableOffset && at < kPartitionTableOffset + sizeof(dump))
            return reinterpret_cast<const uint8_t *>(&dump)[at - kPartitionTableOffset];
    }
    return uint8_t((at * 17u) ^ (at >> 8));
}
int esp_flash_erase_region(void *, uint32_t address, uint32_t size) {
    assert(address >= fixed[3].address + fixed[3].size && address + size <= physical_flash);
    if (fail_after_erases == 0) return 1;
    if (fail_after_erases > 0) --fail_after_erases;
    std::fill_n(scratch.begin() + address, size, 0xff);
    return ESP_OK;
}
void vTaskDelay(unsigned) {}
bool app_registry_load(AppRegistry*) { return true; }
bool dynamic_app(const esp_partition_info_t &e) { return e.type == 0 && e.subtype >= 16 && e.subtype < 32; }
bool same_label(const esp_partition_info_t &e, const char *label) {
    return !strcmp(reinterpret_cast<const char*>(e.label), label);
}
bool http_uninstall_artifact(const char*, AppManager*, RemovalProgress, void*) { assert(false); return false; }
bool http_cancel_install(AppManager*, bool*) { assert(false); return false; }
bool save_cache_sector(uint32_t address, const uint8_t *data, bool) {
    assert(state.pending.version == PendingLayout::Downloading);
    assert(address % kSector == 0 && address + kSector <= physical_flash);
    if (fail_after_cache_writes == 0) throw PowerCut{};
    if (fail_after_cache_writes > 0) --fail_after_cache_writes;
    std::memcpy(scratch.data() + address, data, kSector);
    return true;
}
void check_cached(const InstallPackageCache *cache, uint32_t offset, size_t size) {
    uint32_t address;
    if (local_install_read) { assert(!cache); return; }
    assert(cache && cache->locate(offset, size, address));
    for (size_t i = 0; i < size; ++i) assert(scratch[address + i] == package_byte(offset + i));
}
bool fetch_exact(const char *, uint32_t offset, size_t size, uint8_t *, const InstallPackageCache *cache) {
    assert(offset == kPartitionTableOffset && size == kPartitionTableSize);
    check_cached(cache, offset, size);
    return !fails(Fault::SourceFetch);
}
bool source_table_matches(const partition_table::RawTable &, const ManifestApp &) { return !fails(Fault::SourceTable); }
int esp_ota_set_boot_partition(const esp_partition_t *target) {
    assert(target == &fixed[3]);
    ++state.boot_selections;
    return fails(Fault::FactorySelection) ||
           (fails(Fault::ReturnToFactory) && state.registered) ? 1 : ESP_OK;
}

struct DynamicPlan {
    uint16_t preserved_data = 0;
    bool replaces_files = false;
    std::vector<esp_partition_info_t> entries;
    std::vector<esp_partition_info_t> previous_entries;
    esp_partition_info_t app{}, display{};
    std::vector<std::string> data_labels;
    char previous_label[16] = {};
    std::vector<std::string> previous_data_labels;
    std::vector<esp_partition_info_t> replaced;
    uint32_t unused_app_offset = 0;
};
bool plan_app_partitions(const ManifestApp &app, uint32_t, DynamicPlan *plan, bool keep_previous,
                         uint32_t display_bytes, bool, bool) {
    if (fails(Fault::Allocate) || (keep_previous && state.requires_replacement)) return false;
    if (display_bytes && no_display_space && keep_previous) {
        install_error = "Not enough space. Remove app";
        return false;
    }
    state.display_planned |= display_bytes != 0;
    plan->replaces_files = retire_volume;
    if (resource.subtype == ESP_PARTITION_SUBTYPE_DATA_FAT && !retire_volume)
        plan->preserved_data = 1;
    plan->previous_entries.resize(1);
    std::strcpy(reinterpret_cast<char *>(plan->previous_entries[0].label), "previous");
    plan->app.subtype = candidate.subtype;
    plan->app.pos = {candidate.address, candidate.size};
    std::strcpy(reinterpret_cast<char *>(plan->app.label), candidate.label);
    if (!keep_previous && state.requires_replacement) plan->replaced.push_back(plan->app);
    if (display_bytes) plan->display = plan->app;
    plan->entries.push_back(plan->app);
    if (app.install_partition_count) {
        plan->data_labels.emplace_back(resource.label);
        esp_partition_info_t data{};
        data.pos = {resource.address, resource.size};
        plan->entries.push_back(data);
    }
    return true;
}
bool write_dynamic_table(const std::vector<esp_partition_info_t> &table) {
    assert(state.boot_selections);
    if (fails(Fault::TableWrite)) return false;
    state.table_committed = std::strcmp(reinterpret_cast<const char *>(table.front().label),
                                        candidate.label) == 0;
    return true;
}

const esp_partition_t *find_partition(uint8_t type, uint8_t subtype, const char *label) {
    if (type != resource.type) return esp_partition_find_first(type, subtype, label);
    assert(subtype == resource.subtype && label && std::strcmp(label, resource.label) == 0);
    return fails(Fault::MissingResource) ? nullptr : &resource;
}
esp_partition_subtype_t data_subtype(const char *subtype) {
    assert(std::strcmp(subtype, resource.subtype == ESP_PARTITION_SUBTYPE_DATA_FAT ? "fat" : "spiffs") == 0);
    return resource.subtype;
}
int esp_partition_erase_range(const esp_partition_t *target, size_t offset, size_t size) {
    if (target == &candidate) {
        assert(size == kSector && offset + size <= target->size && state.table_committed);
        if (offset && fails(Fault::TailErase)) return 1;
        std::memset(scratch.data() + target->address + offset, 0xff, size);
        return ESP_OK;
    }
    assert(target == &resource && offset == 0 && size == target->size && state.app_verified);
    ++resource_erases;
    state.resource_verified = false;
    return fails(Fault::ResourceErase) ? 1 : ESP_OK;
}
int esp_partition_write(const esp_partition_t *target, size_t offset, const void *data, size_t size) {
    assert(target == &candidate && !offset && size == kSector);
    std::memcpy(scratch.data() + target->address, data, size);
    return ESP_OK;
}
bool read_cached(const InstallPackageCache &cache, uint32_t source, uint8_t *out, size_t size) {
    uint32_t at;
    if (!cache.locate(source, size, at)) return false;
    std::memcpy(out, scratch.data() + at, size);
    return true;
}
using esp_ota_handle_t = unsigned;
int esp_ota_resume(const esp_partition_t *slot, size_t erase, size_t size, esp_ota_handle_t *handle) {
    assert(slot == &candidate && !erase && size == 0x36b80 && state.table_committed);
    for (size_t i = 0; i < size; ++i) assert(scratch[slot->address + i] == package_byte(0x20000 + i));
    *handle = 1;
    return ESP_OK;
}
int esp_ota_end(esp_ota_handle_t handle) {
    assert(handle == 1);
    state.app_verified = true;
    return ESP_OK;
}
struct DataWriter {
    const esp_partition_t *target;
    int hash = 0;
};
int psa_hash_setup(int *, int algorithm) {
    assert(algorithm == PSA_ALG_SHA_256);
    return fails(Fault::ResourceHashSetup) ? 1 : PSA_SUCCESS;
}
bool hash_matches(int *, const char *) {
    state.resource_verified = !fails(Fault::ResourceHash);
    if (fails(Fault::CancelAtEnd)) state.cancelled = true;
    return state.resource_verified;
}
bool write_app(const uint8_t *, size_t, void *) { return true; }
bool write_data(const uint8_t *, size_t, void *) { return true; }
struct psa_hash_operation_t {};
constexpr psa_hash_operation_t PSA_HASH_OPERATION_INIT{};
void psa_hash_abort(psa_hash_operation_t *) {}
int psa_hash_setup(psa_hash_operation_t *, int algorithm) {
    assert(algorithm == PSA_ALG_SHA_256);
    return fails(Fault::PackageHashSetup) ? 1 : PSA_SUCCESS;
}
int psa_hash_update(psa_hash_operation_t *, const uint8_t *, size_t size) {
    assert(size > 0);
    return fails(Fault::PackageHashUpdate) ? 1 : PSA_SUCCESS;
}
int psa_hash_finish(psa_hash_operation_t *, uint8_t *out, size_t capacity, size_t *size) {
    assert(capacity == 32);
    if (fails(Fault::PackageHashFinish)) return 1;
    std::memset(out, fails(Fault::MergedHash) ? 0xbb : 0xaa, capacity);
    *size = capacity;
    return PSA_SUCCESS;
}
bool hash_only_write(const uint8_t *, size_t, void *);
bool stream(const char *, uint32_t offset, size_t size, bool (*writer)(const uint8_t *, size_t, void *),
            void *context, InstallProgress, void *, const char *stage, bool report_complete = true,
            const InstallPackageCache *cache = nullptr, bool whole_file = false) {
    assert(whole_file == (writer == hash_only_write && !cache));
    assert(size > 0);
    const char *cached_stage = state.is_base ? "Verify package" : "Install app";
    if (writer == hash_only_write) {
        if (cache) {
            assert(offset == 0x20000 && std::strcmp(stage, cached_stage) == 0);
            for (size_t i = 0; i < size; i += kSector) {
                uint8_t block[kSector];
                const size_t n = std::min<size_t>(kSector, size - i);
                if (!read_cached(*cache, offset + i, block, n) || !writer(block, n, context)) return false;
            }
            return true;
        }
        ++state.whole_package_reads;
        assert(offset == 0 && !strcmp(stage, local_install_read ? "Verify package" : "Downloading / verifying") && !report_complete);
        if (fails(Fault::CancelDuringVerification)) {
            state.cancelled = true;
            return !install_cancelled();
        }
        if (fails(Fault::RebindDuringVerification)) binding_user = 3;
        assert(!cache);
        if (fails(Fault::PackageTransfer)) return false;
        uint8_t bytes[977];
        for (size_t at = 0; at < size;) {
            const size_t length = std::min(sizeof(bytes), size - at);
            for (size_t i = 0; i < length; ++i) bytes[i] = package_byte(at + i);
            if (!writer(bytes, length, context)) return false;
            at += length;
        }
        return true;
    }
    check_cached(cache, offset, size);
    if (writer == write_app) {
        assert(offset == 0x20000 && std::strcmp(stage, cached_stage) == 0);
        return !fails(Fault::StreamApp);
    }
    assert(writer == write_data && offset == 0x60000 && state.app_verified);
    return !fails(Fault::StreamResource);
}
#include "production_verify.inc"
void esp_restart() { ++state.boots; }
bool app_registry_forget_display(const char*) { state.display_forgotten = true; return true; }
bool market_stage_install_receipt(const PendingLayout &pending, AppManager*) {
    assert(state.registered && state.pending.app_id[0] && state.queued);
    if (!pending.install_user) return true;
    assert(pending.install_user == 1 && pending.install_device == 2 && pending.receipt_nonce[0] == 7);
    if (fails(Fault::ReceiptPersistence)) return false;
    state.receipt_pending = true;
    return true;
}
void market_retry_install_receipt() {
    assert(state.registered && !state.pending.app_id[0] && !state.queued);
    if (state.receipt_pending) {
        state.receipt_pending = false;
        ++state.receipts;
    }
}

static uint32_t layout_crc(const std::vector<esp_partition_info_t> &entries) {
    return entries.empty() ? 0 : entries.front().label[0];
}

#include "cache_allocation.inc"

static bool read_current_table(std::vector<esp_partition_info_t> *entries, uint32_t) {
    entries->resize(1);
    entries->front().label[0] = state.table_committed ? candidate.label[0] : 'p';
    return true;
}

static bool app_install_committed(const PendingLayout &) { return state.registered; }
#include "commit_identity.inc"

namespace local_display {
constexpr int ESP_PARTITION_SUBTYPE_APP_OTA_MIN = 16, ESP_PARTITION_SUBTYPE_APP_OTA_MAX = 32;
constexpr uint32_t sector = kSector, magic = 0x31444b58;
using VerifyTailOwner = bool (*)(const esp_partition_t *, const ManifestApp &);
uint32_t bank_bytes() { return sector; }
const esp_partition_t *display_storage(const esp_partition_t *slot) { return slot; }
uint32_t checksum(...) { return 0; } // Display CRC cases use the real implementation in test_local_app_display.
int esp_partition_read_raw(const esp_partition_t *p, uint32_t at, void *out, uint32_t n) {
    assert(p == &candidate && at + n <= p->size);
    std::memcpy(out, scratch.data() + p->address + at, n);
    return ESP_OK;
}
int esp_partition_read(const esp_partition_t *p, uint32_t at, void *out, uint32_t n) {
    return esp_partition_read_raw(p, at, out, n);
}
#include "tail.inc"
uint32_t required_space(const ManifestApp &app, const CardIcon *icon) {
    return icon || app.description[0] || app.publisher[0] ? 8192 : 0;
}
bool stage_icon(const esp_partition_t *storage, const ManifestApp &app, const uint8_t *nonce,
                const CardIcon &icon) {
    assert(state.table_committed && !state.registered && state.display_planned);
    assert(storage->address == candidate.address && storage->size == candidate.size);
    assert(!strcmp(storage->label, candidate.label) && !strcmp(app.id, state.pending.app_id));
    assert(!memcmp(nonce, state.pending.receipt_nonce, 16));
    if (fail_display_write) return false;
    staged_display = icon;
    return true;
}
bool save(const esp_partition_t *partition, const ManifestApp &app, const uint8_t *nonce,
          const CardIcon *icon, bool repair) {
    assert(partition == &candidate && state.app_verified && !state.registered && !repair);
    assert(!memcmp(nonce, state.pending.receipt_nonce, 16));
    if (fail_display_write) return false;
    if (no_display_space) return false;
    persisted_display = icon && icon->state == CardIcon::Available ? *icon : staged_display;
    persisted_version = app.version;
    state.display_saved = true;
    return true;
}
}
static bool remove_previous_layout(const PendingLayout &, bool &changed) {
    changed = state.cleanup_restarts;
    return true;
}

#define esp_partition_find_first find_partition
namespace app_nvs {
void seed(const esp_partition_t *, const ManifestNVS &, const char *, const char *, bool) { assert(false); }
}
const char *i18n_current_lang() { return "zh-CN"; }
const char *http_ui_theme() { return "light"; }
constexpr int ESP_IMAGE_VERIFY_SILENT = 0;
struct esp_image_metadata_t { uint32_t image_len; };
struct esp_partition_pos_t { uint32_t address, size; };
uint32_t verified_size = 0;
unsigned historical_hashes = 0;
int esp_image_verify(int, const esp_partition_pos_t *range, esp_image_metadata_t *image) {
    assert(range->address == candidate.address && range->size == candidate.size);
    image->image_len = verified_size;
    return verified_size ? ESP_OK : 1;
}
bool partition_image_digest(const esp_partition_t *p, uint32_t size, char *digest) {
    assert(p == &candidate && size > 0 && size <= p->size);
    ++historical_hashes;
    std::memset(digest, 'a', 64);
    digest[64] = 0;
    return true;
}
#include "production_install.inc"
#undef esp_partition_find_first

ManifestApp release(bool has_resource) {
    ManifestApp app{};
    std::strcpy(app.id, "counter");
    std::strcpy(app.version, "1.0.0");
    std::memset(app.sha256, 'a', 64);
    std::memset(app.app_sha256, 'a', 64);
    app.size = 0x80000;
    app.app_source_offset = 0x20000;
    app.app_image_size = 0x36b80;
    if (has_resource) {
        app.install_partition_count = 1;
        auto &data = app.install_partitions[0];
        std::strcpy(data.label, resource.label);
        std::strcpy(data.subtype, "spiffs");
        data.source_offset = 0x60000;
        data.copy_size = 0x1000;
        data.partition_size = resource.size;
    }
    return app;
}

void reset() {
    state.fault = Fault::None;
    staged_display = {};
    fail_display_write = no_display_space = false;
    state.requires_replacement = state.display_forgotten = false;
    state.table_committed = state.queued = state.registered = false;
    state.app_verified = state.resource_verified = false;
    state.receipt_pending = false;
    state.cleanup_restarts = state.app_committed = false;
    state.display_planned = state.display_saved = false;
    binding_user = 1;
    state.boots = state.boot_selections = state.aborts = state.receipts = 0;
    state.whole_package_reads = 0;
    state.cancelled = false;
    state.pending = {};
    physical_flash = 16u << 20;
    fixed[3].size = 0x1c0000;
}

bool install(AppManager &manager, const ManifestApp &app, const CardIcon *icon = nullptr) {
    state.queued = true;
    state.is_base = app.is_base;
    const InstallTask task{1, 2};
    const unsigned boots = state.boots;
    bool restart = false;
    const bool result = http_install_artifact(app, &manager, restart, nullptr, nullptr, &state.cancelled, false, &task,
                                              &state.app_committed, icon);
    assert(state.boots == boots);
    assert(!restart || result);
    if (restart) esp_restart();
    assert(install_cancel == nullptr);
    return result;
}

unsigned check_plan(bool resources, Fault fault) {
    reset();
    AppManager manager;
    const auto app = release(resources);
    state.fault = fault;
    state.cancelled = fails(Fault::CancelInitially);
    if (fault != Fault::None) {
        assert(!install(manager, app));
        assert(!state.registered && state.receipts == 0 && state.boots == 0);
        assert(bool(state.pending.app_id[0]) == (fault == Fault::TableWrite));
        switch (fault) {
        case Fault::SourceFetch:
        case Fault::PackageTransfer:
            assert(std::strcmp(install_error, kInstallDownloadFailed) == 0);
            break;
        case Fault::SourceTable:
        case Fault::DiagnosticData:
        case Fault::PackageHashSetup:
        case Fault::PackageHashUpdate:
        case Fault::PackageHashFinish:
            assert(std::strcmp(install_error, kInstallVerificationFailed) == 0);
            break;
        case Fault::MergedHash:
            assert(std::strcmp(install_error, kInstallChecksumMismatch) == 0);
            break;
        case Fault::CancelDuringVerification:
            assert(std::strcmp(install_error, "Installation cancelled") == 0);
            break;
        case Fault::RebindDuringVerification:
            assert(std::strcmp(install_error, "Registration changed. Cancel installation") == 0);
            binding_user = 1;
            break;
        default:
            break;
        }
        if (fault >= Fault::SourceFetch && fault <= Fault::RebindDuringVerification)
            assert(!state.boot_selections);
        if (fault == Fault::UncheckedTable) assert(!state.boot_selections);
        if (state.table_committed) {
            std::fprintf(stderr, "Planning failure %d changed the live table without durable handoff\n",
                         static_cast<int>(fault));
            return 1;
        }
        state.cancelled = false;
        state.fault = Fault::None;
    }
    assert(install(manager, app));
    assert(std::strcmp(install_error, kInstallDownloadFailed) == 0);
    assert(state.table_committed && state.pending.app_id[0] && state.queued);
    assert(state.boots == 1 && !state.registered && state.receipts == 0);
    const auto verified_reads = state.whole_package_reads;
    assert(install(manager, app));
    assert(state.whole_package_reads == verified_reads);
    assert(state.boots == 1 && state.registered && state.receipts == 1 && !state.queued);
    return 0;
}

void check_unchanged_layout_is_marked_before_write() {
    reset();
    AppManager manager;
    const auto app = release(true);
    assert(install(manager, app));
    state.pending.original_table_crc = state.pending.planned_table_crc;
    state.fault = Fault::BeginApp;
    assert(!install(manager, app));
    assert(state.pending.write_started && state.receipts == 0);
}

void check_committed_offline_recovery() {
    reset();
    AppManager manager;
    const auto app = release(true);
    assert(install(manager, app));
    http_recover_committed_install(&manager);
    assert(state.queued && !state.registered && state.receipts == 0);
    state.fault = Fault::ClearRequest;
    assert(!install(manager, app) && state.queued && state.registered && state.receipt_pending);
    state.fault = Fault::UncheckedTable;
    http_recover_committed_install(&manager);
    assert(state.queued && state.receipts == 0);
    state.fault = Fault::None;
    binding_user = 3;
    http_recover_committed_install(&manager);
    assert(state.registered && !state.queued && state.receipt_pending && state.receipts == 0);
    http_recover_committed_install(&manager);
    binding_user = 1;
    market_retry_install_receipt();
    assert(state.receipts == 1);
}

void check_resume(bool resources, Fault fault) {
    reset();
    AppManager manager;
    const auto app = release(resources);
    assert(install(manager, app));
    state.fault = fault;
    const unsigned initial_boot_selections = state.boot_selections;
    if (fails(Fault::TailErase)) scratch[candidate.address + candidate.size - 1] = 0x55;
    if (fails(Fault::ForeignPending)) std::strcpy(state.pending.release_version, "2.0.0");
    assert(!install(manager, app));
    assert(state.table_committed && state.boots == 1 && state.receipts == 0 && state.queued);
    assert(state.pending.app_id[0]);
    if (fault == Fault::UncheckedTable) assert(!state.app_verified && !state.resource_verified &&
                                               state.boot_selections == initial_boot_selections);
    assert(state.registered == (fails(Fault::ReturnToFactory) || fails(Fault::ReceiptPersistence) ||
                                fails(Fault::ClearRequest)));
    assert(state.receipt_pending == fails(Fault::ClearRequest));
    assert(state.aborts == (fails(Fault::StreamApp) || fails(Fault::AppHash) ? 1u : 0u));
    std::strcpy(state.pending.release_version, app.version);
    state.cancelled = false;
    state.fault = Fault::None;
    assert(install(manager, app));
    assert(state.boots == 1 && state.registered && state.receipts == 1 && !state.queued);
}

static void cache_power_cut(bool split) {
    reset();
    AppManager manager;
    const auto app = release(true);
    InstallPackageCache small(app, kPartitionTableOffset);
    if (split) {
        small.use_empty_slot(candidate.address);
        physical_flash = resource.address + resource.size + small.size;
    }
    std::fill(scratch.begin(), scratch.end(), 0x5a);
    fail_after_cache_writes = 4;
    try { install(manager, app); assert(false); } catch (const PowerCut&) {}
    const auto lease = state.pending;
    assert(lease.version == PendingLayout::Downloading && lease.cached_in_app_slot == split && !state.table_committed);
    fail_after_cache_writes = -1;
    fail_after_erases = split ? 1 : 0;
    http_recover_committed_install(&manager);
    assert(state.pending.version == PendingLayout::Downloading && !state.table_committed);
    fail_after_erases = -1;
    http_recover_committed_install(&manager);
    assert(!state.pending.app_id[0] && !state.registered && state.queued);
    const auto blank = [](uint32_t at, uint32_t size) {
        return std::all_of(scratch.begin()+at,scratch.begin()+at+size,[](auto b){return b==0xff;});
    };
    assert(blank(lease.cache_address,lease.cache_size));
    assert(scratch[lease.cache_address - 1] == 0x5a && scratch[lease.cache_address + lease.cache_size] == 0x5a);
    if (split) {
        assert(scratch[candidate.address] == 0x5a && blank(candidate.address + kSector,candidate.size - kSector));
        assert(scratch[resource.address] == 0x5a);
    }
    assert(install(manager, app));
    assert(install(manager, app));
    assert(blank(lease.cache_address,lease.cache_size) && state.receipts == 1);
}

void check_diagnostic_stream() {
    // Use the real hash callback with reads split in the middle of records,
    // at sector boundaries, and across both the table and the dump bytes.
    std::vector<uint8_t> data(0xd000, 0xff);
    esp_partition_info_t row{};
    row.magic = ESP_PARTITION_MAGIC;
    row.type = ESP_PARTITION_TYPE_DATA;
    row.subtype = ESP_PARTITION_SUBTYPE_DATA_COREDUMP;
    for (unsigned i = 0; i < 3; ++i) {
        row.pos = {0x9000u + i * 0x2000u, 0x1000};
        memcpy(data.data() + kPartitionTableOffset + i * sizeof(row), &row, sizeof(row));
    }
    data[0xa000] = data[0xc000] = 0x55;
    auto verify = [&](size_t step, size_t size) {
        HashOnly writer;
        writer.merged_size = size;
        for (size_t at = 0; at < size; at += step)
            if (!hash_only_write(data.data() + at, std::min(step, size - at), &writer)) return false;
        return true;
    };
    for (size_t step : {1u, 977u, 4096u, 0xd000u}) {
        assert(verify(step, data.size()));
        for (size_t dirty : {0x9000u, 0x9fffu, 0xbfffu}) {
            data[dirty] = 0;
            assert(verify(step, dirty));
            assert(!verify(step, dirty + 1));
            data[dirty] = 0xff;
        }
    }
}

static void check_file_preservation() {
    resource.subtype = ESP_PARTITION_SUBTYPE_DATA_FAT;
    for (bool local : {false, true}) {
        AppManager manager;
        auto app = release(true);
        auto &volume = app.install_partitions[0];
        strcpy(volume.subtype, "fat");
        const auto attempt = [&] {
            if (!local) return install(manager, app);
            state.queued = true;
            return local_install_artifact(app, &manager,
                [](uint32_t, uint8_t *, size_t, void *) { return true; }, nullptr, nullptr);
        };
        reset();
        retire_volume = true;
        assert(!attempt() && !strcmp(install_error, kInstallReplaceRequired));
        assert(!state.table_committed && !state.whole_package_reads && !state.pending.app_id[0]);
        retire_volume = false;
        volume.copy_size = 0;
        const auto before = resource_erases;
        state.resource_verified = true; // Existing user data must never enter the erase path.
        assert(attempt() && state.pending.preserved_data == 1 && !state.registered);
        state.fault = Fault::Registry;
        assert(!attempt() && !state.registered && state.pending.preserved_data == 1);
        state.fault = Fault::None;
        assert(attempt() && state.registered && !state.queued);
        assert(resource_erases == before);
    }
    resource.subtype = ESP_PARTITION_SUBTYPE_DATA_SPIFFS;
}

int main() {
    check_file_preservation();
    check_diagnostic_stream();
    {
        reset();
        AppManager manager;
        state.fault = Fault::DiagnosticData;
        const auto app = release(true);
        assert(!local_install_artifact(app, &manager,
            [](uint32_t, uint8_t *, size_t, void *) { return true; }, nullptr, nullptr, nullptr, false));
        assert(!strcmp(install_error, kInstallVerificationFailed));
        assert(!state.table_committed && !state.boot_selections && !state.registered);
    }
    // A catalog refresh may repair an old slot only with a full image match
    // and no queued install or recovery journal.
    {
        reset();
        state.table_committed = true;
        AppManager manager;
        auto app = release(false);
        InstalledAppRecord record{};
        record.valid = record.install_id[0] = 1;
        record.address = candidate.address;
        record.size = candidate.size;
        std::strcpy(record.id, app.id);
        std::strcpy(record.label, candidate.label);
        std::strcpy(record.version, app.version);
        auto at = scratch.begin() + candidate.address;
        std::fill_n(at, candidate.size, 0x77);
        const auto repair = [&]() { return http_reconcile_installed_tail(&manager, record, app); };
        verified_size = app.app_image_size;
        state.queued = true;
        assert(!repair());
        state.queued = false;
        state.pending.app_id[0] = 'x';
        assert(!repair());
        state.pending = {};
        record.version[0]='2';
        assert(!repair());
        record.version[0]='1';
        record.address += kSector;
        assert(!repair());
        record.address -= kSector;
        record.install_id[0] = 0;
        assert(!repair() && historical_hashes == 0);
        record.install_id[0] = 1;
        app.app_sha256[0]='b';
        assert(!repair());
        app.app_sha256[0]='a';
        verified_size = 0;
        assert(!repair());
        verified_size = app.app_image_size + 1;
        assert(!repair());
        assert(std::all_of(at, at+candidate.size, [](auto b) { return b == 0x77; }));
        verified_size = app.app_image_size;
        assert(repair() && historical_hashes == 4);
        const auto tail = at + (app.app_image_size + kSector - 1) / kSector * kSector;
        assert(std::all_of(at, tail, [](auto b) { return b == 0x77; }));
        assert(std::all_of(tail, at+candidate.size, [](auto b) { return b == 0xff; }));
        assert(repair() && historical_hashes == 4);
    }
    // Empty, reused and split-download slots all converge to an erased tail.
    for (int path = 0; path < 3; ++path) for (bool dirty : {false, true}) {
        reset();
        AppManager manager;
        const auto app = release(true);
        if (path == 2) {
            InstallPackageCache cache(app, kPartitionTableOffset);
            cache.use_empty_slot(candidate.address);
            physical_flash = resource.address + resource.size + cache.size;
        }
        auto first = scratch.begin() + candidate.address +
                     (app.app_image_size + kSector - 1) / kSector * kSector;
        const auto end = scratch.begin() + candidate.address + candidate.size;
        std::fill(first, end, dirty ? 0x5a : 0xff);
        const auto run = [&]() {
            if (path) return install(manager, app);
            state.queued = true;
            return local_install_artifact(app, &manager,
                [](uint32_t, uint8_t *, size_t, void *) { return true; }, nullptr, nullptr, nullptr, false);
        };
        assert(run() && state.table_committed && !state.registered);
        assert(state.pending.cached_in_app_slot == (path == 2));
        state.fault = Fault::TailErase;
        if (dirty) {
            assert(!run() && !state.registered && state.pending.app_id[0]);
            state.fault = Fault::None;
        }
        assert(run() && state.registered);
        assert(std::all_of(first, end, [](uint8_t b) { return b == 0xff; }));
    }
    // Refusing the replacement journal must leave the old program and its cache intact.
    for (bool lan : {false, true}) {
        reset();
        AppManager manager;
        const auto app = release(true);
        state.queued = state.requires_replacement = true;
        state.fault = Fault::SaveReplacement;
        bool reboot = false;
        InstallTask task{1, 2};
        auto start = scratch.begin() + candidate.address;
        std::fill_n(start, candidate.size, 0xa7);
        const bool ok = lan ? local_install_artifact(app, &manager,
            [](uint32_t, uint8_t *, size_t, void *) { return true; }, nullptr, nullptr, nullptr, true)
            : http_install_artifact(app, &manager, reboot, nullptr, nullptr, &state.cancelled, true, &task, nullptr, nullptr);
        assert(!ok && !state.registered && !state.table_committed && !reboot && !state.display_forgotten);
        assert(std::all_of(start, start + candidate.size, [](auto b) { return b == 0xa7; }));
    }
    cache_power_cut(false);
    cache_power_cut(true);
    unsigned failures = 0, cases = 0;
    for (bool use_app_slot : {false, true}) {
        reset();
        AppManager manager;
        auto app = release(false);
        app.is_base = true;
        if (use_app_slot) {
            InstallPackageCache package(app, kPartitionTableOffset);
            package.use_empty_slot(candidate.address);
            physical_flash = candidate.address + candidate.size + package.size;
        }
        assert(install(manager, app) && state.pending.cached_in_app_slot == use_app_slot);
        // The stub refuses to switch to the updated factory. Local verification must already be complete.
        assert(!install(manager, app) && state.app_verified && state.whole_package_reads == 1);
        ++cases;
    }
    {
        reset();
        AppManager manager;
        const auto app = release(true);
        InstallPackageCache package(app, kPartitionTableOffset);
        package.use_empty_slot(candidate.address);
        physical_flash = resource.address + resource.size + package.size - 1;
        assert(!install(manager, app) && state.whole_package_reads == 0 && !state.table_committed);
        assert(std::strcmp(install_error, "Not enough space. Remove app") == 0);
        ++physical_flash;
        DynamicPlan occupied;
        assert(build_dynamic_table(app, physical_flash, &occupied));
        occupied.previous_entries.push_back(occupied.app);
        InstallPackageCache replacement(app, kPartitionTableOffset);
        assert(!find_install_cache(occupied, candidate.address, physical_flash, replacement));

        scratch[candidate.address] = 0x42;
        state.fault = Fault::MergedHash;
        assert(!install(manager, app) && !state.table_committed && !state.pending.app_id[0]);
        assert(scratch[candidate.address] == 0x42);
        state.fault = Fault::None;
        const unsigned reads_before_retry = state.whole_package_reads;
        assert(install(manager, app) && state.pending.cached_in_app_slot &&
               state.pending.cache_address == resource.address + resource.size);
        auto wrong_image = app;
        wrong_image.app_sha256[0] = '0';
        assert(!install(manager, wrong_image) && !state.registered && scratch[candidate.address] == 0x42);
        assert(install(manager, app) && state.whole_package_reads == reads_before_retry + 1 && state.registered);
    }
    {
        reset();
        AppManager manager;
        const auto app = release(true);
        state.queued = true;
        state.requires_replacement = true;
        const auto upload = [&](bool confirmed) {
            return local_install_artifact(app, &manager,
                [](uint32_t, uint8_t *, size_t, void *) { return true; }, nullptr, nullptr, nullptr, confirmed);
        };
        assert(!upload(false) && !strcmp(install_error, kInstallReplaceRequired));
        assert(!state.table_committed && !state.pending.app_id[0] && !state.registered);
        assert(upload(true) && state.table_committed);
        assert(upload(true) && state.registered);
    }
    // Run both entry points against the same display store in both orders.
    // Simulate a reset between planning and committing each new version.
    for (bool upload_first : {false, true}) {
        persisted_version.clear();
        for (unsigned step = 0; step < 3; ++step) {
            reset();
            AppManager manager;
            ManifestApp app = release(true);
            snprintf(app.version, sizeof(app.version), "1.0.%u", step);
            CardIcon icon;
            icon.state = CardIcon::Available;
            icon.side = 48;
            icon.data.reset(new uint8_t[CardIcon::bytes(48)]{});
            icon.data[0] = uint8_t(step + 1);
            const bool upload = (step % 2 == 0) == upload_first;
            const auto attempt = [&](bool via_upload) {
                if (!via_upload) return install(manager, app, &icon);
                state.queued = true;
                return local_install_artifact(app, &manager,
                    [](uint32_t, uint8_t *, size_t, void *) { return true; }, nullptr, nullptr, &icon);
            };
            const auto previous = persisted_version;
            assert(attempt(upload) && state.display_planned && !state.registered);
            const auto pending = state.pending;
            assert(!attempt(!upload) && !state.registered && persisted_version == previous);
            assert(state.pending.install_user == pending.install_user &&
                   !memcmp(state.pending.receipt_nonce, pending.receipt_nonce, sizeof(pending.receipt_nonce)));
            assert(staged_display.data && staged_display.data[0] == step + 1);
            icon = {}; // Restart lost RAM and the second lookup omitted the bitmap.
            assert(attempt(upload) && state.registered && persisted_version == app.version);
            assert(persisted_display.state == CardIcon::Available && persisted_display.data[0] == step + 1);
        }
    }
    // Either failure to reserve display space or a failed write in either
    // phase must not require replacement, suppress a receipt or strand a job.
    for (bool upload : {false, true}) {
        for (unsigned fault = 1; fault <= 7; ++fault) {
            reset();
            AppManager manager;
            auto app = release(true);
            strcpy(app.description, "summary");
            CardIcon icon;
            icon.state = CardIcon::Available;
            icon.side = 48;
            icon.data.reset(new uint8_t[CardIcon::bytes(48)]{});
            no_display_space = fault & 1;
            auto run = [&] {
                if (!upload) return install(manager, app, &icon);
                state.queued = true;
                return local_install_artifact(app, &manager,
                    [](uint32_t, uint8_t *, size_t, void *) { return true; }, nullptr, nullptr, &icon);
            };
            fail_display_write = fault & 2;
            assert(run() && state.table_committed && !state.registered);
            assert(state.display_planned == !no_display_space);
            assert(bool(staged_display.data) == (!no_display_space && !fail_display_write));
            fail_display_write = fault & 4;
            assert(run() && state.registered && state.app_verified && state.resource_verified);
            assert(!state.queued && !state.pending.app_id[0] && state.receipts == unsigned(!upload));
        }
    }
    check_unchanged_layout_is_marked_before_write();
    check_committed_offline_recovery();
    {
        reset();
        AppManager manager;
        const auto app = release(true);
        CardIcon icon;
        icon.state = CardIcon::Missing;
        assert(install(manager, app, &icon) && state.boots == 1 && !state.app_committed);
        assert(state.display_planned && !state.display_saved);
        state.cleanup_restarts = true;
        assert(install(manager, app, &icon) && state.boots == 2 && state.app_committed);
        assert(state.display_saved);
    }
    {
        PendingLayout pending{};
        InstalledAppRecord previous{};
        pending.address = previous.address = candidate.address;
        strcpy(pending.release_version, "1.0.0");strcpy(previous.version, "1.0.0");
        strcpy(pending.app_label, candidate.label);strcpy(previous.label, candidate.label);
        assert(!install_matches_registry(pending, &previous));
        pending.receipt_nonce[0] = 7;previous.install_id[0] = 4;
        assert(!install_matches_registry(pending, &previous));
        memcpy(previous.install_id, pending.receipt_nonce, sizeof(previous.install_id));
        assert(install_matches_registry(pending, &previous));
    }
    reset();
    {
        AppManager manager;
        const auto app = release(true);
        assert(install(manager, app));
        binding_user = 3;
        assert(!install(manager, app) && state.queued && state.pending.install_user == 1);
        assert(!state.app_verified && !state.registered && !state.receipts);
    }
    for (bool resources : {false, true}) {
        for (int fault = static_cast<int>(Fault::None); fault <= static_cast<int>(Fault::SaveLayout); ++fault) {
            failures += check_plan(resources, static_cast<Fault>(fault));
            ++cases;
        }
        for (int index = static_cast<int>(Fault::MissingApp); index <= static_cast<int>(Fault::ForeignPending); ++index) {
            const auto fault = static_cast<Fault>(index);
            if (!resources && fault >= Fault::MissingResource && fault <= Fault::CancelAtEnd) continue;
            check_resume(resources, fault);
            ++cases;
        }
        check_resume(resources, Fault::UncheckedTable);
        ++cases;
    }
    std::printf("%u/%u two-phase install and retry scenarios passed\n", cases - failures, cases);
    return failures ? 1 : 0;
}
