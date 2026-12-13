#include "AppRegistry.hpp"
#include "RegistryStorage.hpp"
#include "LocalAppDisplay.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

#include "esp_partition.h"
#include "nvs.h"
#include "NvsCacheBudget.hpp"

namespace {
constexpr char kNamespace[] = "xiaoke_apps";
// All current compact records share this NVS key.
constexpr char kKey[] = "registry_v2";

bool terminated(const char *value, size_t capacity) {
  return value && memchr(value, 0, capacity) != nullptr;
}

bool dynamic_label(const char *label, size_t capacity) {
  if (!terminated(label, capacity) || !label[0])
    return false;
  for (const char *fixed : {"nvs", "otadata", "phy_init", "factory"})
    if (!strcmp(label, fixed))
      return false;
  return true;
}

bool valid_registry(const AppRegistry &registry) {
  if (registry.version != XIAOKE_APP_REGISTRY_VERSION ||
      registry.count > XIAOKE_MAX_INSTALLED_APPS)
    return false;
  // Recovery geometry is a runtime fact across exact board profiles.
  // Installed data can never move a protected factory boundary.
  const auto *factory = esp_partition_find_first(
      ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
  if (!factory || factory->address != 0x20000 || factory->size < 0x100000 ||
      (factory->size & 0xffff) || factory->size > UINT32_MAX - factory->address)
    return false;
  const uint32_t pool_begin = factory->address + factory->size;
  for (size_t i = 0; i < registry.count; ++i) {
    const auto &app = registry.apps[i];
    if (!app.valid || !terminated(app.id, sizeof(app.id)) || !app.id[0] ||
        !terminated(app.version, sizeof(app.version)) ||
        !terminated(app.name, sizeof(app.name)) ||
        !dynamic_label(app.label, sizeof(app.label)) ||
        app.subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
        app.subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX ||
        app.address < pool_begin || (app.address & 0xffff) || !app.size ||
        (app.size & 0xfff) || app.size > UINT32_MAX - app.address ||
        app.data_count > MANIFEST_MAX_INSTALL_PARTITIONS)
      return false;
    for (size_t j = 0; j < app.data_count; ++j) {
      if (!dynamic_label(app.data_labels[j], sizeof(app.data_labels[j])) ||
          !strcmp(app.data_labels[j], app.label))
        return false;
      for (size_t k = 0; k < j; ++k)
        if (!strcmp(app.data_labels[j], app.data_labels[k]))
          return false;
    }
    for (size_t j = 0; j < i; ++j) {
      const auto &other = registry.apps[j];
      if (!strcmp(app.id, other.id) || !strcmp(app.label, other.label))
        return false;
      for (size_t k = 0; k < other.data_count; ++k) {
        if (!strcmp(app.label, other.data_labels[k]))
          return false;
        for (size_t n = 0; n < app.data_count; ++n)
          if (!strcmp(app.data_labels[n], other.data_labels[k]))
            return false;
      }
      for (size_t k = 0; k < app.data_count; ++k)
        if (!strcmp(app.data_labels[k], other.label))
          return false;
    }
  }
  return true;
}
} // namespace

bool app_registry_load(AppRegistry *registry) {
  if (!registry)
    return false;
  *registry = AppRegistry{};
  nvs_handle_t handle = 0;
  const esp_err_t opened = nvs_open(kNamespace, NVS_READONLY, &handle);
  if (opened == ESP_ERR_NVS_NOT_FOUND)
    return true;
  if (opened != ESP_OK)
    return false;
  std::unique_ptr<uint8_t[]> encoded(new (std::nothrow) uint8_t[sizeof(*registry)]);
  if (!encoded) {
    nvs_close(handle);
    return false;
  }
  size_t size = sizeof(*registry);
  esp_err_t err = nvs_get_blob(handle, kKey, encoded.get(), &size);
  nvs_close(handle);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    *registry = AppRegistry{};
    return true;
  }
  if (err != ESP_OK || size > sizeof(*registry) ||
      !registry_storage::decode(encoded.get(), size, *registry) || !valid_registry(*registry)) {
    printf("[app_registry] load error=%d bytes=%u count=%u version=%u\n",
           int(err), unsigned(size), unsigned(registry->count),
           unsigned(registry->version));
    *registry = AppRegistry{};
    return false;
  }
  // label 是持久身份，OTA subtype 在删除/安装后可被连续重排。
  // 使用重启后 IDF 加载的表刷新编号，不把旧编号当成当前启动事实。
  for (size_t i = 0; i < registry->count; ++i) {
    auto &app = registry->apps[i];
    const auto *partition = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, app.label);
    if (partition && partition->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MIN &&
        partition->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MAX) {
      app.subtype = partition->subtype;
      // 保留登记时的地址/容量作为一致性凭据；不能用当前表悄悄覆盖，
      // 否则错误的 label 指向会被包装成合法旧 App，更新时可能擦错槽。
    }
  }
  return true;
}

