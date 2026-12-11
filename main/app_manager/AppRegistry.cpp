#include "AppRegistry.hpp"
#include "RegistryStorage.hpp"
#include "LocalAppDisplay.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

#include "esp_partition.h"
#include "esp_random.h"
#include "nvs.h"
#include "NvsCacheBudget.hpp"

namespace {
struct AppSummary {
  char id[64]{}, version[32]{}, text[128]{}, publisher[64]{};
};
constexpr char kIconNamespace[] = "xk_card_icons";
constexpr char kSummaryNamespace[] = "xk_app_info";
constexpr char kDisplayNamespace[] = "xk_display";
bool legacy_display_retired;
// Persistent fallback shared with the launcher code build.
struct DisplayHeader {
  char id[64], version[32], description[128], publisher[64];
  uint8_t install_id[16], state, side;
};
static_assert(sizeof(DisplayHeader) == 306);
#if XIAOKE_CARD_ARTWORK
struct CachedAppIcon {
  char id[64]{}, version[32]{};
  uint8_t pixels[CardIcon::bytes(112)];
};
#endif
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

bool read_display(const InstalledAppRecord &app, DisplayHeader &header, CardIcon *icon = nullptr) {
  nvs_handle_t h;
  if (nvs_open(kDisplayNamespace, NVS_READONLY, &h) != ESP_OK) return false;
  size_t size = 0;
  auto err = nvs_get_blob(h, app.label, nullptr, &size);
  std::unique_ptr<uint8_t[]> data;
  if (err == ESP_OK && size >= sizeof(header) && size <= sizeof(header) + CardIcon::bytes(112))
    data.reset(new (std::nothrow) uint8_t[size]);
  if (data) err = nvs_get_blob(h, app.label, data.get(), &size);
  nvs_close(h);
  if (!data || err != ESP_OK || size < sizeof(header)) return false;
  memcpy(&header, data.get(), sizeof(header));
  if (strncmp(header.id, app.id, sizeof(header.id)) || strncmp(header.version, app.version, sizeof(header.version)) ||
      memcmp(header.install_id, app.install_id, sizeof(header.install_id)) ||
      !terminated(header.description, sizeof(header.description)) || !terminated(header.publisher, sizeof(header.publisher)) ||
      header.state > CardIcon::Available) return false;
  if (header.state == CardIcon::Available) {
#if XIAOKE_CARD_ARTWORK
    if (header.side != device_card_icon_side() || size != sizeof(header) + CardIcon::bytes(header.side)) return false;
    if (icon) {
      memmove(data.get(), data.get() + sizeof(header), size - sizeof(header));
      icon->data.reset(data.release());
    }
#else
    return false;
#endif
  } else if (header.side || size != sizeof(header)) {
    return false;
  }
  if (icon) {
    icon->state = static_cast<CardIcon::State>(header.state);
    icon->side = header.side;
  }
  return true;
}

void cache_display(const InstalledAppRecord &app, DisplayHeader &header, const CardIcon &icon) {
  const size_t pixels = icon.state == CardIcon::Available ? CardIcon::bytes(icon.side) : 0;
  const size_t size = sizeof(header) + pixels;
  if (!nvs_cache::can_cache(size)) return;
  std::unique_ptr<uint8_t[]> data(new (std::nothrow) uint8_t[size]);
  if (!data) return;
  snprintf(header.id, sizeof(header.id), "%s", app.id);
  snprintf(header.version, sizeof(header.version), "%s", app.version);
  memcpy(header.install_id, app.install_id, sizeof(header.install_id));
  header.state = icon.state;
  header.side = pixels ? icon.side : 0;
  memcpy(data.get(), &header, sizeof(header));
  if (pixels) memcpy(data.get() + sizeof(header), icon.data.get(), pixels);
  nvs_handle_t h;
  if (nvs_open(kDisplayNamespace, NVS_READWRITE_PURGE, &h) != ESP_OK) return;
  if (nvs_set_blob(h, app.label, data.get(), size) == ESP_OK) (void)nvs_commit(h);
  nvs_close(h);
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
  const char *namespaces[] = {kSummaryNamespace, kIconNamespace, kDisplayNamespace};
  for (const char *name : namespaces) {
    nvs_handle_t h;
    auto result = nvs_open(name, NVS_READONLY, &h);
    if (result == ESP_ERR_NVS_NOT_FOUND) continue;
    if (result != ESP_OK) return false;
    nvs_close(h);
    if (nvs_open(name, NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
    result = nvs_erase_key(h, label);
    if (result == ESP_ERR_NVS_NOT_FOUND) result = ESP_OK;
    if (result == ESP_OK) result = nvs_purge_all(h);
    if (result == ESP_OK) result = nvs_commit(h);
    nvs_close(h);
    if (result != ESP_OK) return false;
  }
  return true;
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
                         const uint8_t *install_id) {
  if (!manifest.id[0] || !label || !label[0] ||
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
  if (install_id)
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
  (void)app_registry_save_summary(*record, manifest.description, manifest.publisher);
  return true;
}

bool app_registry_save_summary(const InstalledAppRecord &app,
                               const char *description, const char *publisher) {
  if (legacy_display_retired) return true;
  if (!app.valid || !app.id[0] ||
      !dynamic_label(app.label, sizeof(app.label)) || !description)
    return false;
  AppSummary value;
  snprintf(value.id, sizeof(value.id), "%s", app.id);
  snprintf(value.version, sizeof(value.version), "%s", app.version);
  snprintf(value.text, sizeof(value.text), "%s", description);
  snprintf(value.publisher, sizeof(value.publisher), "%s", publisher);
  // UTF-8 truncation must never leave half a character in the installed
  // preview.
  size_t n = strlen(value.text), start = n;
  while (start &&
         (static_cast<unsigned char>(value.text[start - 1]) & 0xc0) == 0x80)
    --start;
  if (start) {
    const unsigned char lead = value.text[start - 1];
    const size_t expected = lead < 0x80             ? 1
                            : (lead & 0xe0) == 0xc0 ? 2
                            : (lead & 0xf0) == 0xe0 ? 3
                            : (lead & 0xf8) == 0xf0 ? 4
                                                    : 1;
    if (n - (start - 1) < expected)
      value.text[start - 1] = 0;
  }
  nvs_handle_t handle;
  if (nvs_open(kSummaryNamespace, NVS_READWRITE_PURGE, &handle) != ESP_OK)
    return false;
  AppSummary current;
  size_t length = sizeof(current);
  if (nvs_get_blob(handle, app.label, &current, &length) == ESP_OK &&
      length == sizeof(current) && !memcmp(&current, &value, sizeof(value))) {
    nvs_close(handle);
    return true;
  }
  bool ok = nvs_cache::can_cache(sizeof(value)) &&
            nvs_set_blob(handle, app.label, &value, sizeof(value)) == ESP_OK &&
            nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return ok;
}

bool app_registry_summary(const InstalledAppRecord &app, char *out,
                          size_t capacity, char *publisher, size_t publisher_capacity) {
  if (!out || !capacity)
    return false;
  if (local_display::summary(app, out, capacity, publisher, publisher_capacity)) return true;
  *out = 0;
  if (publisher && publisher_capacity)
    *publisher = 0;
  if (legacy_display_retired) {
    DisplayHeader header{};
    if (!read_display(app, header)) return false;
    snprintf(out, capacity, "%s", header.description);
    if (publisher && publisher_capacity) snprintf(publisher, publisher_capacity, "%s", header.publisher);
    return header.description[0] || header.publisher[0];
  }
  nvs_handle_t handle;
  if (nvs_open(kSummaryNamespace, NVS_READONLY, &handle) != ESP_OK)
    return false;
  AppSummary value;
  size_t size = sizeof(value);
  auto err = nvs_get_blob(handle, app.label, &value, &size);
  nvs_close(handle);
  if (err != ESP_OK || size != sizeof(value) ||
      !memchr(value.id, 0, sizeof(value.id)) || strcmp(value.id, app.id) ||
      !memchr(value.version, 0, sizeof(value.version)) || strcmp(value.version, app.version) ||
      !memchr(value.text, 0, sizeof(value.text)) ||
      !memchr(value.publisher, 0, sizeof(value.publisher)))
    return false;
  snprintf(out, capacity, "%s", value.text);
  if (publisher && publisher_capacity)
    snprintf(publisher, publisher_capacity, "%s", value.publisher);
  return true;
}

#if XIAOKE_CARD_ARTWORK
void app_registry_icon(const InstalledAppRecord &app, CardIcon &out) {
  out = {};
  if (local_display::icon(app, out)) return;
  if (legacy_display_retired) {
    DisplayHeader header{};
    (void)read_display(app, header, &out);
    return;
  }
  nvs_handle_t handle;
  if (nvs_open(kIconNamespace, NVS_READONLY, &handle) != ESP_OK) return;
  const unsigned side = device_card_icon_side();
  const size_t bytes = CardIcon::bytes(side);
  constexpr size_t header = offsetof(CachedAppIcon, pixels);
  size_t size = header + bytes;
  std::unique_ptr<CachedAppIcon> cache(new (std::nothrow) CachedAppIcon);
  const auto err = cache ? nvs_get_blob(handle, app.label, cache.get(), &size) : ESP_ERR_NO_MEM;
  nvs_close(handle);
  if (err != ESP_OK || (size != header && size != header + bytes) ||
      strncmp(cache->id, app.id, sizeof(cache->id)) ||
      strncmp(cache->version, app.version, sizeof(cache->version))) return;
  if (size == header) {
    out.state = CardIcon::Missing;
    return;
  }
  out.data.reset(new (std::nothrow) uint8_t[bytes]);
  if (!out.data) return;
  memcpy(out.data.get(), cache->pixels, bytes);
  out.side = side;
  out.state = CardIcon::Available;
}

void app_registry_save_icon(const InstalledAppRecord &app, const CardIcon &icon) {
  if (icon.state == CardIcon::Unspecified || !app.valid) return;
  if (icon.state == CardIcon::Available && (!icon.data || icon.side != device_card_icon_side())) return;
  CardIcon previous;
  app_registry_icon(app, previous);
  // Catalog backfill must preserve artwork supplied by the installed package.
  if (icon.state == CardIcon::Missing && previous.state != CardIcon::Unspecified) return;
  if (icon.state == CardIcon::Available && previous.state == CardIcon::Available &&
      icon.side == previous.side && !memcmp(icon.data.get(), previous.data.get(), CardIcon::bytes(icon.side))) return;
  if (local_display::save_icon(app, icon)) return;
  if (legacy_display_retired) return;
  std::unique_ptr<CachedAppIcon> cache(new (std::nothrow) CachedAppIcon);
  if (!cache) return;
  snprintf(cache->id, sizeof(cache->id), "%s", app.id);
  snprintf(cache->version, sizeof(cache->version), "%s", app.version);
  // A verified absent icon has an identity record and no pixel payload.
  const size_t bytes = icon.state == CardIcon::Available ? CardIcon::bytes(icon.side) : 0;
  if (!nvs_cache::can_cache(offsetof(CachedAppIcon, pixels) + bytes)) return;
  if (bytes)
    memcpy(cache->pixels, icon.data.get(), bytes);
  nvs_handle_t handle;
  if (nvs_open(kIconNamespace, NVS_READWRITE_PURGE, &handle) != ESP_OK) return;
  const auto err = nvs_set_blob(handle, app.label, cache.get(), offsetof(CachedAppIcon, pixels) + bytes);
  if (err == ESP_OK) (void)nvs_commit(handle);
  nvs_close(handle);
}
#endif

bool app_registry_retire_legacy_display() {
  auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
  if (!registry || !app_registry_load(registry.get())) return false;
  bool changed = false;
  for (size_t i = 0; i < registry->count; ++i) {
    auto &id = registry->apps[i].install_id;
    if (std::any_of(id, id + sizeof(id), [](uint8_t byte) { return byte != 0; })) continue;
    esp_fill_random(id, sizeof(id));
    if (std::all_of(id, id + sizeof(id), [](uint8_t byte) { return byte == 0; })) return false;
    changed = true;
  }
  if (changed && !app_registry_save(*registry)) return false;

  for (const char *name : {kSummaryNamespace, kIconNamespace}) {
    nvs_handle_t handle;
    const auto err = nvs_open(name, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) continue;
    if (err != ESP_OK) return false;
    nvs_close(handle);

    // Move optional data into the per-installation NVS cache. The migration
    // never writes to a live program, display partition or private save area.
    if (!legacy_display_retired) {
      for (size_t i = 0; i < registry->count; ++i) {
        const auto &app = registry->apps[i];
        DisplayHeader cached{};
        if (read_display(app, cached)) continue;
        const bool summary = !local_display::summary(app, cached.description, sizeof(cached.description),
                                                      cached.publisher, sizeof(cached.publisher)) &&
                             app_registry_summary(app, cached.description, sizeof(cached.description),
                                                  cached.publisher, sizeof(cached.publisher));
        if (!summary) {
          cached.description[0] = 0;
          cached.publisher[0] = 0;
        }
        CardIcon icon;
#if XIAOKE_CARD_ARTWORK
        if (local_display::icon(app, icon)) icon = {};
        else app_registry_icon(app, icon);
#endif
        if (summary || icon.state != CardIcon::Unspecified) cache_display(app, cached, icon);
      }
      legacy_display_retired = true;
    }

    if (nvs_open(name, NVS_READWRITE_PURGE, &handle) != ESP_OK) return false;
    auto erased = nvs_erase_all(handle);
    if (erased == ESP_OK) erased = nvs_purge_all(handle);
    if (erased == ESP_OK) erased = nvs_commit(handle);
    nvs_close(handle);
    if (erased != ESP_OK) return false;
  }
  legacy_display_retired = true;
  return true;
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
