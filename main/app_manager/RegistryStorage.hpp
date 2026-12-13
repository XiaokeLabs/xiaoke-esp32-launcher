#pragma once

#include "AppRegistry.hpp"

#include <algorithm>
#include <cstring>

namespace registry_storage {
// The high bit is mandatory. Reject incomplete records before reading a slot identity.
constexpr uint8_t kHasInstallID = 0x80;
static_assert(MANIFEST_MAX_INSTALL_PARTITIONS < kHasInstallID);
inline bool has_install_id(const uint8_t *id) {
  return id && std::any_of(id, id + sizeof(InstalledAppRecord::install_id),
                           [](uint8_t byte) { return byte != 0; });
}
// Keep one atomic NVS blob. The compact format omits fixed-array padding and
// unused resource labels.
class Writer {
public:
  Writer(uint8_t* data, size_t size) : data_(data), remaining_(size) {}
  bool bytes(const void* value, size_t size) {
    if (size > remaining_) return false;
    std::memcpy(data_, value, size);
    data_ += size;
    remaining_ -= size;
    return true;
  }
  template <size_t Size> bool text(const char (&value)[Size]) {
    const auto* end = static_cast<const char*>(std::memchr(value, 0, Size));
    return end && bytes(value, static_cast<size_t>(end - value) + 1);
  }
  size_t remaining() const { return remaining_; }
private:
  uint8_t* data_;
  size_t remaining_;
};

class Reader {
public:
  Reader(const uint8_t* data, size_t size) : data_(data), remaining_(size) {}
  bool bytes(void* value, size_t size) {
    if (size > remaining_) return false;
    std::memcpy(value, data_, size);
    data_ += size;
    remaining_ -= size;
    return true;
  }
  template <size_t Size> bool text(char (&value)[Size]) {
    const auto* end = static_cast<const uint8_t*>(std::memchr(data_, 0, remaining_ < Size ? remaining_ : Size));
    return end && bytes(value, static_cast<size_t>(end - data_) + 1);
  }
  size_t remaining() const { return remaining_; }
private:
  const uint8_t* data_;
  size_t remaining_;
};

inline size_t encode(const AppRegistry& registry, uint8_t* data, size_t capacity) {
  if (registry.count > XIAOKE_MAX_INSTALLED_APPS) return 0;
  Writer out(data, capacity);
  if (!out.bytes(&XIAOKE_APP_REGISTRY_VERSION, sizeof(XIAOKE_APP_REGISTRY_VERSION)) ||
      !out.bytes(&registry.count, sizeof(registry.count))) return 0;
  for (size_t i = 0; i < registry.count; ++i) {
    const auto& app = registry.apps[i];
    if (!has_install_id(app.install_id)) return 0;
    const uint8_t count = app.data_count | kHasInstallID;
    if (!app.valid || app.data_count > MANIFEST_MAX_INSTALL_PARTITIONS ||
        !out.bytes(&app.subtype, sizeof(app.subtype)) ||
        !out.bytes(&app.address, sizeof(app.address)) || !out.bytes(&app.size, sizeof(app.size)) ||
        !out.bytes(&count, sizeof(count)) ||
        !out.text(app.id) || !out.text(app.version) || !out.text(app.name) || !out.text(app.label) || !out.text(app.source_app_label)) return 0;
    for (size_t j = 0; j < app.data_count; ++j)
      if (!out.text(app.data_labels[j]) || !out.text(app.source_labels[j])) return 0;
    if (!out.bytes(app.install_id, sizeof(app.install_id))) return 0;
  }
  return capacity - out.remaining();
}

inline bool decode(const uint8_t* data, size_t size, AppRegistry& registry) {
  registry = AppRegistry{};
  Reader in(data, size);
  uint32_t version;
  if (!in.bytes(&version, sizeof(version)) || !in.bytes(&registry.count, sizeof(registry.count)) ||
      registry.count > XIAOKE_MAX_INSTALLED_APPS) return false;
  if (version != XIAOKE_APP_REGISTRY_VERSION) return false;
  for (size_t i = 0; i < registry.count; ++i) {
    auto& app = registry.apps[i];
    uint8_t count = 0;
    if (!in.bytes(&app.subtype, sizeof(app.subtype)) ||
        !in.bytes(&app.address, sizeof(app.address)) || !in.bytes(&app.size, sizeof(app.size)) ||
        !in.bytes(&count, sizeof(count)) ||
        !in.text(app.id) || !in.text(app.version) || !in.text(app.name) || !in.text(app.label) || !in.text(app.source_app_label)) return false;
    app.data_count = count & ~kHasInstallID;
    if (app.data_count > MANIFEST_MAX_INSTALL_PARTITIONS) return false;
    for (size_t j = 0; j < app.data_count; ++j)
      if (!in.text(app.data_labels[j]) || !in.text(app.source_labels[j])) return false;
    if (!(count & kHasInstallID) || !in.bytes(app.install_id, sizeof(app.install_id)) ||
        !has_install_id(app.install_id)) return false;
    app.valid = 1;
  }
  return in.remaining() == 0;
}
}
