#include "http_client.h"
#include "i18n_strings.h"
#include "AppManager.hpp"
#include "AppRegistry.hpp"
#include "CoreUpdate.hpp"
#include "PartitionTableRead.hpp"
#include "PartitionTableWrite.hpp"
#include "PoolAllocator.hpp"
#include "board.h"
#include "config.h"
#include "market_auth.h"
#include "wifi_manager.h"
#include "install_receipts.h"
#include "HttpRange.hpp"
#include "InstallPackageCache.hpp"
#include "LocalAppDisplay.hpp"
#include "AppDisplayPartition.hpp"
#include "AppNVS.hpp"
#include "QueryValue.hpp"
#include "HttpTransport.hpp"
#include "HubClock.hpp"
#include "HttpsRedirect.hpp"
#include "title_glyphs.hpp"

#include "esp_crt_bundle.h"
#include "esp_crc.h"
#include "esp_flash.h"
#include "esp_flash_partitions.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "nvs.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "psa/crypto.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <strings.h>
#include <string>
#include <utility>
#include <vector>

namespace {
const char *TAG = "installer";
const char *install_error = kInstallDownloadFailed;
bool manifest_account_required = false;
bool manifest_catalog_changed = false;
const std::atomic<bool> *install_cancel = nullptr;
LocalInstallRead local_install_read = nullptr;
void *local_install_context = nullptr;
bool install_cancelled() {
    if (!install_cancel || !install_cancel->load()) return false;
    install_error = "Installation cancelled";
    return true;
}
constexpr uint32_t kPartitionTableOffset = partition_table::kOffset;
constexpr uint32_t kAppAlignment = 0x10000;
constexpr uint32_t kSector = 0x1000;

class HttpGet {
public:
    explicit HttpGet(const char *url, uint32_t range_offset = 0, uint32_t range_size = 0,
                     const char *credential = nullptr, const char *body = nullptr,
                     int timeout_ms = 30000) {
        if (!https_redirect::safe(url) || (credential && !*credential)) return;
        body_=body;
        range_size_ = range_size;
        range_offset_ = range_offset;
        authenticated_ = credential != nullptr;
        esp_http_client_config_t config = {};
        config.url = url;
        config.method = body?HTTP_METHOD_POST:HTTP_METHOD_GET;
        config.timeout_ms = timeout_ms;
        config.buffer_size = 4096;
        // File requests may redirect to a longer COS URL carrying an STS token.
        config.buffer_size_tx = authenticated_ ? MANIFEST_URL_LEN + 1536 : https_redirect::kSignedUrlLimit + 512;
        config.crt_bundle_attach = esp_crt_bundle_attach;
        config.disable_auto_redirect = true;
        config.user_data = this;
        config.event_handler = [](esp_http_client_event_t *event) -> esp_err_t {
            auto *self = static_cast<HttpGet *>(event->user_data);
            if (!self || event->event_id != HTTP_EVENT_ON_HEADER || !event->header_key) return ESP_OK;
            if (!strcasecmp(event->header_key, "Location")) {
                // Location 不截断，重复头也不能被接受。
                if (self->seen_location_ || !https_redirect::safe(event->header_value, https_redirect::kSignedUrlLimit)) {
                    self->invalid_location_ = true;
                } else {
                    self->location_ = event->header_value;
                }
                self->seen_location_ = true;
            }
            if (!strcasecmp(event->header_key, "Content-Range")) {
                // 拒绝重复 Header；多个中间层对重复值的解释可能不同。
                self->valid_range_ = !self->seen_range_ &&
                    http_range::matches(event->header_value, self->range_offset_, self->range_size_, self->whole_file_);
                self->seen_range_ = true;
            }
            if (!strcasecmp(event->header_key, "Content-Encoding") &&
                (!event->header_value || strcasecmp(event->header_value, "identity"))) self->encoded_ = true;
            if (self->trusted_clock_ && !strcasecmp(event->header_key, "Date"))
                self->hub_date_.observe(event->header_value);
            return ESP_OK;
        };
        if (!transport_.Configure(config)) return;
        trusted_clock_ = authenticated_ && transport_.UsesNativeTls() && !strncmp(url, "https://", 8);
        client_ = esp_http_client_init(&config);
        if(client_&&body)esp_http_client_set_header(client_,"Content-Type","application/json");
        if (client_ && authenticated_) {
            char header[544] = {};
            char device[18] = {};
            const int length = snprintf(header, sizeof(header), "Bearer %s", credential);
            if (length < 0 || static_cast<size_t>(length) >= sizeof(header) ||
                !market_auth_identity(device,sizeof(device)) ||
                esp_http_client_set_header(client_, "Device-Id", device) != ESP_OK ||
                esp_http_client_set_header(client_, "Authorization", header) != ESP_OK) {
                esp_http_client_cleanup(client_);
                client_ = nullptr;
            }
        }
        if (client_ && range_size) {
            // Range 端点在生成 Header 前做减法形式的边界检查，避免恶意
            // manifest 让 offset + size - 1 在 uint32_t 中回绕。
            if (range_offset > UINT32_MAX - (range_size - 1)) {
                esp_http_client_cleanup(client_);
                client_ = nullptr;
            } else {
                char range[64] = {};
                const int written = snprintf(range, sizeof(range), "bytes=%lu-%lu",
                                             static_cast<unsigned long>(range_offset),
                                             static_cast<unsigned long>(range_offset + range_size - 1));
                if (written < 0 || static_cast<size_t>(written) >= sizeof(range) ||
                    esp_http_client_set_header(client_, "Range", range) != ESP_OK) {
                    esp_http_client_cleanup(client_);
                    client_ = nullptr;
                }
            }
        }
    }
    ~HttpGet() { if (client_) esp_http_client_cleanup(client_); }
    bool open(bool ranged, bool whole_file = false) {
        if (!client_) { ESP_LOGW(TAG, "HTTP client initialization failed"); return false; }
        whole_file_ = whole_file;
        if (whole_file && range_offset_ != 0) return false;
        int64_t length = -1;
        for (unsigned redirects = 0;; ++redirects) {
            seen_range_ = valid_range_ = encoded_ = false;
            seen_location_ = invalid_location_ = false;
            location_.clear();
            const auto opened = esp_http_client_open(client_,body_?strlen(body_):0);
            if (opened != ESP_OK) { ESP_LOGW(TAG, "HTTP request open failed: %d", opened); return false; }
            if(body_){size_t size=strlen(body_);for(size_t sent=0;sent<size;){int n=esp_http_client_write(client_,body_+sent,size-sent);if(n<=0)return false;sent+=n;}}
            length = esp_http_client_fetch_headers(client_);
            status_ = esp_http_client_get_status_code(client_);
            if (status_ != 301 && status_ != 302 && status_ != 303 && status_ != 307 && status_ != 308) break;
            // Hub 的短期下载票据跳转到对象存储；仅无 Authorization 的
            // 二进制流允许跳转，Range 会保留。最多三跳且每跳验证 HTTPS。
            if (authenticated_ || body_ || redirects >= 3 || invalid_location_ ||
                !seen_location_ || location_.empty()) {
                ESP_LOGW(TAG, "HTTP redirect rejected: authenticated=%d hops=%u invalid=%d present=%d",
                         authenticated_, redirects, invalid_location_, seen_location_);
                return false;
            }
            esp_http_client_close(client_);
            // fetch_headers may already have cached the redirect's HTML body.
            // Closing/reopening the transport resets the parser, but IDF does
            // not clear that cached body. Never prepend it to firmware bytes.
            if (esp_http_client_clear_response_buffer(client_) != ESP_OK) return false;
            if (esp_http_client_set_url(client_, location_.c_str()) != ESP_OK) return false;
        }
        // Some anonymous file hosts return the whole file to a Range request.
        // Slice only an ordinary, unencoded 200 body. A malformed 206 is always an error.
        const bool chunked = esp_http_client_is_chunked_response(client_);
        if (length < 0) return false;
        if (ranged && !authenticated_ && !body_ && status_ == 200 && !seen_range_ && !encoded_) {
            const int64_t end = static_cast<int64_t>(range_offset_) + range_size_;
            if (!chunked && (length < end || (whole_file && length != end))) return false;
            slice_ = true;
            remaining_ = range_size_;
            skip_ = range_offset_;
            body_size_ = range_size_;
            return true;
        }
        body_size_ = length;
        const bool accepted = !encoded_ && status_ == (ranged ? 206 : 200) &&
               (!ranged || (valid_range_ && (chunked || length == range_size_)));
        if (!accepted) ESP_LOGW(TAG, "HTTP response rejected: status=%d length=%lld ranged=%d range_valid=%d encoded=%d",
                               status_, static_cast<long long>(length), ranged, valid_range_, encoded_);
        return accepted;
    }
    int read(char *data, int length) {
        if (!client_) return -1;
        if (!slice_) return esp_http_client_read(client_, data, length);
        while (skip_) {
            if (install_cancelled()) return -1;
            const int n = esp_http_client_read(client_, data, std::min<uint32_t>(skip_, length));
            if (n <= 0) return -1;
            skip_ -= n;
        }
        if (!remaining_) return whole_file_ ? esp_http_client_read(client_, data, length) : 0;
        const int n = esp_http_client_read(client_, data, std::min<uint32_t>(remaining_, length));
        if (n > 0) remaining_ -= n;
        return n;
    }
    bool complete() const {
        if (slice_ && !whole_file_) return !remaining_ && !skip_;
        return client_ && esp_http_client_is_complete_data_received(client_);
    }
    int64_t body_size() const { return body_size_; }
    int status() const { return status_; }
    void sync_clock_if_unset() const {
        if (complete()) hub_date_.use_if_unset();
    }
    template <class SetClock>
    bool sync_clock_if_unset(std::time_t current, SetClock set_clock) const {
        return complete() && hub_date_.use_if_unset(current, set_clock);
    }
private:
 const char *body_=nullptr;
    int64_t body_size_ = 0;
    int status_ = 0;
    HttpTransport transport_;
    esp_http_client_handle_t client_ = nullptr;
    uint32_t range_size_ = 0;
    uint32_t range_offset_ = 0;
    bool seen_range_ = false, valid_range_ = false, encoded_ = false;
    uint32_t remaining_ = 0, skip_ = 0;
    bool slice_ = false, whole_file_ = false;
    bool authenticated_ = false, seen_location_ = false, invalid_location_ = false;
    bool trusted_clock_ = false;
    hub_clock::DateHeader hub_date_;
    std::string location_;
};

using Write = bool (*)(const uint8_t *, size_t, void *);

bool read_cached(const InstallPackageCache &cache, uint32_t offset, uint8_t *dst, size_t size) {
    uint32_t address;
    if (!cache.locate(offset, size, address)) return false;
    return (cache.encrypted ? esp_flash_read_encrypted(nullptr, address, dst, size)
                            : esp_flash_read(nullptr, dst, address, size)) == ESP_OK;
}

bool save_cache_sector(uint32_t address, const uint8_t *data, bool encrypted) {
    constexpr auto size = InstallPackageCache::sector;
    if (esp_flash_erase_region(nullptr, address, size) != ESP_OK) return false;
    return (encrypted ? esp_flash_write_encrypted(nullptr, address, data, size)
                      : esp_flash_write(nullptr, data, address, size)) == ESP_OK;
}

bool stream(const char *url, uint32_t source_offset, uint32_t length, Write writer, void *context,
            InstallProgress progress = nullptr, void *progress_context = nullptr,
            const char *stage = "Download", bool report_complete = true,
            const InstallPackageCache *cache = nullptr, bool whole_file = false)
{
    if (!url || !writer || !context || !length ||
        source_offset > UINT32_MAX - (length - 1)) return false;
    const bool local = cache || local_install_read;
    std::unique_ptr<HttpGet> http;
    if (!local) {
        http.reset(new (std::nothrow) HttpGet(url, source_offset, length));
        if (!http || !http->open(true, whole_file)) return false;
    }
    // TLS handshakes share this worker's stack with installer state. Keep the
    // bounded transfer buffer off that stack, and fail cleanly on low memory.
    constexpr size_t buffer_size = 4096;
    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[buffer_size]);
    if (!buffer) return false;
    uint32_t received = 0;
    unsigned last_percent = 0;
    if (progress) progress(stage, 0, progress_context);
    while (received < length) {
        if (install_cancelled()) return false;
        const int request = static_cast<int>(std::min<uint32_t>(buffer_size, length - received));
        int count = request;
        if (cache) {
            if (!read_cached(*cache, source_offset + received, buffer.get(), request)) return false;
        } else if (local) {
            if (!local_install_read(source_offset + received, buffer.get(), request, local_install_context)) return false;
        } else {
            count = http->read(reinterpret_cast<char *>(buffer.get()), request);
        }
        if (count <= 0 || static_cast<uint32_t>(count) > length - received || !writer(buffer.get(), count, context)) {
            ESP_LOGW(TAG, "HTTP stream failed: read=%d received=%lu expected=%lu", count,
                     static_cast<unsigned long>(received), static_cast<unsigned long>(length));
            return false;
        }
        received += static_cast<uint32_t>(count);
        const unsigned percent = static_cast<uint64_t>(received) * 100 / length;
        if (progress && percent < 100 && percent / 5 != last_percent / 5) {
            progress(stage, percent, progress_context);
            last_percent = percent;
        }
    }
    if (!local) {
        char extra = 0;
        if (http->read(&extra, 1) != 0 || !http->complete()) return false;
    }
    if (progress && report_complete) progress(stage, 100, progress_context);
    return true;
}

