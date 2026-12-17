#include "AppManager.hpp"
#include "NativeBoot.hpp"
#include "CoreUpdate.hpp"
#include "config.h"
#include "board.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs.h"
#include "NvsCacheBudget.hpp"
#include <cstring>
#include <algorithm>
#include <strings.h>
#include <new>

static const char *TAG = "xiaoke_ota";

namespace {
void digest_to_hex(const uint8_t digest[32], char out[65]) {
    static constexpr char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < 32; ++i) { out[i * 2] = hex[digest[i] >> 4]; out[i * 2 + 1] = hex[digest[i] & 0xf]; }
    out[64] = 0;
}
bool terminated(const char *s, size_t n) { return s && memchr(s, 0, n) != nullptr; }

// Removing an app must still be possible when the install journal barely fits.
struct RemovalRecord {
    uint32_t version = PendingLayout::Removing;
    char id[sizeof(InstalledAppRecord::id)]{};
    char label[sizeof(InstalledAppRecord::label)]{};
    uint32_t address, size;
    uint8_t install_id[sizeof(InstalledAppRecord::install_id)]{};
};
struct PendingInstall {
    ManifestApp app;
    InstallTask task;

    bool matches(const ManifestApp &incoming, const InstallTask &owner) const {
        return same_install_request(incoming, app) &&
               same_install_owner(&owner, task.user, task.device);
    }
};
static_assert(offsetof(ManifestApp, install_partition_count) ==
              (offsetof(ManifestApp, app_sha256) + sizeof(ManifestApp::app_sha256) + alignof(int) - 1) / alignof(int) * alignof(int),
              "Pending install layout must stay compatible with stored manifests");
}

AppManager::AppManager() { (void)psa_crypto_init(); }
AppManager::~AppManager() {
    if (ota_active_) (void)esp_ota_abort(ota_handle_);
    clear_sha_context();
}

const esp_partition_t *AppManager::find_app_partition(const char *label) const {
    if (!label || !label[0]) return nullptr;
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, label);
}
const esp_partition_t *AppManager::factory_partition() const {
    const auto *p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, FACTORY_PARTITION_NAME);
    return p ? p : esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
}
bool AppManager::running_from_factory() const {
    const auto *p = esp_ota_get_running_partition();
    return p && p->subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY;
}
bool AppManager::image_header_ok(const esp_partition_t *p) const {
    uint8_t magic = 0;
    return p && esp_partition_read(p, 0, &magic, 1) == ESP_OK && magic == 0xe9;
}

void AppManager::clear_sha_context() { if (sha_active_) { (void)psa_hash_abort(&sha_ctx_); sha_active_ = false; } }

bool AppManager::begin_write(const esp_partition_t *target, size_t expected_size) {
    if (ota_active_ || !running_from_factory()) return false;
    const auto *p = target;
    if (!p || p->type != ESP_PARTITION_TYPE_APP || p->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
        p->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX || expected_size == 0 || expected_size > p->size) return false;
    const esp_err_t err = esp_ota_begin(p, expected_size, &ota_handle_);
    if (err != ESP_OK) { ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err)); ota_handle_ = 0; return false; }
    clear_sha_context();
    if (psa_hash_setup(&sha_ctx_, PSA_ALG_SHA_256) != PSA_SUCCESS) { (void)esp_ota_abort(ota_handle_); ota_handle_ = 0; return false; }
    sha_active_ = true; ota_active_ = true; write_offset_ = 0; expected_size_ = expected_size;
    return true;
}

bool AppManager::write_chunk(const uint8_t *data, size_t len) {
    /* 用减法比较避免 write_offset_ + len 在攻击性输入下发生 size_t 溢出。 */
    if (!ota_active_ || !sha_active_ || !data || !len || write_offset_ > expected_size_ ||
        len > expected_size_ - write_offset_) return false;
    if (esp_ota_write(ota_handle_, data, len) != ESP_OK || psa_hash_update(&sha_ctx_, data, len) != PSA_SUCCESS) return false;
    write_offset_ += len; return true;
}

void AppManager::abort_write() {
    if (ota_active_) { (void)esp_ota_abort(ota_handle_); ota_active_ = false; ota_handle_ = 0; }
    clear_sha_context();
}

