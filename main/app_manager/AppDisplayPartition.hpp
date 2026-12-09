#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

// An optional Core-owned data partition for an App whose executable slot cannot grow.
// The canonical partition table owns this range. Native App boot exposes only manifest resources.
namespace app_display_partition {
constexpr uint8_t subtype = 0x40;

inline std::array<char, 16> label(uint32_t app_address) {
    std::array<char, 16> name{};
    std::snprintf(name.data(), name.size(), "xkd%08x", unsigned(app_address));
    return name;
}

template <typename Entry>
bool belongs_to(const Entry &entry, uint32_t app_address) {
    return app_address && entry.type == ESP_PARTITION_TYPE_DATA && entry.subtype == subtype &&
           !std::strncmp(reinterpret_cast<const char *>(entry.label), label(app_address).data(), sizeof(entry.label));
}
}