bool fetch_exact(const char *url, uint32_t offset, uint32_t length, uint8_t *out, const InstallPackageCache *cache = nullptr)
{
    struct Reader { uint8_t *dst; uint32_t at = 0; } reader{out};
    return stream(url, offset, length, [](const uint8_t *data, size_t size, void *ctx) {
        auto *r = static_cast<Reader *>(ctx);
        memcpy(r->dst + r->at, data, size); r->at += static_cast<uint32_t>(size); return true;
    }, &reader, nullptr, nullptr, "Download", true, cache);
}

const char *finish_sha256(psa_hash_operation_t *hash, const char *expected)
{
    uint8_t digest[32] = {};
    size_t length = 0;
    if (!expected || psa_hash_finish(hash, digest, sizeof(digest), &length) != PSA_SUCCESS ||
        length != sizeof(digest)) return kInstallVerificationFailed;
    static constexpr char hex[] = "0123456789abcdef";
    char actual[65] = {};
    for (size_t i = 0; i < sizeof(digest); ++i) { actual[i * 2] = hex[digest[i] >> 4]; actual[i * 2 + 1] = hex[digest[i] & 0xf]; }
    return strcasecmp(actual, expected) == 0 ? nullptr : kInstallChecksumMismatch;
}

bool hash_matches(psa_hash_operation_t *hash, const char *expected)
{
    return !finish_sha256(hash, expected);
}

struct DataWriter {
    const esp_partition_t *partition;
    uint32_t offset = 0;
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    ~DataWriter() { psa_hash_abort(&hash); }
};

bool write_data(const uint8_t *data, size_t count, void *context)
{
    auto *writer = static_cast<DataWriter *>(context);
    if (!writer->partition || writer->offset > writer->partition->size ||
        count > writer->partition->size - writer->offset ||
        esp_partition_write(writer->partition, writer->offset, data, count) != ESP_OK ||
        psa_hash_update(&writer->hash, data, count) != PSA_SUCCESS) return false;
    writer->offset += static_cast<uint32_t>(count);
    return true;
}
bool write_app(const uint8_t *data, size_t count, void *context) { return static_cast<AppManager *>(context)->write_chunk(data, count); }

struct HashOnly {
    psa_hash_operation_t hash = PSA_HASH_OPERATION_INIT;
    bool update_failed = false;
    const InstallPackageCache *cache = nullptr;
    std::unique_ptr<uint8_t[]> sector_buffer;
    uint32_t offset = 0;
    ~HashOnly() { psa_hash_abort(&hash); }
};

bool hash_only_write(const uint8_t *data, size_t count, void *context) {
    auto *writer = static_cast<HashOnly *>(context);
    if (!writer) return false;
    writer->update_failed = !data || !count || psa_hash_update(&writer->hash, data, count) != PSA_SUCCESS;
    if (writer->update_failed) return false;
    if (writer->cache && !writer->cache->capture(writer->offset, data, count, writer->sector_buffer.get(),
        [writer](uint32_t at, const uint8_t *sector) { return save_cache_sector(at, sector, writer->cache->encrypted); })) return false;
    writer->offset += count;
    return true;
}

const char *verify_merged_sha256(const ManifestApp &app, InstallProgress progress, void *context, const InstallPackageCache *cache) {
    HashOnly writer;
    writer.cache = cache;
    if (cache) {
        writer.sector_buffer.reset(new (std::nothrow) uint8_t[InstallPackageCache::sector]);
        if (!writer.sector_buffer) return kInstallDownloadFailed;
    }
    if (!app.sha256[0] || psa_hash_setup(&writer.hash, PSA_ALG_SHA_256) != PSA_SUCCESS)
        return kInstallVerificationFailed;
    const char *stage = cache ? "Downloading / verifying" : "Verify package";
    if (!stream(app.bin_url, 0, static_cast<uint32_t>(app.size), hash_only_write,
                &writer, progress, context, stage, false, nullptr, true))
        return writer.update_failed ? kInstallVerificationFailed : kInstallDownloadFailed;
    const char *error = finish_sha256(&writer.hash, app.sha256);
    if (!error && progress) progress(stage, 100, context);
    return error;
}

bool align_up(uint32_t value, uint32_t alignment, uint32_t *out)
{
    if (!out || !alignment || (alignment & (alignment - 1)) || value > UINT32_MAX - (alignment - 1)) return false;
    *out = (value + alignment - 1) & ~(alignment - 1);
    return true;
}
esp_partition_subtype_t data_subtype(const char *subtype)
{
    if (!strcmp(subtype, "nvs")) return ESP_PARTITION_SUBTYPE_DATA_NVS;
    if (!strcmp(subtype, "phy")) return ESP_PARTITION_SUBTYPE_DATA_PHY;
    if (!strcmp(subtype, "spiffs")) return ESP_PARTITION_SUBTYPE_DATA_SPIFFS;
    if (!strcmp(subtype, "littlefs")) return ESP_PARTITION_SUBTYPE_DATA_LITTLEFS;
    if (!strcmp(subtype, "fat")) return ESP_PARTITION_SUBTYPE_DATA_FAT;
    return ESP_PARTITION_SUBTYPE_ANY;
}

// IDF 的表校验检查 magic/MD5/Flash 上界，不检查重叠、重复 label
// 或整数加法回绕。动态写表必须额外检查这些布局条件。
bool valid_table_geometry(const std::vector<esp_partition_info_t> &entries, uint32_t flash_size)
{
    if (entries.empty()) return false;
    for (size_t i = 0; i < entries.size(); ++i) {
        const auto &a = entries[i];
        if (a.magic != ESP_PARTITION_MAGIC || !a.pos.size || a.pos.offset < 0x9000 ||
            a.pos.offset > flash_size || a.pos.size > flash_size - a.pos.offset ||
            (a.pos.offset & (kSector - 1)) || (a.pos.size & (kSector - 1)) ||
            !a.label[0] || !memchr(a.label, 0, sizeof(a.label)) ||
            (a.type != ESP_PARTITION_TYPE_APP && a.type != ESP_PARTITION_TYPE_DATA) ||
            (a.type == ESP_PARTITION_TYPE_APP && (a.pos.offset & (kAppAlignment - 1)))) return false;
        for (size_t j = 0; j < i; ++j) {
            const auto &b = entries[j];
            if (!strncmp(reinterpret_cast<const char *>(a.label), reinterpret_cast<const char *>(b.label), sizeof(a.label)) ||
                (a.pos.offset < b.pos.offset + b.pos.size && b.pos.offset < a.pos.offset + a.pos.size)) return false;
        }
    }
    return true;
}

bool recovery_boundaries_match(const std::vector<esp_partition_info_t> &entries)
{
    const esp_partition_t *fixed[] = {
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, "nvs"),
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, "otadata"),
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_PHY, "phy_init"),
        esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, "factory")};
    for (const auto *partition : fixed) if (!partition) return false;
    const uint64_t pool_begin = uint64_t(fixed[3]->address) + fixed[3]->size;
    bool found[4] = {};
    for (const auto &entry : entries) {
        bool protected_partition = false;
        for (size_t i = 0; i < 4; ++i) {
            if (strncmp(reinterpret_cast<const char *>(entry.label), fixed[i]->label, sizeof(entry.label))) continue;
            if (found[i] || entry.type != fixed[i]->type || entry.subtype != fixed[i]->subtype ||
                entry.pos.offset != fixed[i]->address || entry.pos.size != fixed[i]->size || entry.flags != 0) return false;
            found[i] = protected_partition = true;
        }
        // 恢复区之间的对齐空洞也不属于可分配动态池。
        if (!protected_partition && entry.pos.offset < pool_begin) return false;
    }
    return found[0] && found[1] && found[2] && found[3];
}

bool read_current_table(std::vector<esp_partition_info_t> *entries, uint32_t flash_size)
{
    // Table I/O runs inside the market worker, including during LAN uploads.
    // Keep the flash-sector scratch space off that task's stack.
    std::unique_ptr<partition_table::RawTable> raw(new (std::nothrow) partition_table::RawTable);
    int count = 0;
    if (!raw || !partition_table::ReadChecksummed(*raw, count)) return false;
    entries->clear();
    for (int i = 0; i < count; ++i) {
        const auto &info = (*raw)[i];
        if (info.pos.offset > flash_size || info.pos.size > flash_size - info.pos.offset) return false;
        entries->push_back(info);
    }
    return valid_table_geometry(*entries, flash_size) && recovery_boundaries_match(*entries);
}

bool protected_entry(const esp_partition_info_t &e, const char *label, uint8_t type, uint8_t subtype)
{
    return e.type == type && e.subtype == subtype && strncmp(reinterpret_cast<const char *>(e.label), label, 16) == 0;
}

bool source_table_matches(const partition_table::RawTable &raw, const ManifestApp &app)
{
    int count = 0;
    if (esp_partition_table_verify(raw.data(), true, &count) != ESP_OK ||
        count <= 0 || static_cast<size_t>(count) > raw.size()) return false;
    if (!app.is_base) {
        uint32_t flash_size = 0;
        std::vector<esp_partition_info_t> source(raw.begin(), raw.begin() + count);
        if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK || !valid_table_geometry(source, flash_size)) return false;
        bool executable = false;
        int resources = 0;
        for (const auto &entry : source) {
            if (entry.flags) return false;
            if (entry.type == ESP_PARTITION_TYPE_APP) {
                if (entry.pos.offset == app.app_source_offset) {
                    if ((entry.subtype != ESP_PARTITION_SUBTYPE_APP_FACTORY && (entry.subtype < 16 || entry.subtype > 31)) ||
                        entry.pos.size != app.app_partition_size || strncmp(reinterpret_cast<const char *>(entry.label), app.source_app_label, 16)) return false;
                    executable = true;
                }
                continue;
            }
            if (entry.subtype == ESP_PARTITION_SUBTYPE_DATA_OTA) continue;
            bool found = false;
            for (int i = 0; i < app.install_partition_count; ++i) {
                const auto &part = app.install_partitions[i];
                if (entry.subtype == data_subtype(part.subtype) && entry.pos.offset == part.source_offset &&
                    entry.pos.size == part.partition_size && !strncmp(reinterpret_cast<const char *>(entry.label), part.label, 16))
                    found = true;
            }
            if (!found) return false;
            ++resources;
        }
        return executable && resources == app.install_partition_count;
    }
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    const auto *nvs = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, "nvs");
    const auto *otadata = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, "otadata");
    const auto *phy = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_PHY, "phy_init");
    if (!factory || !nvs || !otadata || !phy) return false;
    bool app_found = false, nvs_found = false, ota_found = false, phy_found = false, factory_found = false;
    bool data_found[MANIFEST_MAX_INSTALL_PARTITIONS] = {};
    std::vector<esp_partition_info_t> entries;
    for (int i = 0; i < count; ++i) {
        const auto &e = raw[i];
        entries.push_back(e);
        const char *label = reinterpret_cast<const char *>(e.label);
        if (e.type == ESP_PARTITION_TYPE_DATA && e.subtype == ESP_PARTITION_SUBTYPE_DATA_NVS && !strncmp(label, "nvs", 16)) {
            nvs_found = e.pos.offset == nvs->address && e.pos.size == nvs->size;
        }
        if (e.type == ESP_PARTITION_TYPE_DATA && e.subtype == ESP_PARTITION_SUBTYPE_DATA_OTA && !strncmp(label, "otadata", 16)) {
            ota_found = e.pos.offset == otadata->address && e.pos.size == otadata->size;
        }
        if (e.type == ESP_PARTITION_TYPE_DATA && e.subtype == ESP_PARTITION_SUBTYPE_DATA_PHY && !strncmp(label, "phy_init", 16)) {
            phy_found = e.pos.offset == phy->address && e.pos.size == phy->size;
        }
        if (e.type == ESP_PARTITION_TYPE_APP && e.subtype == ESP_PARTITION_SUBTYPE_APP_FACTORY && !strncmp(label, "factory", 16)) {
            // This table describes downloaded byte ranges, never the device's
            // live recovery table. Compact source envelopes carry no Core.
            // Destination writes separately enforce recovery_boundaries_match.
            factory_found = e.pos.offset == factory->address && e.pos.size >= kAppAlignment &&
                            !(e.pos.size & (kSector - 1)) && e.flags == 0;
        }
        if (e.type == ESP_PARTITION_TYPE_APP && e.subtype == ESP_PARTITION_SUBTYPE_APP_OTA_0 && !strncmp(label, "app", 16)) {
            if (e.pos.offset != app.app_source_offset || e.pos.size < app.app_partition_size) return false;
            app_found = true;
        }
        for (int p = 0; p < app.install_partition_count; ++p) {
            const auto &want = app.install_partitions[p];
            const uint8_t subtype = data_subtype(want.subtype);
            if (e.type == ESP_PARTITION_TYPE_DATA && e.subtype == subtype && !strncmp(label, want.label, 16)) {
                    if (e.pos.offset != want.source_offset || e.pos.size < want.partition_size) return false;
                data_found[p] = true;
            }
        }
    }
    for (int p = 0; p < app.install_partition_count; ++p) if (!data_found[p]) return false;
    uint32_t flash_size = 0;
    return count == 5 + app.install_partition_count &&
           esp_flash_get_size(nullptr, &flash_size) == ESP_OK && valid_table_geometry(entries, flash_size) &&
           app_found && nvs_found && ota_found && phy_found && factory_found;
}