bool AppManager::finish_write(const char *expected_sha256_hex) {
    if (!ota_active_ || !sha_active_ || write_offset_ != expected_size_) { abort_write(); return false; }
    uint8_t digest[32] = {}; size_t hash_size = 0;
    if (psa_hash_finish(&sha_ctx_, digest, sizeof(digest), &hash_size) != PSA_SUCCESS || hash_size != sizeof(digest)) { abort_write(); return false; }
    char actual[65] = {}; digest_to_hex(digest, actual); sha_active_ = false;
    if (expected_sha256_hex && strcasecmp(actual, expected_sha256_hex) != 0) { abort_write(); return false; }
    const esp_err_t end = esp_ota_end(ota_handle_); ota_active_ = false; ota_handle_ = 0;
    if (end != ESP_OK) { ESP_LOGE(TAG, "esp_ota_end validation failed: %s", esp_err_to_name(end)); return false; }
    ESP_LOGI(TAG, "validated app size=%u sha256=%s", static_cast<unsigned>(write_offset_), actual);
    return true;
}

bool AppManager::app_startable(const char *label) const {
    const auto *p = find_app_partition(label);
    if (!p || p->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN || p->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX || !image_header_ok(p)) return false;
    PendingLayout pending{};
    // 更新中断时旧注册项仍可能存在，不能启动只有镜像头完整的半成品。
    bool absent;
    return load_pending_layout(&pending, &absent) ? strcmp(pending.app_label, label) != 0 : absent;
}

bool AppManager::switch_to_app(const char *label, const char *remember_id) {
    PendingLayout pending{};
    bool absent;
    if (!app_startable(label) || core_update_active() || load_pending_layout(&pending, &absent) || !absent) return false;
    auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry);
    if (!running_from_factory() || !registry || !app_registry_load(registry.get())) return false;
    const InstalledAppRecord *record = nullptr;
    for (size_t i = 0; i < registry->count; ++i) {
        if (!strcmp(registry->apps[i].label, label)) record = &registry->apps[i];
    }
    const auto *factory = factory_partition();
    if (!record || !factory || esp_ota_set_boot_partition(factory) != ESP_OK) return false;
    nvs_handle_t remembered;
    if (remember_id && remember_id[0] && nvs_open("xiaoke_ui", NVS_READWRITE_PURGE, &remembered) == ESP_OK) {
        if (nvs_set_blob(remembered, "last_app_id", remember_id, strlen(remember_id) + 1) == ESP_OK)
            (void)nvs_commit(remembered);
        nvs_close(remembered);
    }
    return native_boot::launch(*record);
}
void AppManager::switch_to_factory() {
    const auto *p = factory_partition(); if (p && esp_ota_set_boot_partition(p) == ESP_OK) esp_restart();
}
bool AppManager::record_install(const ManifestApp &manifest, const char *label, uint8_t subtype,
                                uint32_t address, uint32_t size, const char *const *data_labels,
                                size_t data_count, const uint8_t *install_id, const CardIcon *icon) {
    return app_registry_upsert(manifest, label, subtype, address, size, data_labels, data_count, install_id, icon);
}

bool AppManager::queue_install(const ManifestApp &app, const InstallTask &task) {
    std::lock_guard<std::mutex> lock(install_phase_mutex_);
    PendingLayout layout{};
    bool absent;
    if (load_pending_layout(&layout, &absent)) {
        if (layout.version == PendingLayout::Removing ||
            !same_install_release(app, layout.app_id, layout.release_version, layout.artifact_sha256) ||
            (!app.is_base && !same_install_owner(&task, layout.install_user, layout.install_device))) return false;
    } else if (!absent) return false;
    bool phase_read;
    const bool cancelling = cancellation_requested(&phase_read);
    if (!phase_read || (cancelling && task.phase != InstallPhase::Cancelling)) return false;
    auto *record = new (std::nothrow) PendingInstall{};
    if (!record) return false;
    nvs_handle_t h = 0;
    auto err = nvs_open("xiaoke_handoff", NVS_READWRITE_PURGE, &h);
    if (err == ESP_OK) {
        // A request may already own the queue before its partition plan exists.
        size_t size = sizeof(*record);
        err = nvs_get_blob(h, "pending_v3", record, &size);
        const bool same_request = err == ESP_OK && size == sizeof(*record) && record->matches(app, task);
        if (err != ESP_ERR_NVS_NOT_FOUND && !same_request) {
            nvs_close(h);
            delete record;
            return false;
        }
        record->app = app;
        record->task = task;
        err = nvs_cache::write_required(h, "pending_v3", record, sizeof(*record));
        if (err == ESP_OK) err = nvs_cache::with_cache_reclaim(
            [&] { return nvs_set_u8(h, "install_phase", uint8_t(task.phase)); });
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
    }
    delete record;
    return err == ESP_OK;
}
bool AppManager::take_pending_install(ManifestApp *app, InstallTask *task, bool *absent) {
    if (absent) *absent = false;
    if (!app || !running_from_factory()) return false;
    auto *record = new (std::nothrow) PendingInstall{};
    if (!record) return false;
    nvs_handle_t h = 0;
    const auto opened = nvs_open("xiaoke_handoff", NVS_READONLY, &h);
    if (opened != ESP_OK) {
        if (absent) *absent = opened == ESP_ERR_NVS_NOT_FOUND;
        delete record;
        return false;
    }
    size_t size = sizeof(*record);
    auto get = nvs_get_blob(h, "pending_v3", record, &size);
    if (absent) *absent = get == ESP_ERR_NVS_NOT_FOUND;
    bool valid = get == ESP_OK && size == sizeof(*record) &&
                       record->task.phase <= InstallPhase::ShareSettings;
    if (valid) {
        *app = record->app;
        if (task) {
            *task = record->task;
            if (!task->has_share_choice()) task->settings_share = 0;
            uint8_t phase;
            const auto read = nvs_get_u8(h, "install_phase", &phase);
            if (read == ESP_OK && phase <= uint8_t(InstallPhase::ShareSettings))
                task->phase = InstallPhase(phase);
            else if (read != ESP_ERR_NVS_NOT_FOUND)
                valid = false;
        }
    }
    nvs_close(h);
    delete record;
    if (!valid) return false;
    if (manifest_validate_artifact(app, UINT32_MAX, Board::GetInstance().name(),
                                   CONFIG_IDF_TARGET, XIAOKE_LAYOUT_ID)) return true;
    // Voice and cached results can supply only a release reference. It is
    // resolved through the authenticated Hub before the installer uses it.
    return terminated(app->id, sizeof(app->id)) && app->id[0] &&
        terminated(app->version, sizeof(app->version)) && app->version[0] &&
        terminated(app->name, sizeof(app->name)) &&
        terminated(app->board, sizeof(app->board)) &&
        !strcmp(app->board, Board::GetInstance().name()) &&
        terminated(app->sha256, sizeof(app->sha256)) && strlen(app->sha256) == 64 &&
        strspn(app->sha256, "0123456789abcdefABCDEF") == 64;
}

