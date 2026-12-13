#pragma once

/*
 * Base 的最小 OTA 管理器。
 * 动态改表不具备掉电原子性，损坏由 Web Serial full.bin 全量恢复。
 * 不维护 App 回滚状态机；只使用官方写入 API 和 esp_ota_end() 镜像校验。
 */
#include <stddef.h>
#include <stdint.h>
#include <mutex>
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "psa/crypto.h"
#include "manifest_parser.h"
#include "AppRegistry.hpp"
#include "InstallTask.hpp"


struct PendingLayout {
    // Keep the v3 payload size so pre-existing staged installs can finish.
    enum : uint32_t { Staged = 3, Downloading = 4, Removing = 5, Replacing = 6 };
    uint32_t version = Staged;
    char app_id[64] = {};
    char release_version[32] = {};
    char artifact_sha256[65] = {};
    char app_label[16] = {};
    uint8_t subtype = 0;
    uint8_t data_count = 0;
    uint16_t preserved_nvs = 0; // Bits correspond to data_labels in the new layout.
    uint32_t address = 0;
    uint32_t size = 0;
    char data_labels[MANIFEST_MAX_INSTALL_PARTITIONS][16] = {};
    char previous_label[16] = {};
    uint8_t previous_data_count = 0;
    uint8_t write_started = 0;
    char previous_data_labels[MANIFEST_MAX_INSTALL_PARTITIONS][16] = {};
    uint32_t planned_table_crc = 0;
    uint32_t original_table_crc = 0;
    uint32_t cache_address = 0;
    uint32_t cache_size = 0;
    uint8_t cached_in_app_slot = 0;
    // Uses the existing alignment padding so the next Launcher can reclaim this layout.
    uint8_t transition_cleanup_proof[3] = {};
    uint64_t install_user = 0;
    uint64_t install_device = 0;
    uint8_t receipt_nonce[32] = {};
};
static_assert(offsetof(PendingLayout, install_user) ==
              (offsetof(PendingLayout, cached_in_app_slot) + alignof(uint64_t)) /
                  alignof(uint64_t) * alignof(uint64_t));

class AppManager {
public:
    AppManager();
    ~AppManager();
    AppManager(const AppManager&) = delete;
    AppManager& operator=(const AppManager&) = delete;

    bool running_from_factory() const;
    bool queue_install(const ManifestApp &app, const InstallTask &task);
    bool take_pending_install(ManifestApp *app, InstallTask *task = nullptr, bool *absent = nullptr);
    bool set_install_phase(InstallPhase phase);
    bool save_pending_layout(const PendingLayout &layout);
    bool load_pending_layout(PendingLayout *layout, bool *absent = nullptr) const;
    bool clear_pending_layout();
    bool cancellation_requested(bool *read_ok = nullptr) const;
    bool release_committed_manifest();
    bool clear_install_request(bool committed = false);

    bool begin_write(const esp_partition_t *target, size_t expected_size);
    bool write_chunk(const uint8_t *data, size_t len);
    bool finish_write(const char *expected_sha256_hex = nullptr);
    void abort_write();

    void switch_to_factory();

    const esp_partition_t *find_app_partition(const char *label) const;
    bool switch_to_app(const char *label, const char *remember_id = nullptr);
    bool app_startable(const char *label) const;
    bool record_install(const ManifestApp &manifest, const char *label, uint8_t subtype,
                        uint32_t address, uint32_t size, const char *const *data_labels,
                        size_t data_count, const uint8_t *install_id);

private:
    std::mutex install_phase_mutex_;
    const esp_partition_t *factory_partition() const;
    bool image_header_ok(const esp_partition_t *partition) const;
    void clear_sha_context();

    esp_ota_handle_t ota_handle_ = 0;
    bool ota_active_ = false;
    size_t write_offset_ = 0;
    size_t expected_size_ = 0;
    psa_hash_operation_t sha_ctx_ = PSA_HASH_OPERATION_INIT;
    bool sha_active_ = false;
};