struct DynamicPlan {
    std::vector<esp_partition_info_t> entries;
    std::vector<esp_partition_info_t> previous_entries;
    esp_partition_info_t app{};
    esp_partition_info_t display{}; // Only a newly allocated companion or a reserved app tail.
    std::vector<esp_partition_info_t> data;
    std::vector<std::string> data_labels; /* source partition -> target label */
    uint16_t preserved_nvs = 0;
    char previous_label[16] = {};
    std::vector<std::string> previous_data_labels;
    std::vector<esp_partition_info_t> replaced;
    uint32_t unused_app_offset = 0;
};

bool find_install_cache(const DynamicPlan &plan, uint32_t pool_begin, uint32_t flash_size,
                        InstallPackageCache &cache) {
    std::vector<PoolRange> occupied;
    for (const auto &e : plan.previous_entries)
        if (e.pos.offset != plan.unused_app_offset) occupied.push_back({e.pos.offset, e.pos.size});
    for (const auto &e : plan.entries) occupied.push_back({e.pos.offset, e.pos.size});
    std::sort(occupied.begin(), occupied.end(), [](const PoolRange &a, const PoolRange &b) { return a.address < b.address; });
    const auto reserve = [&] {
        uint32_t cursor = pool_begin;
        for (const auto &r : occupied) {
            if (r.address > cursor && cache.size <= r.address - cursor) break;
            cursor = std::max(cursor, r.address + r.size);
        }
        if (!cache.size || cursor > flash_size || cache.size > flash_size - cursor) return false;
        cache.address = cursor;
        return true;
    };
    if (reserve()) return true;
    const auto slot = plan.app.pos;
    for (const auto &e : plan.previous_entries) {
        if (e.pos.offset == plan.unused_app_offset) continue;
        if (slot.offset < e.pos.offset + e.pos.size && e.pos.offset < slot.offset + slot.size) return false;
    }
    cache.use_empty_slot(slot.offset);
    return cache.app_slot && reserve();
}

bool finish_cached_app(const ManifestApp &app, const InstallPackageCache &cache, const esp_partition_t *target,
                       InstallProgress progress, void *context) {
    HashOnly digest;
    const char *stage = app.is_base ? "Verify package" : "Install app";
    if (psa_hash_setup(&digest.hash, PSA_ALG_SHA_256) != PSA_SUCCESS ||
        !stream(app.bin_url, app.app_source_offset, app.app_image_size, hash_only_write, &digest,
                progress, context, stage, false, &cache) ||
        !hash_matches(&digest.hash, app.app_sha256) || install_cancelled()) return false;
    std::unique_ptr<uint8_t[]> header(new (std::nothrow) uint8_t[kSector]);
    if (!header || !read_cached(cache, app.app_source_offset, header.get(), kSector) ||
        esp_partition_erase_range(target, 0, kSector) != ESP_OK ||
        esp_partition_write(target, 0, header.get(), kSector) != ESP_OK) return false;
    esp_ota_handle_t handle;
    if (esp_ota_resume(target, 0, app.app_image_size, &handle) != ESP_OK || esp_ota_end(handle) != ESP_OK) return false;
    if (progress) progress(stage, 100, context);
    return true;
}

bool same_label(const esp_partition_info_t &entry, const char *label) {
    return label && strncmp(reinterpret_cast<const char *>(entry.label), label, sizeof(entry.label)) == 0;
}

bool dynamic_app(const esp_partition_info_t &entry) {
    return entry.type == ESP_PARTITION_TYPE_APP &&
           entry.subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MIN &&
           entry.subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MAX;
}

bool normalize_ota_subtypes(std::vector<esp_partition_info_t> *entries)
{
    // IDF 6.0.x 只统计从 ota_0 开始连续存在的槽位。卸载中间槽后必须
    // 重新编号，否则 esp_ota_set_boot_partition 会拒绝其后的 App。
    unsigned index = 0;
    for (auto &entry : *entries) {
        if (!dynamic_app(entry)) continue;
        if (index >= 16) return false;
        entry.subtype = static_cast<uint8_t>(ESP_PARTITION_SUBTYPE_APP_OTA_MIN + index++);
    }
    return true;
}

/*
 * 新布局优先保留旧版的可执行文件和资源。空间或资源标签冲突时，
 * 调用方只有收到明确确认才可采用复用旧范围的布局。
 * 其它应用的分区始终保留原址。
 */
bool plan_app_partitions(const ManifestApp &app, uint32_t flash_size, DynamicPlan *plan,
                         bool keep_previous, uint32_t display_bytes, bool separate_display) {
    if (!plan || app.install_partition_count < 0 ||
        app.install_partition_count > MANIFEST_MAX_INSTALL_PARTITIONS) return false;
    std::vector<esp_partition_info_t> current;
    if (!read_current_table(&current, flash_size)) return false;

    const auto factory_it = std::find_if(current.begin(), current.end(), [](const auto &e) {
        return protected_entry(e, "factory", ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY);
    });
    if (factory_it == current.end()) return false;

    std::unique_ptr<AppRegistry> registry(new (std::nothrow) AppRegistry{});
    if (!registry || !app_registry_load(registry.get())) return false;
    const InstalledAppRecord *old_record = app.is_base ? nullptr : app_registry_find(*registry, app.id);
    if (!app.is_base && !old_record && registry->count >= XIAOKE_MAX_INSTALLED_APPS) {
        install_error = "App slots full. Remove one";
        return false;
    }
    const esp_partition_info_t *old_app = nullptr;
    std::vector<esp_partition_info_t> old_data;
    for (const auto &entry : current) {
        if (!dynamic_app(entry)) continue;
        if (old_record && same_label(entry, old_record->label)) old_app = &entry;
        /* 初始五分区 app 是未注册的可替换占位槽；已注册的 app 不能被另一应用覆盖。 */
        if (!old_record && same_label(entry, APP_PARTITION_NAME)) {
            bool tracked = false;
            for (size_t i = 0; i < registry->count; ++i) {
                tracked = tracked || (registry->apps[i].valid && same_label(entry, registry->apps[i].label));
            }
            if (!tracked) old_app = &entry;
        }
    }
    if (old_record) {
        for (const auto &entry : current) {
            for (size_t i = 0; i < old_record->data_count; ++i) {
                if (entry.type == ESP_PARTITION_TYPE_DATA && entry.pos.offset >= factory_it->pos.offset + factory_it->pos.size &&
                    same_label(entry, old_record->data_labels[i])) old_data.push_back(entry);
            }
        }
        if (!old_app || old_app->pos.offset != old_record->address || old_app->pos.size != old_record->size ||
            old_data.size() != old_record->data_count) return false; /* 注册表与分区表不一致，拒绝覆盖。 */
    }
    const bool keep = keep_previous && old_app && old_record;
    plan->unused_app_offset = old_app && !old_record ? old_app->pos.offset : 0;

    uint32_t app_size = 0;
    // 可执行槽按实际镜像长度分配；源包中的编译预留容量不占用动态池。
    // 数据分区则保留其声明容量，不能按下载长度截短文件系统。
    // Address alignment is 64 KiB. Unsigned App lengths only need whole erase
    // sectors; sharing the last MMU page with read-only data is supported by
    // IDF partition mapping. Secure Boot v1 retains its 64 KiB size rule.
    uint32_t size_alignment = kAppAlignment;
#if !defined(CONFIG_SECURE_BOOT_V1_ENABLED) || !CONFIG_SECURE_BOOT_V1_ENABLED
    if (flash_size == 0x400000 || display_bytes) size_alignment = kSector;
#endif
    uint32_t occupied = app.app_image_size;
    if (display_bytes && !separate_display && (!align_up(occupied, kSector, &occupied) ||
        __builtin_add_overflow(occupied, display_bytes, &occupied))) return false;
    if (!align_up(occupied, size_alignment, &app_size) || app_size < size_alignment || app_size > flash_size) return false;

    // A matching private NVS stays in place across both staged and in-place upgrades.
    // Reserve it before allocating the executable, even when replacing the old layout.
    std::array<const esp_partition_info_t *, MANIFEST_MAX_INSTALL_PARTITIONS> saved_nvs{};
    if (old_record) {
        for (int i = 0; i < app.install_partition_count; ++i) {
            const auto &want = app.install_partitions[i];
            if (strcmp(want.subtype, "nvs")) continue;
            for (size_t j = 0; j < old_record->data_count; ++j) {
                if (strcmp(want.label, old_record->source_labels[j])) continue;
                for (const auto &entry : old_data) {
                    if (!same_label(entry, old_record->data_labels[j]) || entry.subtype != ESP_PARTITION_SUBTYPE_DATA_NVS) continue;
                    if (entry.pos.size != want.partition_size) {
                        install_error = "NVS size changed. Remove app first";
                        return false;
                    }
                    saved_nvs[i] = &entry;
                }
            }
        }
    }
    std::vector<esp_partition_info_t> retained;
    for (const auto &entry : current) {
        const bool fixed = protected_entry(entry, "nvs", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS) ||
                           protected_entry(entry, "otadata", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA) ||
                           protected_entry(entry, "phy_init", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_PHY) ||
                           protected_entry(entry, "factory", ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY);
        bool remove = old_app && (entry.pos.offset == old_app->pos.offset ||
            (old_record && app_display_partition::belongs_to(entry, old_app->pos.offset)));
        for (const auto &data : old_data) remove = remove || entry.pos.offset == data.pos.offset;
        const bool saved = std::any_of(saved_nvs.begin(), saved_nvs.end(), [&](const auto *nvs) {
            return nvs && nvs->pos.offset == entry.pos.offset;
        });
        if (fixed || !remove || keep || saved) retained.push_back(entry);
        else if (old_record) plan->replaced.push_back(entry);
    }
    std::sort(retained.begin(), retained.end(), [](const auto &a, const auto &b) { return a.pos.offset < b.pos.offset; });

    const uint32_t pool_begin = factory_it->pos.offset + factory_it->pos.size;
    const auto allocate = [&](const std::vector<esp_partition_info_t> &entries, uint32_t size,
                              uint32_t alignment, uint32_t preferred, uint32_t *address) {
        std::vector<PoolRange> occupied;
        for (const auto &entry : entries) occupied.push_back({entry.pos.offset, entry.pos.size});
        return allocate_pool_range(occupied, pool_begin, flash_size, size, alignment, preferred, address);
    };
    uint32_t app_start = 0;
    if (!allocate(retained, app_size, kAppAlignment, old_app && !keep ? old_app->pos.offset : 0, &app_start)) {
        install_error = "Not enough space. Remove app";
        return false;
    }

    uint8_t subtype = old_record ? old_record->subtype : static_cast<uint8_t>(ESP_PARTITION_SUBTYPE_APP_OTA_0);
    if (!old_record || keep) {
        bool subtype_used[16] = {};
        for (const auto &entry : retained) {
            if (dynamic_app(entry)) subtype_used[entry.subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN] = true;
        }
        if (subtype_used[subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN]) {
            bool found = false;
            for (uint8_t n = 0; n < 16; ++n) {
                if (!subtype_used[n]) {
                    subtype = static_cast<uint8_t>(ESP_PARTITION_SUBTYPE_APP_OTA_MIN + n);
                    found = true;
                    break;
                }
            }
            if (!found) return false;
        }
    }

    const auto available_app_label = [&](const char *label) {
        if (std::any_of(retained.begin(), retained.end(), [&](const auto &entry) {
                return same_label(entry, label);
            })) return false;
        for (int i = 0; i < app.install_partition_count; ++i)
            if (!strcmp(app.install_partitions[i].label, label)) return false;
        return true;
    };
    char label[16] = {};
    if (old_record && !keep) {
        strncpy(label, old_record->label, sizeof(label) - 1);
    } else if (available_app_label(APP_PARTITION_NAME)) {
        strncpy(label, APP_PARTITION_NAME, sizeof(label) - 1);
    } else {
        for (unsigned n = 1; n < 100 && !label[0]; ++n) {
            char candidate[16] = {};
            snprintf(candidate, sizeof(candidate), "app%u", n);
            if (available_app_label(candidate)) strncpy(label, candidate, sizeof(label) - 1);
        }
    }
    if (!label[0]) return false;

    plan->entries = retained;
    plan->app = {};
    plan->app.magic = ESP_PARTITION_MAGIC;
    plan->app.type = ESP_PARTITION_TYPE_APP;
    plan->app.subtype = subtype;
    plan->app.pos.offset = app_start;
    plan->app.pos.size = app_size;
    strncpy(reinterpret_cast<char *>(plan->app.label), label, sizeof(plan->app.label) - 1);
    plan->entries.push_back(plan->app);
    plan->data.clear();
    plan->data_labels.clear();
    plan->previous_data_labels.clear();
    plan->preserved_nvs = 0;

    for (int i = 0; i < app.install_partition_count; ++i) {
        const auto &want = app.install_partitions[i];
        if (saved_nvs[i]) {
            plan->data.push_back(*saved_nvs[i]);
            plan->data_labels.emplace_back(reinterpret_cast<const char *>(saved_nvs[i]->label));
            plan->preserved_nvs |= 1u << i;
            continue;
        }
        // The Core owns unique physical labels. The boot table exposes the original labels to the app.
        char target_label[16];
        unsigned suffix = unsigned(i);
        do {
            if (suffix > 255) return false;
            snprintf(target_label, sizeof(target_label), "d%08x_%02x", unsigned(app_start), suffix++);
        } while (std::any_of(plan->entries.begin(), plan->entries.end(), [&](const auto &entry) {
                return same_label(entry, target_label);
            }));
        esp_partition_info_t data{};
        data.magic = ESP_PARTITION_MAGIC;
        data.type = ESP_PARTITION_TYPE_DATA;
        data.subtype = data_subtype(want.subtype);
        if (!align_up(want.partition_size, kSector, &data.pos.size) ||
            !allocate(plan->entries, data.pos.size, kSector, 0, &data.pos.offset)) {
            install_error = "Not enough space. Remove app";
            return false;
        }
        strncpy(reinterpret_cast<char *>(data.label), target_label, sizeof(data.label) - 1);
        plan->data.push_back(data);
        plan->data_labels.push_back(target_label);
        plan->entries.push_back(data);
    }
    if (separate_display) {
        esp_partition_info_t display{};
        const auto name = app_display_partition::label(app_start);
        if (std::any_of(plan->entries.begin(), plan->entries.end(), [&](const auto &e) { return same_label(e, name.data()); }) ||
            !allocate(plan->entries, display_bytes, kSector, 0, &display.pos.offset)) return false;
        display.magic = ESP_PARTITION_MAGIC;
        display.type = ESP_PARTITION_TYPE_DATA;
        display.subtype = app_display_partition::subtype;
        display.pos.size = display_bytes;
        memcpy(display.label, name.data(), name.size());
        plan->display = display;
        plan->entries.push_back(display);
    }
    std::sort(plan->entries.begin(), plan->entries.end(), [](const auto &a, const auto &b) {
        return a.pos.offset < b.pos.offset;
    });
    for (size_t i = 1; i < plan->entries.size(); ++i) {
        if (plan->entries[i - 1].pos.offset + plan->entries[i - 1].pos.size > plan->entries[i].pos.offset)
            return false;
    }
    if (!normalize_ota_subtypes(&plan->entries)) return false;
    if (plan->entries.size() >= ESP_PARTITION_TABLE_MAX_LEN / sizeof(esp_partition_info_t))
        return false;
    for (const auto &entry : plan->entries) {
        if (same_label(entry, label)) { plan->app.subtype = entry.subtype; break; }
    }
    if (display_bytes && !separate_display) plan->display = plan->app;
    plan->previous_entries = std::move(current);
    if (keep) {
        strncpy(plan->previous_label, old_record->label, sizeof(plan->previous_label) - 1);
        for (size_t i = 0; i < old_record->data_count; ++i) {
            const char *old_label = old_record->data_labels[i];
            if (std::find(plan->data_labels.begin(), plan->data_labels.end(), old_label) == plan->data_labels.end())
                plan->previous_data_labels.emplace_back(old_label);
        }
    }
    return true;
}