bool AppManager::cancellation_requested(bool *read_ok) const {
    nvs_handle_t h;
    const auto opened = nvs_open("xiaoke_handoff", NVS_READONLY, &h);
    if (read_ok) *read_ok = opened == ESP_ERR_NVS_NOT_FOUND;
    if (opened != ESP_OK) return false;
    uint8_t phase;
    const auto result = nvs_get_u8(h, "install_phase", &phase);
    nvs_close(h);
    if (read_ok) *read_ok = (result == ESP_OK && phase <= uint8_t(InstallPhase::ShareSettings)) ||
                            result == ESP_ERR_NVS_NOT_FOUND;
    return result == ESP_OK && phase == uint8_t(InstallPhase::Cancelling);
}

bool AppManager::set_install_phase(InstallPhase phase) {
    std::lock_guard<std::mutex> lock(install_phase_mutex_);
    nvs_handle_t h = 0;
    if (nvs_open("xiaoke_handoff", NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
    uint8_t current;
    const auto read = nvs_get_u8(h, "install_phase", &current);
    if (read != ESP_OK && read != ESP_ERR_NVS_NOT_FOUND) {
        nvs_close(h);
        return false;
    }
    const bool cancelling = read == ESP_OK && current == uint8_t(InstallPhase::Cancelling);
    auto err = !cancelling || phase == InstallPhase::Cancelling
        ? nvs_cache::with_cache_reclaim([&] { return nvs_set_u8(h, "install_phase", uint8_t(phase)); }) : ESP_FAIL;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

bool AppManager::save_pending_layout(const PendingLayout &layout)
{
    if (!layout.app_id[0] || !layout.app_label[0]) return false;
    if (layout.version != PendingLayout::Removing && (
        (layout.version != PendingLayout::Staged && layout.version != PendingLayout::Downloading && layout.version != PendingLayout::Replacing) ||
        bool(layout.install_user) != bool(layout.install_device) ||
        !terminated(layout.release_version, sizeof(layout.release_version)) || !layout.release_version[0] ||
        !terminated(layout.artifact_sha256, sizeof(layout.artifact_sha256)) || strlen(layout.artifact_sha256) != 64 ||
        layout.data_count > MANIFEST_MAX_INSTALL_PARTITIONS || (layout.preserved_data >> layout.data_count))) return false;
    nvs_handle_t h = 0;
    if (nvs_open("xiaoke_handoff", NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
    esp_err_t err;
    if (layout.version == PendingLayout::Removing) {
        RemovalRecord record{};
        memcpy(record.id, layout.app_id, sizeof(record.id));
        memcpy(record.label, layout.app_label, sizeof(record.label));
        record.address = layout.address;
        record.size = layout.size;
        memcpy(record.install_id, layout.receipt_nonce, sizeof(record.install_id));
        err = nvs_cache::write_required(h, "layout_v3", &record, sizeof(record));
    } else {
        err = nvs_cache::write_required(h, "layout_v3", &layout, sizeof(layout));
    }
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

bool AppManager::load_pending_layout(PendingLayout *layout, bool *absent) const
{
    if (absent) *absent = false;
    if (!layout) return false;
    *layout = PendingLayout{};
    nvs_handle_t h = 0;
    const esp_err_t opened = nvs_open("xiaoke_handoff", NVS_READONLY, &h);
    if (opened != ESP_OK) {
        if (absent) *absent = opened == ESP_ERR_NVS_NOT_FOUND;
        return false;
    }
    size_t size = sizeof(*layout);
    const esp_err_t err = nvs_get_blob(h, "layout_v3", layout, &size);
    nvs_close(h);
    if (absent) *absent = err == ESP_ERR_NVS_NOT_FOUND;
    if (err != ESP_OK) return false;
    if (size == sizeof(RemovalRecord) && layout->version == PendingLayout::Removing) {
        RemovalRecord record;
        memcpy(&record, static_cast<const void *>(layout), sizeof(record));
        if (!terminated(record.id, sizeof(record.id)) || !record.id[0] ||
            !terminated(record.label, sizeof(record.label)) || !record.label[0] || !record.size) return false;
        *layout = PendingLayout{};
        layout->version = PendingLayout::Removing;
        memcpy(layout->app_id, record.id, sizeof(record.id));
        memcpy(layout->app_label, record.label, sizeof(record.label));
        layout->address = record.address;
        layout->size = record.size;
        memcpy(layout->receipt_nonce, record.install_id, sizeof(record.install_id));
        return true;
    }
    if (size != sizeof(*layout) || layout->cached_in_app_slot > 1 || layout->write_started > 1) return false;
    if ((layout->version != PendingLayout::Staged && layout->version != PendingLayout::Downloading && layout->version != PendingLayout::Replacing) || bool(layout->install_user) != bool(layout->install_device) ||
        !terminated(layout->app_id, sizeof(layout->app_id)) || !layout->app_id[0] ||
        !terminated(layout->app_label, sizeof(layout->app_label)) || !layout->app_label[0] ||
        !terminated(layout->release_version, sizeof(layout->release_version)) || !layout->release_version[0] ||
        !terminated(layout->artifact_sha256, sizeof(layout->artifact_sha256)) || strlen(layout->artifact_sha256) != 64 ||
        layout->data_count > MANIFEST_MAX_INSTALL_PARTITIONS || (layout->preserved_data >> layout->data_count) ||
        layout->previous_data_count > MANIFEST_MAX_INSTALL_PARTITIONS ||
        !terminated(layout->previous_label, sizeof(layout->previous_label)) ||
        layout->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN || layout->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX) return false;
    for (size_t i = 0; i < layout->data_count; ++i)
        if (!terminated(layout->data_labels[i], sizeof(layout->data_labels[i])) || !layout->data_labels[i][0]) return false;
    for (size_t i = 0; i < layout->previous_data_count; ++i)
        if (!terminated(layout->previous_data_labels[i], sizeof(layout->previous_data_labels[i])) ||
            !layout->previous_data_labels[i][0]) return false;
    return true;
}

bool AppManager::clear_pending_layout()
{
    nvs_handle_t h;
    if (nvs_open("xiaoke_handoff", NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
    auto err = nvs_erase_key(h, "layout_v3");
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

bool AppManager::release_committed_manifest()
{
    // Called after registry/partition commit. layout_v3 still owns everything
    // needed for offline receipt recovery if power fails before the next write.
    std::lock_guard<std::mutex> lock(install_phase_mutex_);
    nvs_handle_t h;
    if (nvs_open("xiaoke_handoff", NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
    auto err = nvs_erase_key(h, "pending_v3");
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK || err == ESP_ERR_NVS_NOT_FOUND;
}

bool AppManager::clear_install_request(bool committed)
{
    std::lock_guard<std::mutex> lock(install_phase_mutex_);
    nvs_handle_t h = 0;
    if (nvs_open("xiaoke_handoff", NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
    esp_err_t result = nvs_purge_all(h);
    // After commit, keep the layout (transaction ID and receipt) until every
    // other key is gone. Recovery can repeat this sequence after any reset.
    const char *keys[] = {committed ? "pending_v3" : "layout_v3",
                          committed ? "install_phase" : "pending_v3",
                          committed ? "layout_v3" : "install_phase"};
    for (const char *key : keys) {
        if (result != ESP_OK) break;
        const esp_err_t err = nvs_erase_key(h, key);
        if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
            result = err;
            break;
        }
    }
    if (result == ESP_OK) result = nvs_commit(h);
    nvs_close(h);
    return result == ESP_OK;
}

