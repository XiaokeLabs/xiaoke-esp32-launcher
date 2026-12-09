#include "CredentialStorage.hpp"
#include "esp_mac.h"
#include "esp_random.h"
#include "mbedtls/platform_util.h"
#include "psa/crypto.h"
#include <cstring>

namespace credential_storage {
void Wipe(void *buffer, size_t length) { mbedtls_platform_zeroize(buffer, length); }

namespace {
constexpr uint8_t kVersion = 1;
constexpr size_t kNonceSize = 12;
constexpr size_t kPrefixSize = 1 + kNonceSize;
constexpr size_t kOverhead = kPrefixSize + 16;
constexpr size_t kMaxValue = 4095;

// Keep this seed stable for OTA. The factory MAC separates devices without
// provisioning a secret. Both inputs are public in a community build.
constexpr std::string_view kWifiSeed = "XiaoKe Launcher Wi-Fi storage v1";
constexpr std::string_view kHubSeed = "XiaoKe Launcher Hub credentials v1";

struct StorageKey {
    psa_key_id_t id = 0;

    ~StorageKey() { if (id) (void)psa_destroy_key(id); }

    bool Init(psa_key_usage_t usage, Domain domain) {
        const auto seed = domain == Domain::Hub ? kHubSeed : kWifiSeed;
        static_assert(kHubSeed.size() >= kWifiSeed.size());
        uint8_t material[kHubSeed.size() + 6];
        memcpy(material, seed.data(), seed.size());
        if (esp_efuse_mac_get_default(material + seed.size()) != ESP_OK ||
            psa_crypto_init() != PSA_SUCCESS) return false;

        uint8_t digest[32]{};
        size_t digest_size = 0;
        const auto status = psa_hash_compute(PSA_ALG_SHA_256, material, seed.size() + 6,
                                             digest, sizeof(digest), &digest_size);
        psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
        psa_set_key_type(&attributes, PSA_KEY_TYPE_AES);
        psa_set_key_bits(&attributes, 128);
        psa_set_key_usage_flags(&attributes, usage);
        psa_set_key_algorithm(&attributes, PSA_ALG_GCM);
        const bool ok = status == PSA_SUCCESS && digest_size == sizeof(digest) &&
                        psa_import_key(&attributes, digest, 16, &id) == PSA_SUCCESS;
        Wipe(digest, sizeof(digest));
        return ok;
    }
};

esp_err_t ReadLegacy(nvs_handle_t handle, const char *key, size_t limit, std::string &value) {
    size_t size = 0;
    auto err = nvs_get_str(handle, key, nullptr, &size);
    if (err != ESP_OK) return err;
    if (!size || size - 1 > limit) return ESP_ERR_NVS_INVALID_LENGTH;
    value.resize(size);
    err = nvs_get_str(handle, key, value.data(), &size);
    if (err == ESP_OK) {
        value.resize(size - 1);
    } else {
        Wipe(value.data(), value.size());
        value.clear();
    }
    return err;
}
} // namespace

esp_err_t Read(nvs_handle_t handle, const char *key, size_t limit, std::string &value,
               bool *legacy, Domain domain) {
    value.clear();
    if (legacy) *legacy = false;
    if (limit > kMaxValue) return ESP_ERR_INVALID_ARG;
    size_t size = 0;
    auto err = nvs_get_blob(handle, key, nullptr, &size);
    if (err == ESP_ERR_NVS_NOT_FOUND || err == ESP_ERR_NVS_TYPE_MISMATCH) {
        err = ReadLegacy(handle, key, limit, value);
        if (legacy) *legacy = err == ESP_OK;
        return err;
    }
    if (err != ESP_OK) return err;
    if (size < kOverhead || size - kOverhead > limit) return ESP_ERR_NVS_INVALID_LENGTH;
    std::string record(size, '\0');
    err = nvs_get_blob(handle, key, record.data(), &size);
    if (err != ESP_OK) return err;
    if (size != record.size() || static_cast<uint8_t>(record[0]) != kVersion) return ESP_ERR_INVALID_CRC;

    StorageKey storage_key;
    if (!storage_key.Init(PSA_KEY_USAGE_DECRYPT, domain)) return ESP_FAIL;
    auto *bytes = reinterpret_cast<const uint8_t *>(record.data());
    // Reserve one byte even for an empty password, which is valid on open Wi-Fi.
    value.resize(size - kOverhead + 1);
    size_t plaintext_size = 0;
    if (psa_aead_decrypt(storage_key.id, PSA_ALG_GCM, bytes + 1, kNonceSize,
                         reinterpret_cast<const uint8_t *>(key), strlen(key),
                         bytes + kPrefixSize, size - kPrefixSize,
                         reinterpret_cast<uint8_t *>(value.data()), value.size(),
                         &plaintext_size) != PSA_SUCCESS || plaintext_size != size - kOverhead) {
        Wipe(value.data(), value.size());
        value.clear();
        return ESP_ERR_INVALID_CRC;
    }
    value.resize(plaintext_size);
    return ESP_OK;
}

esp_err_t Write(nvs_handle_t handle, const char *key, std::string_view value, Domain domain) {
    if (value.size() > kMaxValue) return ESP_ERR_NVS_INVALID_LENGTH;
    StorageKey storage_key;
    if (!storage_key.Init(PSA_KEY_USAGE_ENCRYPT, domain)) return ESP_FAIL;
    std::string record(kOverhead + value.size(), '\0');
    auto *bytes = reinterpret_cast<uint8_t *>(record.data());
    bytes[0] = kVersion;
    esp_fill_random(bytes + 1, kNonceSize);
    size_t ciphertext_size = 0;
    if (psa_aead_encrypt(storage_key.id, PSA_ALG_GCM, bytes + 1, kNonceSize,
                         reinterpret_cast<const uint8_t *>(key), strlen(key),
                         reinterpret_cast<const uint8_t *>(value.data()), value.size(),
                         bytes + kPrefixSize, record.size() - kPrefixSize,
                         &ciphertext_size) != PSA_SUCCESS || ciphertext_size != record.size() - kPrefixSize)
        return ESP_FAIL;

    size_t legacy_size = 0;
    const bool was_plaintext = nvs_get_str(handle, key, nullptr, &legacy_size) == ESP_OK;
    const auto err = nvs_set_blob(handle, key, record.data(), record.size());
    return err == ESP_OK && was_plaintext ? nvs_purge_all(handle) : err;
}
} // namespace credential_storage