bool app_registry_save(const AppRegistry &registry) {
  if (!valid_registry(registry)) {
    printf("[app_registry] invalid record count=%u\n",
           unsigned(registry.count));
    return false;
  }
  std::unique_ptr<uint8_t[]> encoded(new (std::nothrow) uint8_t[sizeof(registry)]);
  if (!encoded) return false;
  const size_t bytes = registry_storage::encode(registry, encoded.get(), sizeof(registry));
  if (!bytes) return false;
  nvs_handle_t handle = 0;
  if (nvs_open(kNamespace, NVS_READWRITE_PURGE, &handle) != ESP_OK)
    return false;
  esp_err_t err = nvs_purge_all(handle);
  if (err == ESP_OK) err = nvs_cache::write_required(handle, kKey, encoded.get(), bytes);
  if (err == ESP_OK)
    err = nvs_commit(handle);
  nvs_close(handle);
  if (err != ESP_OK) {
    printf("[app_registry] persist error=%d bytes=%u\n", int(err),
           unsigned(bytes));
  }
  return err == ESP_OK;
}

const InstalledAppRecord *app_registry_find(const AppRegistry &registry,
                                            const char *app_id) {
  if (!app_id || !app_id[0])
    return nullptr;
  for (size_t i = 0; i < registry.count; ++i) {
    if (registry.apps[i].valid &&
        strncmp(registry.apps[i].id, app_id, sizeof(registry.apps[i].id)) == 0)
      return &registry.apps[i];
  }
  return nullptr;
}