bool build_dynamic_table(const ManifestApp &app, uint32_t flash_size, DynamicPlan *plan,
                         bool keep_previous = false, uint32_t display_bytes = 0) {
    const char *previous_error = install_error;
    uint32_t legacy_alignment = kAppAlignment;
#if !defined(CONFIG_SECURE_BOOT_V1_ENABLED) || !CONFIG_SECURE_BOOT_V1_ENABLED
    if (flash_size == 0x400000) legacy_alignment = kSector;
#endif
    // Both alignments are powers of two. The low bits give the remaining bytes
    // in the original slot. Use a separate gap first if the cards would spill over.
    const uint32_t padding = (0u - app.app_image_size) & (legacy_alignment - 1);
    const bool separate_first = display_bytes > padding;
    if (plan_app_partitions(app, flash_size, plan, keep_previous, display_bytes, separate_first)) return true;
    if (!plan || !display_bytes) return false;
    *plan = DynamicPlan{};
    if (!plan_app_partitions(app, flash_size, plan, keep_previous, display_bytes, !separate_first)) return false;
    install_error = previous_error;
    return true;
}

bool write_dynamic_table(const std::vector<esp_partition_info_t> &entries)
{
    uint32_t flash_size = 0;
    if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK || !valid_table_geometry(entries, flash_size) ||
        !recovery_boundaries_match(entries)) return false;
    if (entries.size() > (ESP_PARTITION_TABLE_MAX_LEN / sizeof(esp_partition_info_t)) - 1) return false;
    std::unique_ptr<partition_table::RawTable> table(new (std::nothrow) partition_table::RawTable);
    if (!table) return false;
    auto *raw = reinterpret_cast<uint8_t *>(table->data());
    memset(raw, 0xff, sizeof(*table));
    memcpy(raw, entries.data(), entries.size() * sizeof(esp_partition_info_t));
    auto *md5 = table->data() + entries.size();
    md5->magic = ESP_PARTITION_MAGIC_MD5;
    psa_hash_operation_t md5_hash = PSA_HASH_OPERATION_INIT;
    if (psa_hash_setup(&md5_hash, PSA_ALG_MD5) != PSA_SUCCESS ||
        psa_hash_update(&md5_hash, raw, entries.size() * sizeof(esp_partition_info_t)) != PSA_SUCCESS) {
        psa_hash_abort(&md5_hash);
        return false;
    }
    uint8_t digest[16] = {};
    size_t digest_size = 0;
    if (psa_hash_finish(&md5_hash, digest, sizeof(digest), &digest_size) != PSA_SUCCESS || digest_size != sizeof(digest)) {
        psa_hash_abort(&md5_hash);
        return false;
    }
    memcpy(reinterpret_cast<uint8_t *>(md5) + ESP_PARTITION_MD5_OFFSET, digest, sizeof(digest));
    int count = 0;
    if (esp_partition_table_verify(table->data(), true, &count) != ESP_OK ||
        count <= 0 || static_cast<size_t>(count) > table->size()) return false;
    return partition_table::Write(raw, sizeof(*table));
}
} // namespace

static bool fetch_manifest(const char *url, ManifestIndex *out, const char *body,
                           const InstallTask *task, ManifestApp *ota = nullptr)
{
    market_retry_install_receipt();
    manifest_account_required = false;manifest_catalog_changed=false;
    if (!url || (!out && !ota)) return false;
    // 设备令牌只发往对应的 Hub 目录或 OTA 入口。
    const auto endpoint = [url](const char *trusted) {
        const size_t length = strlen(trusted);
        return !strncmp(url, trusted, length) && (url[length] == '\0' || url[length] == '?');
    };
    const char *search=PLATFORM_BASE_URL "/api/v1/device/search";
    if (ota ? !endpoint(DEVICE_OTA_URL) : (!endpoint(MARKET_DEVICE_INDEX_URL) && !endpoint(search))) return false;
    if(body&&(!endpoint(search)||strlen(body)>1535))return false;
    // 设备市场没有匿名降级路径；公开/私有只表示应用可见范围。
    char token[513] = {};
    if (!market_auth_get(token, sizeof(token))) {
        manifest_account_required = true;
        manifest_clear(out);
        return false;
    }
    uint64_t user = 0, device = 0;
    if (task && (!market_auth_token_binding(token, user, device) || !task->belongs_to(user, device)))
        return false;
#if XIAOKE_CARD_ARTWORK
    std::string art_url;
    if (!ota) {
        art_url = std::string(url) + (strchr(url, '?') ? "&" : "?") + "card_icons=" + std::to_string(device_card_icon_side());
        if (art_url.size() >= MANIFEST_URL_LEN) return false;
        url = art_url.c_str();
    }
#endif
    HttpGet http(url, 0, 0, token, body);
    if (!http.open(false)) {
        manifest_catalog_changed=http.status()==409;
        // 只相信 Hub TLS 请求明确返回的 401；超时、证书失败或 5xx
        // 不能误撤销账户连接。重新配对后才再次获取私有清单。
        if (http.status() == 401) {
            manifest_account_required = market_auth_clear_if(token);
            manifest_clear(out);
        }
        return false;
    }
    // 设备每页只请求 8 项。给无 PSRAM 的板卡保留 TLS/Wi-Fi 堆空间，
    // 不为整个远端市场一次分配数百 KiB，也不接受无限增长的响应。
    size_t limit = 64 * 1024;
#if XIAOKE_CARD_ARTWORK
    if (!ota) limit += MANIFEST_MAX_APPS * CardIcon::encoded_size(device_card_icon_side());
#endif
    if (http.body_size() > int64_t(limit - 1)) return false;
    const size_t capacity = http.body_size() > 0 ? size_t(http.body_size()) + 2 : limit;
    std::unique_ptr<char, decltype(&free)> json(static_cast<char *>(malloc(capacity)), free);
    if (!json) return false;
    size_t used = 0;
    for (;;) {
        const int count = http.read(json.get() + used, static_cast<int>(std::min<size_t>(4096, capacity - used - 1)));
        if (count < 0) return false;
        if (!count) break;
        used += static_cast<size_t>(count);
        if (used >= capacity - 1) return false;
    }
    if (!http.complete() || !market_auth_is_current(token)) return false;
    json.get()[used] = 0;
    uint32_t flash_size = 0;
    if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK) return false;
    const char *board = Board::GetInstance().name();
    if (ota) {
        const ManifestCoreProfile profile{http_base_code(), i18n_current_lang(), http_ui_theme()};
        if (!manifest_parse_ota(json.get(), flash_size, board, CONFIG_IDF_TARGET, XIAOKE_LAYOUT_ID, &profile, ota)) return false;
        if (ota->is_base && ota->ota_identity == XIAOKE_OTA_LEGACY && XIAOKE_OTA_IMAGE_IDENTITY != XIAOKE_OTA_LEGACY) return false;
    } else if (!manifest_parse(json.get(), flash_size, board, CONFIG_IDF_TARGET, XIAOKE_LAYOUT_ID, out)) {
        return false;
    }
    http.sync_clock_if_unset();
    return true;
}

