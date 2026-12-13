#pragma once

#include <stddef.h>
#include <stdint.h>

#include "manifest_parser.h"
#include "card_icon.hpp"

/*
 * Base 的安装注册表只保存“布局事实”，不保存任何可执行内容。
 * 它用于把云端的 app_id/version 映射到动态分区表中的 OTA 分区。
 * 内存容量固定。NVS 保存单份原子登记，紧凑格式省略定长字段的空字节。
 */
constexpr uint32_t XIAOKE_APP_REGISTRY_VERSION = 4;
/* 数量上限对齐 IDF 的 16 个 OTA subtype。 */
constexpr size_t XIAOKE_MAX_INSTALLED_APPS = 16;

struct InstalledAppRecord {
  uint8_t valid = 0;
  uint8_t subtype = 0;
  uint16_t reserved = 0;
  uint32_t address = 0;
  uint32_t size = 0;
  char id[64] = {};
  char version[32] = {};
  char name[64] = {};
  char label[16] = {};
  uint8_t data_count = 0;
  char data_labels[MANIFEST_MAX_INSTALL_PARTITIONS][16] = {};
  char source_app_label[16] = {};
  char source_labels[MANIFEST_MAX_INSTALL_PARTITIONS][16] = {};
  uint8_t install_id[16] = {};
};

struct AppRegistry {
  uint32_t version = XIAOKE_APP_REGISTRY_VERSION;
  uint32_t count = 0;
  InstalledAppRecord apps[XIAOKE_MAX_INSTALLED_APPS] = {};
};

bool app_registry_load(AppRegistry *registry);
bool app_registry_save(const AppRegistry &registry);
bool app_registry_remove(const char *app_id);
bool app_registry_forget_display(const char *label);
bool app_registry_upsert(const ManifestApp &manifest, const char *label,
                         uint8_t subtype, uint32_t address, uint32_t size,
                         const char *const *data_labels, size_t data_count,
                         const uint8_t *install_id, const CardIcon *icon = nullptr);
const InstalledAppRecord *app_registry_find(const AppRegistry &registry,
                                            const char *app_id);

// Display metadata is separate from partition ownership facts.
bool app_registry_summary(const InstalledAppRecord &app, char *out,
                          size_t capacity, char *publisher = nullptr,
                          size_t publisher_capacity = 0);

struct InstalledDisplay {
  char description[128]{}, publisher[64]{};
  CardIcon icon;
};
// Reconcile redundant NVS copies only during the initial load, before any writer starts.
void app_registry_display(const InstalledAppRecord &app, InstalledDisplay &out, bool reconcile = false);
bool app_registry_save_display(const InstalledAppRecord &app, const char *description,
                               const char *publisher, const CardIcon *icon,
                               uint32_t verified_image_size = 0);

bool app_registry_last_id(char *out, size_t capacity);
