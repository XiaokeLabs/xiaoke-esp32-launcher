#include "LocalAppDisplay.hpp"

#include "esp_image_format.h"
#include "AppDisplayPartition.hpp"
#include "esp_rom_crc.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace local_display {
namespace {
constexpr uint32_t sector = 4096, magic = 0x31444b58;
struct Header {
    uint32_t tag, sequence, side, icon_state, pixels_crc, header_crc;
    uint8_t install_id[16];
    char id[64], version[32], description[128], publisher[64];
};
constexpr uint32_t header_bytes = (sizeof(Header) + 15) & ~15u;
unsigned side() {
#if XIAOKE_CARD_ARTWORK
    return device_card_icon_side();
#else
    return 0;
#endif
}
uint32_t bank_bytes() {
    return (header_bytes + CardIcon::bytes(side()) + sector - 1) / sector * sector;
}
const esp_partition_t *installed_partition(const InstalledAppRecord &app) {
    if (!app.valid) return nullptr;
    const auto *p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, app.label);
    return p && p->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MIN &&
           p->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MAX &&
           p->address == app.address && p->size == app.size ? p : nullptr;
}
const esp_partition_t *display_storage(const esp_partition_t *app) {
    if (!app) return nullptr;
    const auto name = app_display_partition::label(app->address);
    const auto *data = esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        static_cast<esp_partition_subtype_t>(app_display_partition::subtype), name.data());
    return data && data->size == 2 * bank_bytes() ? data : app;
}
uint32_t checksum(Header h) {
    h.header_crc = 0;
    return esp_rom_crc32_le(0, reinterpret_cast<const uint8_t *>(&h), sizeof(h));
}
struct Record {
    Header h{};
    uint32_t offset = 0;
    std::shared_ptr<uint8_t[]> pixels;
};
bool read_record(const esp_partition_t *p, uint32_t offset, const char *id, const char *version,
                 const uint8_t *nonce, Record &record) {
    Header h;
    if (esp_partition_read(p, offset, &h, sizeof(h)) != ESP_OK || h.tag != magic || !h.sequence ||
        checksum(h) != h.header_crc || memcmp(h.install_id, nonce, 16) ||
        strncmp(h.id, id, sizeof(h.id)) || strncmp(h.version, version, sizeof(h.version)) ||
        !memchr(h.description, 0, sizeof(h.description)) || !memchr(h.publisher, 0, sizeof(h.publisher)) ||
        h.icon_state > CardIcon::Available || (h.icon_state == CardIcon::Available ? !h.side || h.side != side() : h.side != 0)) return false;
    std::shared_ptr<uint8_t[]> pixels;
    if (h.icon_state == CardIcon::Available) {
        const size_t bytes = CardIcon::bytes(h.side);
        pixels.reset(new (std::nothrow) uint8_t[bytes]);
        if (!pixels || esp_partition_read(p, offset + header_bytes, pixels.get(), bytes) != ESP_OK ||
            esp_rom_crc32_le(0, pixels.get(), bytes) != h.pixels_crc) return false;
    }
    record = {h, offset, std::move(pixels)};
    return true;
}
bool newest(const esp_partition_t *p, const char *id, const char *version, const uint8_t *nonce, Record &out) {
    const uint32_t bank = bank_bytes();
    if (!p || p->size < 2 * bank) return false;
    Record other;
    bool found = read_record(p, p->size - 2 * bank, id, version, nonce, out);
    if (read_record(p, p->size - bank, id, version, nonce, other) &&
        (!found || other.h.sequence > out.h.sequence ||
         (other.h.sequence == out.h.sequence && other.pixels && !out.pixels))) {
        out = std::move(other);
        found = true;
    }
    return found;
}
}

uint32_t required_space(const ManifestApp &app, const CardIcon *icon) {
    return (app.description[0] || app.publisher[0] || (icon && icon->state != CardIcon::Unspecified))
           ? 2 * bank_bytes() : 0;
}

// A read error must never be treated as an empty or abandoned artwork bank.
static bool blank(const esp_partition_t *p, uint32_t offset, uint32_t bytes, bool &empty) {
    uint8_t data[256];
    while (bytes) {
        const uint32_t n = std::min<uint32_t>(bytes, sizeof(data));
        if (esp_partition_read_raw(p, offset, data, n) != ESP_OK) return false;
        if (!std::all_of(data, data + n, [](uint8_t b) { return b == 0xff; })) {
            empty = false;
            return true;
        }
        offset += n;
        bytes -= n;
    }
    empty = true;
    return true;
}