bool http_fetch_manifest(const char *url, ManifestIndex *out, const char *body) {
    return fetch_manifest(url, out, body, nullptr);
}

bool http_fetch_title_glyphs(const title_glyphs::Request &request, title_glyphs::Reply &reply) {
    if (!request.count || request.count > title_glyphs::batch_size) return false;
    char token[513]{};
    if (!market_auth_get(token, sizeof(token))) return false;
    std::string url = std::string(PLATFORM_BASE_URL "/api/v1/device/title-glyphs?board_type=") +
        query_value::encode(Board::GetInstance().name()).c_str() +
        "&size=" + std::to_string(request.size) + "&codepoints=";
    for (size_t i = 0; i < request.count; ++i) {
        char cp[9];
        snprintf(cp, sizeof(cp), "%lx", static_cast<unsigned long>(request.codepoints[i]));
        if (i) url += ',';
        url += cp;
    }
    HttpGet http(url.c_str(), 0, 0, token, nullptr, 2500);
    if (!http.open(false) || http.body_size() < 0 || http.body_size() > int64_t(sizeof(reply.data))) return false;
    const size_t expected = size_t(http.body_size());
    reply.length = 0;
    while (reply.length < expected) {
        const int count = http.read(reinterpret_cast<char *>(reply.data + reply.length),
                                    int(expected - reply.length));
        if (count <= 0) return false;
        reply.length += size_t(count);
    }
    return http.complete() && market_auth_is_current(token);
}

const char *market_index_url()
{
    return MARKET_DEVICE_INDEX_URL;
}

const char *http_ui_theme()
{
#if defined(XIAOKE_UI_DARK) && XIAOKE_UI_DARK
    return "dark";
#else
    return Board::GetInstance().MonochromeDisplay() ? "mono" : "light";
#endif
}

const char *http_base_code()
{
    return CONFIG_XIAOKE_BASE_CODE;
}

const char *http_install_error() { return install_error; }
bool http_manifest_catalog_changed(){return manifest_catalog_changed;}
bool http_manifest_account_required() { return manifest_account_required; }

static bool legacy_storage_complete();

static constexpr uint8_t kTransitionCleanupProof[] = {'X', 'K', '2'};
static constexpr bool kTransitionLauncher = XIAOKE_OTA_IMAGE_IDENTITY == XIAOKE_OTA_LEGACY;

static bool matches_cleaned_transition(const ManifestApp &app, const PendingLayout &pending)
{
    return app.is_base && app.ota_identity == XIAOKE_OTA_LAUNCHER_CODE &&
           pending.version == PendingLayout::Staged && !pending.install_user && !pending.install_device &&
           !memcmp(pending.transition_cleanup_proof, kTransitionCleanupProof, sizeof(kTransitionCleanupProof)) &&
           same_install_release(app, pending.app_id, pending.release_version, pending.artifact_sha256);
}

static bool fetch_ota(ManifestApp *ota, const InstallTask *task, bool resume_cleaned_transition)
{
    using query_value::encode;
    if (kTransitionLauncher && ((!legacy_storage_complete() && !resume_cleaned_transition) ||
                               !wifi_manager_update_storage_ready() ||
                               !market_auth_update_storage_ready())) return false;
    const std::string url = std::string(DEVICE_OTA_URL) + "?board_type=" + encode(Board::GetInstance().name()) +
        "&base_code=" + encode(http_base_code()) + "&language=" + encode(i18n_current_lang()) + "&theme=" + encode(http_ui_theme()) +
        (kTransitionLauncher ? "&ota_identity=1%2C2&ota_cleanup=1" : "&ota_identity=2");
    return fetch_manifest(url.c_str(), nullptr, nullptr, task, ota);
}

bool http_check_ota(ManifestApp *ota, const InstallTask *task)
{
    return fetch_ota(ota, task, false);
}

uint8_t http_wifi_share_notice(const ManifestNVS &rule)
{
    const uint8_t fields = wifi_share_fields(rule);
    char ssid[33]{}, password[65]{};
    return fields && app_nvs::read_wifi(ssid, password, fields & kShareWifiPassword) ? fields : 0;
}

bool http_refresh_artifact(ManifestApp *artifact, CardIcon *icon, const InstallTask *task,
                           const AppManager *manager)
{
    if (!artifact) return false;
    if (artifact->is_base) {
        PendingLayout pending{};
        const bool resume_cleaned_transition = kTransitionLauncher && manager &&
            manager->load_pending_layout(&pending) && matches_cleaned_transition(*artifact, pending);
        std::unique_ptr<ManifestApp> current(new (std::nothrow) ManifestApp{});
        if (!current || !fetch_ota(current.get(), task, resume_cleaned_transition) || !current->is_base ||
            !same_install_release(*current, *artifact) ||
            (resume_cleaned_transition && !matches_cleaned_transition(*current, pending))) return false;
        *artifact = *current;
        return true;
    }
    // 签名 URL 过期后，按已确认的身份/版本/摘要取同一个发布物。
    // 版本可能含 '+'、'&' 等字符，因此所有查询值都编码后再拼接。
    using query_value::encode;
    const std::string url = std::string(market_index_url()) + "?board_type=" + encode(artifact->board) +
        "&app_id=" + encode(artifact->id) + "&release=" + encode(artifact->version) + "&sha256=" + encode(artifact->sha256) +
        "&language=" + encode(i18n_current_lang());
    std::unique_ptr<ManifestIndex> index(new (std::nothrow) ManifestIndex{});
    if (!index || !fetch_manifest(url.c_str(), index.get(), nullptr, task)) return false;
    const auto refresh = [&](const ManifestApp &candidate) {
        if (!same_install_release(candidate, *artifact)) return false;
        *artifact = candidate;
        return true;
    };
    for (int i = 0; i < index->count; ++i) if (refresh(index->apps[i])) {
#if XIAOKE_CARD_ARTWORK
        if (icon) *icon = index->card_icons[i];
#else
        (void)icon;
#endif
        return true;
    }
    return false;
}

static uint32_t layout_crc(const std::vector<esp_partition_info_t> &entries) {
    return esp_crc32_le(0, reinterpret_cast<const uint8_t *>(entries.data()),
                        entries.size() * sizeof(entries.front()));
}

static bool planned_layout_pending(const PendingLayout &pending,
                                   const std::vector<esp_partition_info_t> &current) {
    return pending.planned_table_crc &&
           (pending.planned_table_crc != pending.original_table_crc || !pending.write_started) &&
           layout_crc(current) == pending.original_table_crc;
}

static bool erase_installed_partition(const esp_partition_info_t &entry) {
    // Yield between flash blocks so the display and idle tasks can run.
    constexpr uint32_t block_size = 0x10000;
    const uint32_t end = entry.pos.offset + entry.pos.size;
    for (uint32_t address = entry.pos.offset; address < end;) {
        const uint32_t bytes = std::min(end - address, block_size - address % block_size);
        if (esp_flash_erase_region(nullptr, address, bytes) != ESP_OK) return false;
        address += bytes;
        vTaskDelay(1);
    }
    return true;
}

// Scratch is outside the published layout. Before the table switch, the
// allocator may use part of the original unregistered placeholder as well.
static bool erase_package_cache(const PendingLayout &pending, bool discard_split_slot = false) {
    if (!pending.cache_size) return !pending.cached_in_app_slot;
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    uint32_t flash = 0;
    std::vector<esp_partition_info_t> current;
    if (!factory || esp_flash_get_size(nullptr, &flash) != ESP_OK || !read_current_table(&current, flash)) return false;
    const bool original = layout_crc(current) == pending.original_table_crc;
    if (discard_split_slot && !original) return false;
    const auto safe = [&](uint32_t start, uint32_t size) {
        if (!size || (start % kSector) || (size % kSector) || start < factory->address + factory->size ||
            start > flash || size > flash - start) return false;
        for (const auto &entry : current) {
            if (start >= entry.pos.offset + entry.pos.size || entry.pos.offset >= start + size) continue;
            if (!discard_split_slot || !original || !dynamic_app(entry) || !same_label(entry, APP_PARTITION_NAME)) return false;
            auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
            if (!registry || !app_registry_load(registry.get())) return false;
            for (size_t i = 0; i < registry->count; ++i)
                if (same_label(entry, registry->apps[i].label) || registry->apps[i].address == entry.pos.offset) return false;
        }
        return true;
    };
    const bool split = discard_split_slot && pending.cached_in_app_slot;
    if (!safe(pending.cache_address, pending.cache_size) ||
        (split && (pending.size <= kSector || !safe(pending.address, pending.size)))) return false;
    esp_partition_info_t range{};
    range.pos = {pending.cache_address, pending.cache_size};
    if (!erase_installed_partition(range)) return false;
    if (!split) return true;
    // The header sector is fetched into scratch, never into the future slot.
    range.pos = {pending.address + kSector, pending.size - kSector};
    return erase_installed_partition(range);
}

static bool claimed_by_app(const esp_partition_info_t &entry, const AppRegistry &registry,
                           const InstalledAppRecord *except = nullptr) {
    for (size_t i = 0; i < registry.count; ++i) {
        const auto &app = registry.apps[i];
        if (&app == except) continue;
        if ((entry.pos.offset < uint64_t(app.address) + app.size &&
             app.address < uint64_t(entry.pos.offset) + entry.pos.size) ||
            same_label(entry, app.label) || app_display_partition::belongs_to(entry, app.address)) return true;
        for (size_t j = 0; j < app.data_count; ++j)
            if (same_label(entry, app.data_labels[j])) return true;
    }
    return false;
}

// One offline migration for releases that retired slots and download buffers
// without erasing them. Run before any worker can acquire space in the pool.
namespace legacy_pool {
constexpr char marker[] = "pool_clean_v1";
constexpr char handoff[] = "xiaoke_handoff";
bool completed = false;

bool ready() {
    if (core_update_active()) return false;
    nvs_handle_t h;
    const auto opened = nvs_open(handoff, NVS_READONLY, &h);
    if (opened == ESP_ERR_NVS_NOT_FOUND) return true;
    if (opened != ESP_OK) return false;
    // Only an explicit NOT_FOUND is safe, including for malformed/partial jobs.
    bool idle = true;
    for (const char *key : {"layout_v3", "pending_v3", "install_phase"})
        if (nvs_find_key(h, key, nullptr) != ESP_ERR_NVS_NOT_FOUND) { idle = false; break; }
    nvs_close(h);
    return idle;
}

bool retire_marker() {
    nvs_handle_t h;
    auto err = nvs_open(handoff, NVS_READONLY, &h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK) return false;
    err = nvs_find_key(h, marker, nullptr);
    nvs_close(h);
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK || nvs_open(handoff, NVS_READWRITE_PURGE, &h) != ESP_OK) return false;
    err = nvs_erase_key(h, marker);
    if (err == ESP_OK) err = nvs_purge_all(h);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

bool confirmed(const std::vector<esp_partition_info_t> &entries, uint32_t begin) {
    // IDF caches the boot table. Reject stale, additional or missing ranges,
    // even if the on-flash table has a valid checksum.
    size_t count = 0;
    for (auto it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr);
         it; it = esp_partition_next(it)) {
        const auto *p = esp_partition_get(it);
        if (!p || p->flash_chip != esp_flash_default_chip ||
            std::none_of(entries.begin(), entries.end(), [&](const auto &e) {
                return same_label(e, p->label) && e.type == p->type && e.subtype == p->subtype &&
                       e.pos.offset == p->address && e.pos.size == p->size;
            })) {
            esp_partition_iterator_release(it);
            return false;
        }
        ++count;
    }
    if (count != entries.size()) return false;
    auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
    if (!registry || !app_registry_load(registry.get())) return false;
    // Every live program and resource must have exactly one owner. The only
    // unregistered slot in a fresh factory layout is the initial placeholder.
    size_t owned = 0;
    for (size_t i = 0; i < registry->count; ++i) {
        const auto &app = registry->apps[i];
        if (std::none_of(entries.begin(), entries.end(), [&](const auto &e) {
                return dynamic_app(e) && same_label(e, app.label) && e.pos.offset == app.address &&
                       e.pos.size == app.size && e.subtype == app.subtype;
            })) return false;
        ++owned;
        for (size_t j = 0; j < app.data_count; ++j) {
            if (std::none_of(entries.begin(), entries.end(), [&](const auto &e) {
                    return e.type == ESP_PARTITION_TYPE_DATA && e.pos.offset >= begin &&
                           same_label(e, app.data_labels[j]) && e.subtype != app_display_partition::subtype;
                })) return false;
            ++owned;
        }
        for (const auto &e : entries)
            if (app_display_partition::belongs_to(e, app.address)) ++owned;
    }
    const size_t dynamic = std::count_if(entries.begin(), entries.end(),
                                        [&](const auto &e) { return e.pos.offset >= begin; });
    return dynamic == owned || (!registry->count && dynamic == 1 &&
        std::any_of(entries.begin(), entries.end(), [&](const auto &e) {
            return dynamic_app(e) && same_label(e, APP_PARTITION_NAME) && e.pos.offset == begin;
        }));
}

