#pragma once

#include "manifest_parser.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

// The install holds this scratch range until the pending layout is cleared.
// Only bytes needed after verification occupy flash; padding in the BIN is hashed in transit.
class InstallPackageCache {
public:
    static constexpr uint32_t sector = 4096;
    struct Part { uint32_t source, length, stored; };

    explicit InstallPackageCache(const ManifestApp &app, uint32_t table_offset) : app_source_(app.app_source_offset) {
        if (app.app_source_offset) parts_[count_++] = {table_offset, sector, 0};
        parts_[count_++] = {app.app_source_offset, app.app_image_size, 0};
        for (int i = 0; i < app.install_partition_count; ++i) {
            const auto &p = app.install_partitions[i];
            if (p.copy_size) parts_[count_++] = {p.source_offset, p.copy_size, 0};
        }
        for (size_t i = 1; i < count_; ++i) {
            size_t j = i;
            while (j && parts_[j].source < parts_[j - 1].source) {
                std::swap(parts_[j], parts_[j - 1]);
                --j;
            }
        }
        uint64_t total = 0, end = 0;
        for (size_t i = 0; i < count_; ++i) {
            auto &p = parts_[i];
            if (!p.length || p.source < end || uint64_t(p.source) + p.length > app.size) return;
            end = uint64_t(p.source) + p.length;
            p.stored = static_cast<uint32_t>(total);
            total += (uint64_t(p.length) + sector - 1) / sector * sector;
            if (total > UINT32_MAX) return;
        }
        size = static_cast<uint32_t>(total);
    }

    // The first sector stays in scratch until the digest and source layout pass.
    // The rest of the executable can occupy its future, unused slot across reboot.
    void use_empty_slot(uint32_t slot) {
        if (!size || app_slot || !slot) return;
        for (size_t i = 0; i < count_; ++i) {
            auto &p = parts_[i];
            if (p.source != app_source_ || p.length <= sector) continue;
            const uint32_t saved = (p.length - 1) / sector * sector;
            for (size_t j = i + 1; j < count_; ++j) parts_[j].stored -= saved;
            size -= saved;
            app_slot = slot;
            return;
        }
    }

    template <class SaveSector>
    bool capture(uint32_t at, const uint8_t *data, size_t length, uint8_t *buffer, SaveSector save) const {
        for (size_t i = 0; i < count_; ++i) {
            const Part &p = parts_[i];
            uint32_t pos = std::max(at, p.source);
            const uint32_t end = std::min<uint64_t>(uint64_t(at) + length, uint64_t(p.source) + p.length);
            while (pos < end) {
                const uint32_t relative = pos - p.source;
                const uint32_t used = relative % sector;
                const uint32_t n = std::min(end - pos, sector - used);
                std::memcpy(buffer + used, data + (pos - at), n);
                pos += n;
                if (used + n == sector || pos - p.source == p.length) {
                    std::memset(buffer + used + n, 0xff, sector - used - n);
                    if (!save(physical(p, relative - used), buffer)) return false;
                }
            }
        }
        return true;
    }

    bool locate(uint32_t source, size_t length, uint32_t &physical) const {
        for (size_t i = 0; i < count_; ++i) {
            const Part &p = parts_[i];
            if (source >= p.source && uint64_t(source) + length <= uint64_t(p.source) + p.length) {
                const uint32_t offset = source - p.source;
                if (app_slot && p.source == app_source_ && offset < sector && length > sector - offset) return false;
                physical = this->physical(p, offset);
                return true;
            }
        }
        return false;
    }

    uint32_t address = 0, size = 0, app_slot = 0;
    bool encrypted = false;

private:
    uint32_t physical(const Part &p, uint32_t offset) const {
        if (app_slot && p.source == app_source_ && offset >= sector) return app_slot + offset;
        return address + p.stored + offset;
    }
    uint32_t app_source_;
    std::array<Part, MANIFEST_MAX_INSTALL_PARTITIONS + 2> parts_{};
    size_t count_ = 0;
};