bool reconcile_tail(const esp_partition_t *slot, const ManifestApp &app, const uint8_t *nonce,
                    VerifyTailOwner verify) {
    if (!slot || slot->type != ESP_PARTITION_TYPE_APP ||
        slot->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN || slot->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX ||
        slot->address % sector || slot->size % sector || !app.app_image_size ||
        app.app_image_size > slot->size || !nonce ||
        std::all_of(nonce, nonce + 16, [](uint8_t b) { return !b; })) return false;

    // The package may include a signature or payload beyond the ESP image.
    // Never round down or use only the ESP segment lengths as an erase boundary.
    const uint32_t start = (app.app_image_size + sector - 1) / sector * sector;
    const auto *display = display_storage(slot);
    const uint32_t bank = bank_bytes();
    const auto sweep = [&](const esp_partition_t *p, uint32_t first) {
        for (uint32_t at = first; at < p->size;) {
            const bool artwork = p == display && p->size >= 2 * bank &&
                (at == p->size - 2 * bank || at == p->size - bank);
            const uint32_t count = artwork ? bank : sector;
            bool empty;
            if (!blank(p, at, count, empty)) return false;
            if (!empty && artwork) {
                Header h;
                if (esp_partition_read(p, at, &h, sizeof(h)) != ESP_OK) return false;
                // Keep both the staged copy and the rollback copy. Never erase a
                // current record because of a pixel read failure or low memory.
                if (h.tag == magic && h.sequence && checksum(h) == h.header_crc &&
                    !memcmp(h.install_id, nonce, 16) && !strncmp(h.id, app.id, sizeof(h.id)) &&
                    !strncmp(h.version, app.version, sizeof(h.version))) {
                    at += count;
                    continue;
                }
            }
            if (!empty) {
                if (verify && !verify(slot, app)) return false;
                verify = nullptr;
                if (esp_partition_erase_range(p, at, count) != ESP_OK ||
                    !blank(p, at, count, empty) || !empty) return false;
            }
            at += count;
        }
        return true;
    };
    return sweep(slot, start) && (display == slot || sweep(display, 0));
}

enum class RecordWrite { Stage, Install, Repair };

static bool store_record(const esp_partition_t *p, const char *id, const char *version,
                         const char *description, const char *publisher, const uint8_t *nonce,
                         const CardIcon *icon, RecordWrite mode) {
    const uint32_t space = 2 * bank_bytes();
    Record old;
    bool found = newest(p, id, version, nonce, old);
    // A later lookup may omit artwork or report it missing. Keep the
    // verified pixels already supplied for this exact installation.
    if (found && old.h.icon_state == CardIcon::Available &&
        icon && icon->state != CardIcon::Available) icon = nullptr;
    Header h{};
    h.tag = magic;
    h.sequence = found ? old.h.sequence : 1;
    memcpy(h.install_id, nonce, 16);
    snprintf(h.id, sizeof(h.id), "%s", id);
    snprintf(h.version, sizeof(h.version), "%s", version);
    snprintf(h.description, sizeof(h.description), "%s", description[0] ? description : old.h.description);
    snprintf(h.publisher, sizeof(h.publisher), "%s", publisher[0] ? publisher : old.h.publisher);
    h.icon_state = icon && icon->state != CardIcon::Unspecified ? uint32_t(icon->state) : old.h.icon_state;
    const uint8_t *pixels = nullptr;
    size_t bytes = 0;
    if (h.icon_state == CardIcon::Available) {
        bool supplied = icon && icon->state == CardIcon::Available;
        h.side = supplied ? icon->side : old.h.side;
        pixels = supplied ? icon->data.get() : old.pixels.get();
        if (!pixels || !h.side || h.side != side()) return false;
        bytes = CardIcon::bytes(h.side);
        h.pixels_crc = esp_rom_crc32_le(0, pixels, bytes);
    }
    h.header_crc = checksum(h);
    if (found && !memcmp(&old.h, &h, sizeof(h)) && (!bytes || !memcmp(pixels, old.pixels.get(), bytes))) return true;
    if (found && !++h.sequence) return false;
    h.header_crc = checksum(h);
    const uint32_t bank = space / 2;
    // Put a provisional copy in the second bank. A failed read on resume
    // must not cause a metadata-only write to overwrite that copy.
    const bool second = found ? old.offset == p->size - space : mode == RecordWrite::Stage;
    uint32_t offset = second ? p->size - bank : p->size - space;
    if (mode == RecordWrite::Repair) {
        // Only blank sectors and records owned by this installation may be repaired.
        const auto available = [&](uint32_t at) {
            Header prior;
            if (esp_partition_read(p, at, &prior, sizeof(prior)) != ESP_OK) return false;
            if (prior.tag == magic && prior.header_crc == checksum(prior) &&
                !strncmp(prior.id, id, sizeof(prior.id)) &&
                !memcmp(prior.install_id, nonce, 16) &&
                !strncmp(prior.version, version, sizeof(prior.version))) return true;
            bool empty;
            return blank(p, at, bank, empty) && empty;
        };
        if (!available(offset)) {
            if (found || !available(p->size - bank)) return false;
            offset = p->size - bank;
        }
    }
    alignas(16) uint8_t header[header_bytes]{};
    memcpy(header, &h, sizeof(h));
    if (esp_partition_erase_range(p, offset, bank) != ESP_OK) return false;
    if (esp_partition_write(p, offset, header, sizeof(header)) != ESP_OK ||
        (bytes && esp_partition_write(p, offset + header_bytes, pixels, bytes) != ESP_OK)) {
        // Only this bank was selected for writing. Keep the other copy intact.
        (void)esp_partition_erase_range(p, offset, bank);
        return false;
    }
    Record check;
    return read_record(p, offset, id, version, nonce, check) && check.h.sequence == h.sequence;
}