bool sweep(std::vector<esp_partition_info_t> &entries, uint32_t begin, uint32_t end,
           void (*progress)(unsigned)) {
    std::sort(entries.begin(), entries.end(), [](const auto &a, const auto &b) {
        return a.pos.offset < b.pos.offset;
    });
    uint32_t free_bytes = end - begin;
    for (const auto &e : entries) if (e.pos.offset >= begin) free_bytes -= e.pos.size;
    if (!free_bytes) return true;
    std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[kSector]);
    if (!buffer) return false;
    const auto read = [&](uint32_t at) {
        return esp_flash_read(nullptr, buffer.get(), at, kSector) == ESP_OK;
    };
    const auto blank = [&] {
        return std::all_of(buffer.get(), buffer.get() + kSector, [](uint8_t b) { return b == 0xff; });
    };
    uint32_t cursor = begin, scanned = 0, next_percent = 0;
    bool changed = false;
    const auto gap = [&](uint32_t limit) {
        while (cursor < limit) {
            // Group adjacent dirty sectors within one 64 KiB erase block.
            const uint32_t stop = cursor + std::min(limit - cursor, kAppAlignment - cursor % kAppAlignment);
            uint32_t dirty = cursor;
            while (cursor < stop) {
                if (!read(cursor)) return false;
                const bool clean = blank();
                const uint32_t past = cursor + kSector;
                if (clean || past == stop) {
                    const uint32_t last = clean ? cursor : past;
                    if (dirty < last) {
                        changed = true;
                        if (esp_flash_erase_region(nullptr, dirty, last - dirty) != ESP_OK) return false;
                        for (uint32_t at = dirty; at < last; at += kSector)
                            if (!read(at) || !blank()) return false;
                    }
                    dirty = past;
                }
                cursor = past;
                scanned += kSector;
            }
            const unsigned percent = uint64_t(scanned) * 100 / free_bytes;
            if (changed && progress && (percent >= next_percent || percent == 100)) {
                progress(percent);
                next_percent = percent + 5;
            }
            vTaskDelay(1);
        }
        return true;
    };
    for (const auto &e : entries) {
        if (e.pos.offset < begin) continue;
        if (!gap(e.pos.offset)) return false;
        cursor = e.pos.offset + e.pos.size;
    }
    return gap(end) && scanned == free_bytes;
}
} // namespace legacy_pool

static bool legacy_storage_complete() { return legacy_pool::completed; }

void http_reclaim_legacy_storage(AppManager *manager, void (*progress)(unsigned)) {
    if (legacy_pool::completed || !manager || !manager->running_from_factory() || !legacy_pool::ready()) return;
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, "factory");
    uint32_t size = 0, physical = 0;
    std::vector<esp_partition_info_t> entries;
    if (!factory || factory != esp_ota_get_running_partition() ||
        esp_flash_get_size(nullptr, &size) != ESP_OK || !size || size % kSector ||
        esp_flash_get_physical_size(nullptr, &physical) != ESP_OK || size > physical ||
        !read_current_table(&entries, size)) return;
    const uint32_t begin = factory->address + factory->size;
    if (!legacy_pool::confirmed(entries, begin) || !legacy_pool::sweep(entries, begin, size, progress) ||
        !app_registry_retire_legacy_display() || !legacy_pool::retire_marker()) {
        ESP_LOGW(TAG, "Legacy storage cleanup deferred");
        return;
    }
    // The acknowledgment lasts only until reboot. Its removal from the
    // upgrade path requires no persistent compatibility key in the next build.
    legacy_pool::completed = true;
}

static bool remove_previous_layout(const PendingLayout &pending, bool &changed) {
    if (!pending.previous_label[0]) return true;
    uint32_t flash_size = 0;
    std::vector<esp_partition_info_t> current;
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (!factory || esp_flash_get_size(nullptr, &flash_size) != ESP_OK ||
        !read_current_table(&current, flash_size)) return false;
    const auto previous = std::find_if(current.begin(), current.end(), [&](const auto &entry) {
        return dynamic_app(entry) && same_label(entry, pending.previous_label);
    });
    auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
    if (!registry || !app_registry_load(registry.get())) return false;
    const uint32_t previous_address = previous == current.end() ? 0 : previous->pos.offset;
    const auto retired = [&](const auto &entry) {
        if (dynamic_app(entry) && same_label(entry, pending.previous_label)) return true;
        if (entry.pos.offset >= factory->address + factory->size &&
            app_display_partition::belongs_to(entry, previous_address)) return true;
        if (entry.type == ESP_PARTITION_TYPE_DATA && entry.pos.offset >= factory->address + factory->size)
            for (size_t i = 0; i < pending.previous_data_count; ++i)
                if (same_label(entry, pending.previous_data_labels[i])) return true;
        return false;
    };
    const uint32_t pool_begin = factory->address + factory->size;
    if (std::any_of(current.begin(), current.end(), [&](const auto &entry) {
            return retired(entry) && (entry.pos.offset < pool_begin ||
                                      claimed_by_app(entry, *registry) || same_label(entry, pending.app_label));
        })) return false;
    for (const auto &entry : current)
        if (retired(entry) && !erase_installed_partition(entry)) return false;
    const auto past = std::remove_if(current.begin(), current.end(), retired);
    if (past == current.end()) return true;
    current.erase(past, current.end());
    changed = normalize_ota_subtypes(&current) && write_dynamic_table(current);
    return changed;
}

static bool install_matches_registry(const PendingLayout &pending, const InstalledAppRecord *app) {
    return app && app->address == pending.address && !strcmp(app->label, pending.app_label) &&
           !strcmp(app->version, pending.release_version) &&
           !memcmp(app->install_id, pending.receipt_nonce, sizeof(app->install_id)) &&
           std::any_of(std::begin(app->install_id), std::end(app->install_id),
                       [](uint8_t byte) { return byte != 0; });
}

static bool app_install_committed(const PendingLayout &pending) {
    auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
    if (!registry || !app_registry_load(registry.get())) return false;
    const auto *app = app_registry_find(*registry, pending.app_id);
    return install_matches_registry(pending, app);
}

static bool complete_app_install(AppManager *manager,
                                 const PendingLayout &pending, const esp_partition_t *factory,
                                 bool &restart, InstallProgress progress, void *context,
                                 bool send_receipt = true) {
    bool table_changed = false;
    if (pending.previous_label[0] && strcmp(pending.previous_label, pending.app_label) &&
        !app_registry_forget_display(pending.previous_label)) return false;
    if (!erase_package_cache(pending) || !remove_previous_layout(pending, table_changed) ||
        esp_ota_set_boot_partition(factory) != ESP_OK) return false;
    if (!market_stage_install_receipt(pending, manager) || !manager->clear_install_request(true)) {
        install_error = "Cannot save request";
        return false;
    }
    if (!local_install_read && send_receipt && pending.install_user)
        market_retry_install_receipt();
    restart = table_changed || (pending.previous_label[0] &&
              esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_ANY, pending.previous_label));
    if (restart && progress) progress("Installed / restart", 100, context);
    return true;
}

void http_recover_committed_install(AppManager *manager) {
    if (!manager || !manager->running_from_factory() || core_update_active()) return;
    PendingLayout pending{};
    if (!partition_table::CurrentChecksummed()) return;
    bool absent;
    const bool staged = manager->load_pending_layout(&pending, &absent);
    if (!staged && !absent) return;
    if (staged && pending.version == PendingLayout::Removing) {
        http_uninstall_artifact(pending.app_id, manager);
        return;
    }
    bool phase_read;
    const bool cancelling = manager->cancellation_requested(&phase_read);
    if (!phase_read) return;
    if (cancelling) {
        http_cancel_install(manager);
        return;
    }
    if (!staged) return;
    if (pending.version == PendingLayout::Downloading) {
        if (erase_package_cache(pending, true)) manager->clear_pending_layout();
        return;
    }
    if (!app_install_committed(pending)) return;
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (!factory) return;
    bool restart = false;
    if (!complete_app_install(manager, pending, factory, restart, nullptr, nullptr, false))
        ESP_LOGW(TAG, "Committed installation still needs finalization");
    else if (restart)
        esp_restart();
}