bool app_registry_forget_display(const char *label) {
  if (!dynamic_label(label, sizeof(InstalledAppRecord::label))) return false;
  nvs_handle_t h;
  auto err = nvs_open(nvs_cache::display_namespace, NVS_READONLY, &h);
  if (err == ESP_ERR_NVS_NOT_FOUND) return true;
  if (err != ESP_OK) return false;
  nvs_close(h);
  if (nvs_open(nvs_cache::display_namespace, NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
  err = nvs_erase_key(h, label);
  if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
  if (err == ESP_OK) err = nvs_purge_all(h);
  if (err == ESP_OK) err = nvs_commit(h);
  nvs_close(h);
  return err == ESP_OK;
}

static bool forget_last_app(const char *id) {
  nvs_handle_t h;
  auto err = nvs_open("xiaoke_ui", NVS_READONLY, &h);
  if (err == ESP_ERR_NVS_NOT_FOUND) return true;
  if (err != ESP_OK) return false;
  char remembered[sizeof(InstalledAppRecord::id)]{};
  size_t size = sizeof(remembered);
  err = nvs_get_blob(h, "last_app_id", remembered, &size);
  nvs_close(h);
  if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) return false;
  const bool selected = err == ESP_OK && size == strlen(id) + 1 && !memcmp(remembered, id, size);
  if (nvs_open("xiaoke_ui", NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
  err = nvs_purge_all(h);
  if (err == ESP_OK && selected) err = nvs_erase_key(h, "last_app_id");
  if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
  if (err == ESP_OK) err = nvs_commit(h);
  nvs_close(h);
  return err == ESP_OK;
}

bool app_registry_remove(const char *app_id) {
  auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
  if (!registry || !app_registry_load(registry.get()))
    return false;
  for (size_t i = 0; i < registry->count; ++i) {
    if (registry->apps[i].valid && app_id &&
        strcmp(registry->apps[i].id, app_id) == 0) {
      char removed_label[sizeof(registry->apps[i].label)];
      memcpy(removed_label, registry->apps[i].label, sizeof(removed_label));
      for (size_t j = i + 1; j < registry->count; ++j)
        registry->apps[j - 1] = registry->apps[j];
      registry->apps[registry->count - 1] = InstalledAppRecord{};
      --registry->count;
      if (!app_registry_forget_display(removed_label) || !forget_last_app(app_id) ||
          !app_registry_save(*registry)) return false;
      return true;
    }
  }
  return true;
}

bool app_registry_upsert(const ManifestApp &manifest, const char *label,
                         uint8_t subtype, uint32_t address, uint32_t size,
                         const char *const *data_labels, size_t data_count,
                         const uint8_t *install_id, const CardIcon *icon) {
  if (!registry_storage::has_install_id(install_id) || !manifest.id[0] || !label || !label[0] ||
      data_count > MANIFEST_MAX_INSTALL_PARTITIONS)
    return false;
  // Installation runs on a bounded worker stack that is also used by NVS.
  auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
  if (!registry || !app_registry_load(registry.get()))
    return false;
  InstalledAppRecord *record = nullptr;
  for (size_t i = 0; i < registry->count; ++i) {
    if (registry->apps[i].valid &&
        strcmp(registry->apps[i].id, manifest.id) == 0) {
      record = &registry->apps[i];
      break;
    }
  }
  if (!record) {
    if (registry->count >= XIAOKE_MAX_INSTALLED_APPS)
      return false;
    record = &registry->apps[registry->count++];
  }
  *record = InstalledAppRecord{};
  record->valid = 1;
  record->subtype = subtype;
  record->address = address;
  record->size = size;
  strncpy(record->id, manifest.id, sizeof(record->id) - 1);
  strncpy(record->version, manifest.version, sizeof(record->version) - 1);
  strncpy(record->name, manifest.name, sizeof(record->name) - 1);
  strncpy(record->label, label, sizeof(record->label) - 1);
  record->data_count = static_cast<uint8_t>(data_count);
  strncpy(record->source_app_label, manifest.source_app_label, sizeof(record->source_app_label) - 1);
  memcpy(record->install_id, install_id, sizeof(record->install_id));
  for (size_t i = 0; i < data_count; ++i) {
    if (!data_labels || !data_labels[i] || !data_labels[i][0])
      return false;
    strncpy(record->source_labels[i], manifest.install_partitions[i].label, sizeof(record->source_labels[i]) - 1);
    strncpy(record->data_labels[i], data_labels[i],
            sizeof(record->data_labels[i]) - 1);
  }
  if (!app_registry_save(*registry))
    return false;
  // Only the committed registry may own an NVS fallback.
  (void)app_registry_save_display(*record, manifest.description, manifest.publisher, icon);
  return true;
}

namespace {
// A single atomic fallback per slot. NVS verifies the blob CRC and the nonce
// prevents a reinstall of the very same release from inheriting stale pixels.
struct DisplayHeader {
  char id[64], version[32], description[128], publisher[64];
  uint8_t install_id[16], state, side;
};

bool display_owner(const InstalledAppRecord &app) {
  return app.valid && registry_storage::has_install_id(app.install_id) &&
         app.id[0] && terminated(app.id, sizeof(app.id)) &&
         app.version[0] && terminated(app.version, sizeof(app.version)) &&
         dynamic_label(app.label, sizeof(app.label));
}

unsigned icon_side() {
#if XIAOKE_CARD_ARTWORK
  return device_card_icon_side();
#else
  return 0;
#endif
}

template <size_t N>
void copy_text(char (&out)[N], const char *value) {
  if (!value || !*value) return;
  size_t len = strnlen(value, N);
  if (len == N) {
    --len;
    while (len && (static_cast<unsigned char>(value[len]) & 0xc0) == 0x80) --len;
  }
  memcpy(out, value, len);
  out[len] = 0;
}

enum class Fallback { Absent, Found, Redundant, Stale, Failed };

Fallback read_fallback(const InstalledAppRecord &app, InstalledDisplay &out) {
  nvs_handle_t h;
  auto err = nvs_open(nvs_cache::display_namespace, NVS_READONLY, &h);
  if (err == ESP_ERR_NVS_NOT_FOUND) return Fallback::Absent;
  if (err != ESP_OK) return Fallback::Failed;
  const unsigned side = icon_side();
  size_t bytes = 0;
  err = nvs_get_blob(h, app.label, nullptr, &bytes);
  if (err != ESP_OK) {
    nvs_close(h);
    return err == ESP_ERR_NVS_NOT_FOUND ? Fallback::Absent : Fallback::Failed;
  }
  if (bytes < sizeof(DisplayHeader) || bytes > sizeof(DisplayHeader) + (side ? CardIcon::bytes(side) : 0)) {
    nvs_close(h);
    return Fallback::Stale;
  }
  std::unique_ptr<uint8_t[]> data(new (std::nothrow) uint8_t[bytes]);
  const bool found = data && nvs_get_blob(h, app.label, data.get(), &bytes) == ESP_OK;
  nvs_close(h);
  if (!found || bytes < sizeof(DisplayHeader)) return Fallback::Failed;
  DisplayHeader header;
  memcpy(&header, data.get(), sizeof(header));
  if (memcmp(header.install_id, app.install_id, sizeof(header.install_id)) ||
      strncmp(header.id, app.id, sizeof(header.id)) ||
      strncmp(header.version, app.version, sizeof(header.version)) ||
      !terminated(header.description, sizeof(header.description)) ||
      !terminated(header.publisher, sizeof(header.publisher)) ||
      header.state > CardIcon::Available) return Fallback::Stale;
  const bool pixels = header.state == CardIcon::Available;
  if (header.side != (pixels ? side : 0) || (pixels && !side) ||
      bytes != sizeof(header) + (pixels ? CardIcon::bytes(side) : 0)) return Fallback::Stale;
  // Flash is authoritative for every field it already supplies. Keep a fallback
  // if even one field (including a known missing icon) would otherwise be lost.
  const bool add_description = !out.description[0] && header.description[0];
  const bool add_publisher = !out.publisher[0] && header.publisher[0];
  const bool add_icon = header.state > out.icon.state;
  if (!add_description && !add_publisher && !add_icon) return Fallback::Redundant;
  if (add_description) copy_text(out.description, header.description);
  if (add_publisher) copy_text(out.publisher, header.publisher);
  if (add_icon) {
    if (pixels) {
      memmove(data.get(), data.get() + sizeof(header), CardIcon::bytes(side));
      out.icon.data.reset(data.release());
    }
    out.icon.state = static_cast<CardIcon::State>(header.state);
    out.icon.side = header.side;
  }
  return Fallback::Found;
}

bool write_fallback(const InstalledAppRecord &app, const InstalledDisplay &value) {
  const auto &icon = value.icon;
  const size_t pixels = icon.state == CardIcon::Available ? CardIcon::bytes(icon.side) : 0;
  const size_t size = sizeof(DisplayHeader) + pixels;
  if (!nvs_cache::can_cache(size)) return false;
  std::unique_ptr<uint8_t[]> data(new (std::nothrow) uint8_t[size]);
  if (!data) return false;
  DisplayHeader header{};
  copy_text(header.id, app.id);
  copy_text(header.version, app.version);
  copy_text(header.description, value.description);
  copy_text(header.publisher, value.publisher);
  memcpy(header.install_id, app.install_id, sizeof(header.install_id));
  header.state = value.icon.state;
  header.side = pixels ? icon.side : 0;
  memcpy(data.get(), &header, sizeof(header));
  if (pixels) memcpy(data.get() + sizeof(header), icon.data.get(), pixels);
  nvs_handle_t h;
  if (nvs_open(nvs_cache::display_namespace, NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
  const bool saved = nvs_set_blob(h, app.label, data.get(), size) == ESP_OK && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return saved;
}
} // namespace

void app_registry_display(const InstalledAppRecord &app, InstalledDisplay &out, bool reconcile) {
  out = {};
  if (!display_owner(app)) return;
  const bool primary = local_display::read(app, out);
  if (!reconcile && out.description[0] && out.publisher[0] && out.icon.state == CardIcon::Available) return;
  const auto fallback = read_fallback(app, out);
  // Retry a lost erase or power cut once at startup, before the install worker
  // can reuse the slot. Never discard a backup on a read or ownership failure.
  if (reconcile && primary && fallback == Fallback::Redundant)
    (void)app_registry_forget_display(app.label);
}

bool app_registry_summary(const InstalledAppRecord &app, char *out, size_t capacity,
                          char *publisher, size_t publisher_capacity) {
  if (!out || !capacity) return false;
  InstalledDisplay display;
  app_registry_display(app, display);
  snprintf(out, capacity, "%s", display.description);
  if (publisher && publisher_capacity) snprintf(publisher, publisher_capacity, "%s", display.publisher);
  return display.description[0] || display.publisher[0];
}

bool app_registry_save_display(const InstalledAppRecord &app, const char *description,
                               const char *publisher, const CardIcon *icon, uint32_t image_size) {
  if (!display_owner(app)) return false;
  InstalledDisplay display;
  const bool primary = local_display::read(app, display);
  const bool complete = primary && display.description[0] && display.publisher[0] &&
                        display.icon.state == CardIcon::Available;
  const auto fallback = read_fallback(app, display);
  // A transient read failure must not turn into a metadata-only overwrite.
  if (fallback == Fallback::Failed) return false;
  bool changed = false;
  if (description && *description && strcmp(description, display.description)) {
    copy_text(display.description, description);
    changed = true;
  }
  if (publisher && *publisher && strcmp(publisher, display.publisher)) {
    copy_text(display.publisher, publisher);
    changed = true;
  }
  if (icon && icon->state == CardIcon::Available && icon->data && icon->side && icon->side == icon_side()) {
    changed |= display.icon.state != CardIcon::Available ||
               memcmp(display.icon.data.get(), icon->data.get(), CardIcon::bytes(icon->side)) != 0;
    display.icon = *icon;
  } else if (icon && icon->state == CardIcon::Missing && display.icon.state == CardIcon::Unspecified) {
    display.icon.state = CardIcon::Missing;
    changed = true;
  }
  const bool cached = fallback == Fallback::Found || fallback == Fallback::Redundant;
  if (!changed && fallback == Fallback::Absent && !image_size) return primary;
  const auto result = local_display::repair(app, display, image_size);
  if (result == local_display::WriteResult::Invalid) return false;
  if (fallback == Fallback::Stale && !app_registry_forget_display(app.label)) return false;
  if (result == local_display::WriteResult::Saved)
    return !cached || app_registry_forget_display(app.label);
  if (complete) return false;
  if (!changed) return cached;
  return write_fallback(app, display);
}

bool app_registry_last_id(char *out, size_t capacity) {
  if (!out || !capacity)
    return false;
  *out = 0;
  nvs_handle_t handle;
  if (nvs_open("xiaoke_ui", NVS_READONLY, &handle) != ESP_OK)
    return false;
  size_t size = capacity;
  const auto err = nvs_get_blob(handle, "last_app_id", out, &size);
  nvs_close(handle);
  if (err != ESP_OK || size < 2 || size > capacity || !out[0] ||
      memchr(out, 0, size) != out + size - 1) {
    *out = 0;
    return false;
  }
  return true;
}