bool stage_icon(const esp_partition_t *storage, const ManifestApp &app,
                const uint8_t *nonce, const CardIcon &icon) {
    const uint32_t space = 2 * bank_bytes();
    if (!storage || storage->size < space || !nonce || app.is_base || !app.app_image_size ||
        std::all_of(nonce, nonce + 16, [](uint8_t b) { return b == 0; }) ||
        icon.state != CardIcon::Available || !icon.data || !icon.side || icon.side != side()) return false;
    if (storage->type == ESP_PARTITION_TYPE_APP) {
        if (storage->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
            storage->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX ||
            app.app_image_size > storage->size - space) return false;
    } else if (storage->type != ESP_PARTITION_TYPE_DATA || storage->subtype != app_display_partition::subtype ||
               storage->size != space) return false;
    return store_record(storage, app.id, app.version, app.description, app.publisher, nonce, &icon, RecordWrite::Stage);
}

static WriteResult save_record(const esp_partition_t *p, const char *id, const char *version,
                               const char *description, const char *publisher, uint32_t image_size,
                               const uint8_t *nonce, const CardIcon *icon, bool repair) {
    const uint32_t space = (description[0] || publisher[0] ||
                            (icon && icon->state != CardIcon::Unspecified)) ? 2 * bank_bytes() : 0;
    if (!space) return repair ? WriteResult::Invalid : WriteResult::Saved;
    if (!nonce || std::all_of(nonce, nonce + 16, [](uint8_t b) { return b == 0; }) ||
        !p || p->type != ESP_PARTITION_TYPE_APP || p->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN ||
        p->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX ||
        (!image_size && !repair) || image_size > p->size) return WriteResult::Invalid;
    esp_image_metadata_t image{};
    const esp_partition_pos_t position{p->address, p->size};
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &position, &image) != ESP_OK ||
        !image.image_len || image.image_len > (image_size ? image_size : p->size)) return WriteResult::Invalid;
    if (!image_size) image_size = image.image_len;
    const auto *storage = display_storage(p);
    if (storage->size < space || (storage == p && image_size > p->size - space)) return WriteResult::Unavailable;
    return store_record(storage, id, version, description, publisher, nonce, icon,
                        repair ? RecordWrite::Repair : RecordWrite::Install)
           ? WriteResult::Saved : WriteResult::Unavailable;
}

bool save(const esp_partition_t *p, const ManifestApp &app, const uint8_t *nonce,
          const CardIcon *icon, bool repair) {
    return save_record(p, app.id, app.version, app.description, app.publisher,
                       app.app_image_size, nonce, icon, repair) == WriteResult::Saved;
}

WriteResult repair(const InstalledAppRecord &app, const InstalledDisplay &display, uint32_t image_size) {
    return save_record(installed_partition(app), app.id, app.version, display.description, display.publisher,
                       image_size, app.install_id, &display.icon, true);
}

bool read(const InstalledAppRecord &app, InstalledDisplay &out) {
    Record r;
    if (!newest(display_storage(installed_partition(app)), app.id, app.version, app.install_id, r)) return false;
    memcpy(out.description, r.h.description, sizeof(out.description));
    memcpy(out.publisher, r.h.publisher, sizeof(out.publisher));
    out.icon.state = static_cast<CardIcon::State>(r.h.icon_state);
    out.icon.side = r.h.side;
    out.icon.data = std::move(r.pixels);
    return true;
}
} // namespace local_display