bool http_install_artifact(const ManifestApp &app, AppManager *manager, bool &restart,
                           InstallProgress progress,
                           void *context, const std::atomic<bool> *cancel, bool replace,
                           const InstallTask *task, bool *app_committed, const CardIcon *install_icon)
{
    restart = false;
    if (app_committed) *app_committed = false;
    struct CancelScope { ~CancelScope() { install_cancel = nullptr; } } cancellation;
    install_cancel = cancel;
    install_error = kInstallDownloadFailed;
    uint32_t flash_size = 0;
    if (!manager || !manager->running_from_factory() || esp_flash_get_size(nullptr, &flash_size) != ESP_OK ||
        !manifest_validate_artifact(&app, flash_size, Board::GetInstance().name(), CONFIG_IDF_TARGET, XIAOKE_LAYOUT_ID)) return false;
    if (install_cancelled()) return false;
    const auto current_binding = [task] {
        if (!task) return true;
        uint64_t user = 0, device = 0;
        if (market_auth_binding(user, device) && task->belongs_to(user, device)) return true;
        install_error = "Registration changed. Cancel installation";
        return false;
    };
    if (!current_binding()) return false;
    if (core_update_active()) {
        install_error = "Restart to finish Core update";
        return false;
    }
    const bool core = app.is_base;
    const auto *recovery = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (core && (!recovery || app.install_partition_count || app.app_image_size > recovery->size)) {
        install_error = "Core exceeds factory. Full recovery required";
        return false;
    }
    if (!partition_table::CurrentChecksummed()) {
        ESP_LOGE(TAG, "Partition table cannot be verified; use USB recovery");
        install_error = "Restart to retry / USB recovery";
        return false;
    }

    PendingLayout pending{};
    bool absent;
    bool staged = manager->load_pending_layout(&pending, &absent);
    if ((!staged && !absent) || (staged && pending.version == PendingLayout::Removing)) return false;
    if (staged && !same_install_release(app, pending.app_id, pending.release_version, pending.artifact_sha256)) {
        install_error = "Finish or cancel pending install";
        return false;
    }
    if (staged && !core &&
        !same_install_owner(task, pending.install_user, pending.install_device)) return false;
    if (staged && pending.version == PendingLayout::Downloading) {
        if (!erase_package_cache(pending, true) || !manager->clear_pending_layout()) return false;
        staged = false;
    }
    if (staged && !core && recovery && app_install_committed(pending)) {
        if (app_committed) *app_committed = true;
        return complete_app_install(manager, pending, recovery, restart, progress, context);
    }

    const bool transitioning = kTransitionLauncher && core && app.ota_identity == XIAOKE_OTA_LAUNCHER_CODE;
    if (transitioning && (staged ? !matches_cleaned_transition(app, pending) : !legacy_storage_complete()))
        return false;
    InstallPackageCache package(app, kPartitionTableOffset);
    package.encrypted = recovery && recovery->encrypted;
    const bool online = !local_install_read;
    const auto *cache = online ? &package : nullptr;
    DynamicPlan plan;
    bool needs_table = !staged;
    if (staged) {
        std::vector<esp_partition_info_t> current;
        if (!read_current_table(&current, flash_size)) return false;
        const auto current_crc = layout_crc(current);
        needs_table = current_crc != pending.planned_table_crc || pending.version == PendingLayout::Replacing;
        if (needs_table && current_crc != pending.original_table_crc) return false;
        if (online) {
            if (pending.cached_in_app_slot) {
                if (!pending.address || pending.address > flash_size || pending.size > flash_size - pending.address ||
                    app.app_image_size > pending.size) return false;
                package.use_empty_slot(pending.address);
                if (!package.app_slot) return false;
            }
            package.address = pending.cache_address;
            if (!recovery || !package.size || package.size != pending.cache_size ||
                package.address < recovery->address + recovery->size ||
                package.address % kSector || package.address > flash_size ||
                package.size > flash_size - package.address) return false;
        } else if (pending.cache_size) return false;
    }
    if (needs_table) {
        // Plan the same durable display storage for both installation sources.
        // Keep room for an icon even if a catalog response temporarily omits it.
        CardIcon slot;
        slot.state = CardIcon::Missing;
        const uint32_t display_bytes = core ? 0 : local_display::required_space(app, install_icon ? &slot : nullptr);
        const auto try_layout = [&](bool keep_previous, uint32_t bytes) {
            DynamicPlan candidate;
            if (!build_dynamic_table(app, flash_size, &candidate, keep_previous, bytes)) return false;
            if (staged) {
                if (layout_crc(candidate.entries) != pending.planned_table_crc) return false;
            } else if (online) {
                auto scratch = package;
                if (!recovery || !find_install_cache(candidate, recovery->address + recovery->size, flash_size, scratch)) {
                    install_error = "Not enough space. Remove app";
                    return false;
                }
                package = scratch;
            }
            plan = std::move(candidate);
            return true;
        };
        const auto planned = [&](bool keep_previous) {
            // Artwork must never force destructive replacement or prevent an install.
            return try_layout(keep_previous, display_bytes) ||
                   (display_bytes && try_layout(keep_previous, 0));
        };
        if (!planned(true)) {
            if (!planned(false)) return false;
            if (!replace) {
                install_error = kInstallReplaceRequired;
                return false;
            }
        }
        // A successful fallback consumes the error from the rejected layout.
        install_error = kInstallDownloadFailed;
    }
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (!factory || !current_binding()) return false;

    /*
     * esp_ota_begin() 在 IDF 6.0.x 内部会调用 esp_partition_verify()，
     * 因而不能把“尚未加载到分区缓存”的临时 descriptor 传给它。安装被
     * 明确拆成两次启动：第一次只提交动态表并保留 factory 启动；factory
     * 重启后 IDF 重新加载分区表，第二次才使用真实 esp_partition_t 写镜像。
     * 用户确认的任务与动态布局分别持久化。
     */
    if (needs_table && !staged) {
        pending = PendingLayout{};
        if (online) {
            pending.cache_address = package.address;
            pending.cache_size = package.size;
            pending.cached_in_app_slot = package.app_slot != 0;
        }
        esp_fill_random(pending.receipt_nonce, sizeof(pending.receipt_nonce));
        if (task && !core) {
            pending.install_user = task->user;
            pending.install_device = task->device;
        }
        strncpy(pending.app_id, app.id, sizeof(pending.app_id) - 1);
        strncpy(pending.release_version, app.version, sizeof(pending.release_version) - 1);
        strncpy(pending.artifact_sha256, app.sha256, sizeof(pending.artifact_sha256) - 1);
        strncpy(pending.app_label, reinterpret_cast<const char *>(plan.app.label), sizeof(pending.app_label) - 1);
        pending.subtype = plan.app.subtype;
        pending.address = plan.app.pos.offset;
        pending.size = plan.app.pos.size;
        pending.planned_table_crc = layout_crc(plan.entries);
        pending.original_table_crc = layout_crc(plan.previous_entries);
        pending.data_count = static_cast<uint8_t>(app.install_partition_count);
        pending.preserved_nvs = plan.preserved_nvs;
        for (int i = 0; i < app.install_partition_count; ++i)
            strncpy(pending.data_labels[i], plan.data_labels[static_cast<size_t>(i)].c_str(), sizeof(pending.data_labels[i]) - 1);
        strncpy(pending.previous_label, plan.previous_label, sizeof(pending.previous_label) - 1);
        pending.previous_data_count = plan.previous_data_labels.size();
        for (size_t i = 0; i < pending.previous_data_count; ++i)
            strncpy(pending.previous_data_labels[i], plan.previous_data_labels[i].c_str(),
                    sizeof(pending.previous_data_labels[i]) - 1);
        if (online) {
            pending.version = PendingLayout::Downloading;
            if (!manager->save_pending_layout(pending)) return false;
        }
    }
    const auto verify_source = [&]() -> bool {
        if (online && !staged) {
            if (const auto *error = verify_merged_sha256(app, progress, context, cache)) {
                if (!install_cancelled()) install_error = error;
                return false;
            }
        }

        if (app.app_source_offset) {
            std::unique_ptr<partition_table::RawTable> source_table(new (std::nothrow) partition_table::RawTable);
            if (!source_table) return false;
            if (!fetch_exact(app.bin_url, kPartitionTableOffset, sizeof(*source_table),
                             reinterpret_cast<uint8_t *>(source_table->data()), cache)) {
                ESP_LOGE(TAG, "could not fetch merged image source partition table");
                return false;
            }
            if (!source_table_matches(*source_table, app)) {
                ESP_LOGE(TAG, "merged image source partition table does not match install metadata");
                install_error = kInstallVerificationFailed;
                return false;
            }
        }
        if (!online) {
            if (const auto *error = verify_merged_sha256(app, progress, context, nullptr)) {
                if (!install_cancelled()) {
                    install_error = error;
                    ESP_LOGE(TAG, "%s", error);
                }
                return false;
            }
        }
        return true;
    };
    if (!verify_source() || !current_binding() || esp_ota_set_boot_partition(factory) != ESP_OK) {
        if (pending.version == PendingLayout::Downloading && erase_package_cache(pending, true))
            manager->clear_pending_layout();
        return false;
    }
    if (needs_table) {
        if (progress) progress("Prepare storage", 0, context);
        if (install_cancelled() || !current_binding()) return false;
        pending.write_started = !plan.replaced.empty();
        pending.version = pending.write_started ? PendingLayout::Replacing : PendingLayout::Staged;
        // The source is verified and the legacy sweep finished before this task acquired storage.
        // Keep that proof only in this OTA layout, which factory promotion purges.
        if (transitioning)
            memcpy(pending.transition_cleanup_proof, kTransitionCleanupProof, sizeof(kTransitionCleanupProof));
        if (!manager->save_pending_layout(pending)) {
            install_error = "Cannot save download request";
            return false;
        }
        for (const auto &entry : plan.replaced)
            if (!erase_installed_partition(entry)) return false;
        if (pending.version == PendingLayout::Replacing) {
            // The replacement journal must own the old slot before invalidating its cache.
            if (!app_registry_forget_display(pending.app_label)) return false;
            pending.version = PendingLayout::Staged;
            if (!manager->save_pending_layout(pending)) return false;
        }
        if (!write_dynamic_table(plan.entries)) {
            ESP_LOGE(TAG, "writing generated partition table failed; recover with Web Serial full.bin");
            return false;
        }
        // The verified table now owns the display area, including on cancellation.
        // IDF still exposes the previous table until restart. Use only the freshly
        // allocated range, never a partition looked up by its old label.
        if (plan.display.pos.size && install_icon && install_icon->state == CardIcon::Available &&
            !install_cancelled()) {
            const auto &entry = plan.display;
            esp_partition_t storage = *factory;
            storage.type = static_cast<decltype(storage.type)>(entry.type);
            storage.subtype = static_cast<decltype(storage.subtype)>(entry.subtype);
            storage.address = entry.pos.offset;
            storage.size = entry.pos.size;
            storage.encrypted = factory->encrypted && entry.type == ESP_PARTITION_TYPE_APP;
            memcpy(storage.label, entry.label, sizeof(entry.label));
            // Even an unchanged placeholder must be journalled before its first write.
            const bool same_table = pending.planned_table_crc == pending.original_table_crc;
            bool owned = !same_table || pending.write_started;
            if (!owned) {
                pending.write_started = 1;
                owned = manager->save_pending_layout(pending);
            }
            if (owned && !local_display::stage_icon(&storage, app, pending.receipt_nonce, *install_icon))
                ESP_LOGW(TAG, "Artwork unavailable before restart");
        }
        if (install_cancelled() || !manager->set_install_phase(InstallPhase::Restart) ||
            install_cancelled())
            return false;
        restart = true;
        if (progress) progress("Restart Core", 100, context);
        return true;
    }

    const esp_partition_t *target_app = manager->find_app_partition(pending.app_label);
    if (!target_app || target_app->subtype != pending.subtype || target_app->address != pending.address ||
        target_app->size != pending.size || pending.data_count != app.install_partition_count)
        return false;
    if (!pending.write_started && pending.planned_table_crc &&
        pending.planned_table_crc == pending.original_table_crc) {
        if (install_cancelled()) return false;
        pending.write_started = true;
        if (!manager->save_pending_layout(pending)) return false;
    }
    if (!current_binding()) return false;
    if (package.app_slot) {
        if (target_app->address != package.app_slot || !finish_cached_app(app, package, target_app, progress, context)) return false;
    } else {
        if (!manager->begin_write(target_app, app.app_image_size)) return false;
        const char *stage = core && cache ? "Verify package" : "Install app";
        if (!stream(app.bin_url, app.app_source_offset, app.app_image_size, write_app, manager, progress, context, stage, true, cache) || !manager->finish_write(app.app_sha256)) {
            manager->abort_write();
            return false;
        }
    }

    if (core) {
        // Only a fully verified, durable staging image can replace factory.
        // Do not register it as a user App or clear its request before reboot.
        if (!core_update_prepare(app, target_app) || esp_ota_set_boot_partition(target_app) != ESP_OK) {
            install_error = "Core update pending. Restart to retry";
            return false;
        }
        restart = true;
        if (progress) progress("Restart Core", 100, context);
        return true;
    }

    /* 第二次启动后使用已加载的新表；资源写入失败仍留在 factory。 */
    for (int i = 0; i < app.install_partition_count; ++i) {
        const auto &source = app.install_partitions[i];
        const auto *target = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, data_subtype(source.subtype), pending.data_labels[i]);
        if (!target || target->address < factory->address + factory->size || target->size != source.partition_size) return false;
        const bool nvs_partition = !strcmp(source.subtype, "nvs");
        const bool preserved = pending.preserved_nvs & (1u << i);
        if (preserved) {
            if (!nvs_partition) return false;
        } else {
            if (esp_partition_erase_range(target, 0, target->size) != ESP_OK) return false;
            DataWriter writer{target};
            if (psa_hash_setup(&writer.hash, PSA_ALG_SHA_256) != PSA_SUCCESS ||
                (source.copy_size && !stream(app.bin_url, source.source_offset, source.copy_size, write_data, &writer, progress, context, "Install resources", true, cache)) ||
                !hash_matches(&writer.hash, source.sha256)) return false;
        }
        const bool share_settings = online && task && task->allows_sharing(settings_share_fields(app.nvs));
        if (!preserved && (!online || share_settings) &&
            nvs_partition && !strcmp(source.label, app.nvs.partition) &&
            !install_cancelled() && current_binding())
            app_nvs::seed(target, app.nvs, i18n_current_lang(), http_ui_theme(), share_settings);
    }
    const char *data_labels[MANIFEST_MAX_INSTALL_PARTITIONS] = {};
    for (int i = 0; i < app.install_partition_count; ++i) data_labels[i] = pending.data_labels[i];
    if (install_cancelled() || !current_binding()) return false;
    if (!local_display::save(target_app, app, pending.receipt_nonce, install_icon, false))
        ESP_LOGW(TAG, "Installed artwork unavailable; allow catalog backfill");
    if (!manager->record_install(app, pending.app_label, pending.subtype,
                                  pending.address, pending.size, data_labels,
                                  static_cast<size_t>(app.install_partition_count), pending.receipt_nonce)) {
        ESP_LOGE(TAG, "installed image validation succeeded but registry could not be saved");
        return false;
    }
    if (app_committed) *app_committed = true;
    return complete_app_install(manager, pending, factory, restart, progress, context);
}

bool local_install_artifact(const ManifestApp &app, AppManager *manager, LocalInstallRead read,
                            InstallProgress progress, void *context, const CardIcon *icon, bool replace)
{
    if (!manager || !read || local_install_read || app.is_base) return false;
    local_install_read = read;
    local_install_context = context;
    bool restart = false;
    const bool ok = http_install_artifact(app, manager, restart, progress, context, nullptr, replace, nullptr, nullptr, icon);
    local_install_read = nullptr;
    local_install_context = nullptr;
    return ok;
}

bool http_cancel_install(AppManager *manager, bool *completed)
{
    if (completed) *completed = false;
    if (!manager || !manager->running_from_factory()) return false;
    if (core_update_active()) return false;
    PendingLayout pending{};
    bool absent;
    if (!manager->load_pending_layout(&pending, &absent)) return absent && manager->clear_install_request();
    if (pending.version == PendingLayout::Removing) return false;
    auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
    if (!registry || !app_registry_load(registry.get())) return false;
    const auto *registered = app_registry_find(*registry, pending.app_id);
    const bool committed = install_matches_registry(pending, registered);
    if (committed) {
        const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
        bool restart = false;
        if (!factory || !complete_app_install(manager, pending, factory, restart, nullptr, nullptr, false)) return false;
        if (restart) esp_restart();
        if (completed) *completed = true;
        return true;
    }
    if (!manager->set_install_phase(InstallPhase::Cancelling)) return false;
    uint32_t flash_size = 0;
    std::vector<esp_partition_info_t> current, next, discarded;
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (!factory || esp_flash_get_size(nullptr, &flash_size) != ESP_OK || !read_current_table(&current, flash_size)) return false;
    const bool original = layout_crc(current) == pending.original_table_crc;
    if (pending.version == PendingLayout::Downloading || (planned_layout_pending(pending, current) && !pending.write_started))
        return erase_package_cache(pending, true) && manager->clear_install_request();
    // With the old table still live, a split download can already occupy a
    // different, unpublished slot. No entry in the old table will reclaim it.
    const bool unpublished_slot = original && pending.cached_in_app_slot &&
                                  pending.planned_table_crc != pending.original_table_crc;
    if (!erase_package_cache(pending, unpublished_slot)) return false;
    // An interrupted, confirmed in-place replacement can still have the old
    // table after its first erase. In that case the registry owns the old ranges.
    const auto *old = original && pending.write_started && registered && !pending.previous_label[0] ? registered : nullptr;
    const auto *replaced = !pending.previous_label[0] && registered &&
                           !strcmp(registered->label, pending.app_label) ? registered : nullptr;
    for (const auto &entry : current) {
        const uint32_t address = old ? old->address : pending.address;
        bool remove = same_label(entry, old ? old->label : pending.app_label);
        if (remove && (!dynamic_app(entry) || entry.pos.offset != address || entry.pos.size != (old ? old->size : pending.size))) return false;
        remove = remove || app_display_partition::belongs_to(entry, address);
        for (size_t i = 0; i < (old ? old->data_count : pending.data_count); ++i) {
            if (same_label(entry, old ? old->data_labels[i] : pending.data_labels[i])) {
                if (entry.type != ESP_PARTITION_TYPE_DATA) return false;
                if (pending.previous_label[0] && (pending.preserved_nvs & (1u << i))) continue;
                remove = true;
            }
        }
        if (remove && (entry.pos.offset < factory->address + factory->size || claimed_by_app(entry, *registry, replaced))) return false;
        (remove ? discarded : next).push_back(entry);
    }
    if (!normalize_ota_subtypes(&next) || esp_ota_set_boot_partition(factory) != ESP_OK) return false;
    for (const auto &entry : discarded)
        if (!erase_installed_partition(entry)) return false;
    if (!write_dynamic_table(next) ||
        (replaced && !app_registry_remove(pending.app_id)) ||
        !manager->clear_install_request()) return false;
    esp_restart();
    return true;
}

// Only an uncommitted transaction owned by this failed attempt may roll back.
// Once a receipt or a factory promotion owns it, keep its recovery path intact.
static void http_cleanup_failed_install(const ManifestApp &app, AppManager *manager, const InstallTask *task) {
    PendingLayout pending{};
    if (!manager || core_update_active()) return;
    bool absent;
    if (!manager->load_pending_layout(&pending, &absent)) {
        if (!absent) return;
        auto queued = std::unique_ptr<ManifestApp>(new (std::nothrow) ManifestApp{});
        InstallTask owner{};
        if (queued && manager->take_pending_install(queued.get(), &owner) &&
            same_install_owner(task, owner.user, owner.device) && same_install_request(*queued, app) &&
            manager->set_install_phase(InstallPhase::Cancelling))
            manager->clear_install_request();
        return;
    }
    if (pending.version == PendingLayout::Removing || !same_install_release(app, pending.app_id, pending.release_version, pending.artifact_sha256)) return;
    if (!app.is_base && !same_install_owner(task, pending.install_user, pending.install_device)) return;
    http_cancel_install(manager);
}

const char *http_handle_failed_install(const ManifestApp &app, AppManager *manager, const InstallTask *task,
                                       const char *error) {
    const bool replace = !strcmp(error, kInstallReplaceRequired);
    if (replace || !strcmp(error, "Not enough space. Remove app") || !strcmp(error, "App slots full. Remove one") ||
        !strcmp(error, "Resource conflict. Remove app")) {
        std::unique_ptr<ManifestApp> queued(new (std::nothrow) ManifestApp{});
        InstallTask owner{};
        if (!queued || !manager->take_pending_install(queued.get(), &owner)) return "storage";
        if (!same_install_request(*queued, app) || !same_install_owner(task, owner.user, owner.device)) return "pending";
        if (!manager->set_install_phase(replace ? InstallPhase::Replace : InstallPhase::Space)) return "storage";
        return replace ? "replace" : "space";
    }
    http_cleanup_failed_install(app, manager, task);
    if (!strcmp(error, kInstallChecksumMismatch)) return "checksum";
    if (!strcmp(error, "Finish or cancel pending install")) return "pending";
    return "install";
}

bool http_uninstall_artifact(const char *app_id, AppManager *manager)
{
    if (!app_id || !app_id[0] || !manager || !manager->running_from_factory()) return false;
    if (core_update_active()) return false;
    auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
    if (!registry || !app_registry_load(registry.get())) return false;
    const auto *record = app_registry_find(*registry, app_id);
    PendingLayout pending{};
    bool absent;
    const bool removing = manager->load_pending_layout(&pending, &absent);
    if (removing) {
        if (pending.version != PendingLayout::Removing || strcmp(pending.app_id, app_id)) return false;
        if (!record) {
            if (!manager->clear_pending_layout()) return false;
            esp_restart();
            return true;
        }
        if (strcmp(record->label, pending.app_label) || record->address != pending.address ||
            record->size != pending.size || memcmp(record->install_id, pending.receipt_nonce, sizeof(record->install_id))) return false;
    } else if (!absent || !record) return false;

    uint32_t flash_size = 0;
    std::vector<esp_partition_info_t> current;
    if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK || !read_current_table(&current, flash_size)) return false;
    std::vector<esp_partition_info_t> next;
    for (const auto &entry : current) {
        bool remove = same_label(entry, record->label);
        remove = remove || app_display_partition::belongs_to(entry, record->address);
        for (size_t i = 0; i < record->data_count; ++i) remove = remove || same_label(entry, record->data_labels[i]);
        if (!remove) next.push_back(entry);
    }
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    if (!factory || !manager->running_from_factory()) return false;
    // 注册表来自共享 NVS：即使记录损坏，也不得据 label 擦除固定恢复区。
    bool found_app = false;
    for (const auto &entry : current) {
        bool remove = same_label(entry, record->label);
        if (remove) {
            if (!dynamic_app(entry) || entry.pos.offset != record->address || entry.pos.size != record->size) return false;
            found_app = true;
        }
        remove = remove || app_display_partition::belongs_to(entry, record->address);
        for (size_t i = 0; i < record->data_count; ++i) {
            if (same_label(entry, record->data_labels[i])) {
                if (entry.type != ESP_PARTITION_TYPE_DATA) return false;
                remove = true;
            }
        }
        if (remove && (entry.pos.offset < factory->address + factory->size || claimed_by_app(entry, *registry, record))) return false;
    }
    if (found_app) {
        if (!normalize_ota_subtypes(&next)) return false;
    } else {
        // A prior attempt can commit the new table before the registry save
        // fails. Remove only the stale record once its ranges are gone.
        if (next.size() != current.size() || std::any_of(current.begin(), current.end(), [&](const auto &entry) {
            return uint64_t(entry.pos.offset) < uint64_t(record->address) + record->size &&
                   uint64_t(record->address) < uint64_t(entry.pos.offset) + entry.pos.size;
        })) return false;
    }
    if (esp_ota_set_boot_partition(factory) != ESP_OK) return false;
    if (!removing) {
        pending.version = PendingLayout::Removing;
        memcpy(pending.app_id, record->id, sizeof(pending.app_id));
        memcpy(pending.app_label, record->label, sizeof(pending.app_label));
        memcpy(pending.receipt_nonce, record->install_id, sizeof(record->install_id));
        pending.address = record->address;
        pending.size = record->size;
        if (!manager->save_pending_layout(pending)) return false;
    }
    if (!app_registry_forget_display(record->label)) return false;
    /* 先清空内容，再提交新表；期间启动目标仍是 factory。 */
    for (const auto &entry : current) {
        bool remove = same_label(entry, record->label);
        remove = remove || app_display_partition::belongs_to(entry, record->address);
        for (size_t i = 0; i < record->data_count; ++i) remove = remove || same_label(entry, record->data_labels[i]);
        if (remove && !erase_installed_partition(entry)) return false;
    }
    registry.reset();
    if ((found_app && !write_dynamic_table(next)) || !app_registry_remove(app_id) ||
        !manager->clear_pending_layout()) return false;
    // 与安装相同：分区表由 IDF 在下一次启动重新加载，不能继续用旧缓存。
    esp_restart();
    return true;
}

bool http_finish_core_update(AppManager *manager)
{
    CoreUpdateRecord record;
    if (!manager || !manager->running_from_factory() ||
        core_update_resume(&record) != CoreUpdateAction::Reclaim) return false;
    uint32_t flash_size = 0;
    std::vector<esp_partition_info_t> current, next;
    if (esp_flash_get_size(nullptr, &flash_size) != ESP_OK || !read_current_table(&current, flash_size)) return false;
    auto registry = std::unique_ptr<AppRegistry>(new (std::nothrow) AppRegistry{});
    if (!registry || !app_registry_load(registry.get())) return false;
    for (size_t i = 0; i < registry->count; ++i)
        if (!strcmp(registry->apps[i].label, record.label)) return false;
    PendingLayout pending{};
    bool absent;
    if (manager->load_pending_layout(&pending, &absent)) {
        if (pending.version != PendingLayout::Staged || strcmp(pending.app_label, record.label) ||
            pending.address != record.address || pending.size != record.partition_size ||
            !erase_package_cache(pending)) return false;
    } else if (!absent) return false;
    for (const auto &entry : current) {
        if (same_label(entry, record.label)) {
            if (!dynamic_app(entry) || entry.pos.offset != record.address || entry.pos.size != record.partition_size) return false;
        } else next.push_back(entry);
    }
    const auto *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    // Repeating after a reset is safe even if the staging entry is already
    // gone. Clear the durable copy request last, only from verified factory.
    if (!normalize_ota_subtypes(&next) || !factory || esp_ota_set_boot_partition(factory) != ESP_OK) return false;
    for (const auto &entry : current)
        if (same_label(entry, record.label) && !erase_installed_partition(entry)) return false;
    return (next.size() == current.size() || write_dynamic_table(next)) &&
           manager->clear_install_request() && core_update_clear();
}

bool http_search_manifest(const char *filter,unsigned page,uint64_t epoch,ManifestIndex *out,unsigned page_size) {
    char url[MANIFEST_URL_LEN]{};
    const int n = snprintf(url, sizeof(url), PLATFORM_BASE_URL "/api/v1/device/search?board_type=%s&page=%u&page_size=%u&language=%s&epoch=%llu",
        Board::GetInstance().name(), page, page_size, i18n_current_lang(), static_cast<unsigned long long>(page > 1 ? epoch : 0));
    return n > 0 && size_t(n) < sizeof(url) && filter && *filter && http_fetch_manifest(url, out, filter);
}
