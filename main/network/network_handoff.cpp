#include "network_handoff.h"
#include "CredentialStorage.hpp"

#include <cstring>
#include "nvs.h"

namespace {
constexpr char kNamespace[] = "xiaoke_net";
constexpr uint8_t kSchema = 1;

esp_err_t clear_password(nvs_handle_t handle)
{
    const auto err = nvs_erase_key(handle, "pass");
    return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
}

// A normal reconnect does not need to invalidate the handoff, generate a
// fresh ciphertext and commit the same credentials to flash again.
bool current_wifi(nvs_handle_t handle, const char *ssid, const char *password)
{
    uint8_t ready = 0, schema = 0;
    const auto matches = [handle](const char *key, const char *expected) {
        char value[33]{};
        size_t size = sizeof(value);
        return nvs_get_str(handle, key, value, &size) == ESP_OK &&
               size == std::strlen(expected) + 1 && !std::memcmp(value, expected, size);
    };
    if (nvs_get_u8(handle, "ready", &ready) != ESP_OK || ready != 1 ||
        nvs_get_u8(handle, "schema", &schema) != ESP_OK || schema != kSchema ||
        !matches("transport", "wifi") || !matches("ssid", ssid) || !matches("apn", ""))
        return false;
    std::string secret;
    const bool same = credential_storage::Read(handle, "pass", 64, secret) == ESP_OK && secret == password;
    credential_storage::Wipe(secret.data(), secret.size());
    return same;
}
}

extern "C" bool network_handoff_publish(const char *transport, const char *ssid,
                                          const char *password, const char *apn)
{
    if (!transport || !transport[0] || std::strlen(transport) >= 16 ||
        (ssid && std::strlen(ssid) >= 33) || (password && std::strlen(password) >= 65) ||
        (apn && std::strlen(apn) >= 64)) return false;
    nvs_handle_t handle = 0;
    if (nvs_open(kNamespace, NVS_READWRITE_PURGE, &handle) != ESP_OK) return false;
    if (!std::strcmp(transport, "wifi") && ssid && password && (!apn || !*apn) &&
        current_wifi(handle, ssid, password)) {
        nvs_close(handle);
        return true;
    }
    esp_err_t err = nvs_set_u8(handle, "ready", 0);
    if (err == ESP_OK) err = nvs_set_u8(handle, "schema", kSchema);
    if (err == ESP_OK) err = nvs_set_str(handle, "transport", transport);
    if (err == ESP_OK) err = nvs_set_str(handle, "ssid", ssid ? ssid : "");
    if (err == ESP_OK) err = !std::strcmp(transport, "wifi")
        ? credential_storage::Write(handle, "pass", password ? password : "") : clear_password(handle);
    if (err == ESP_OK) err = nvs_set_str(handle, "apn", apn ? apn : "");
    if (err == ESP_OK) err = nvs_set_u8(handle, "ready", 1);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err == ESP_OK;
}

extern "C" bool network_handoff_clear(void)
{
    nvs_handle_t handle = 0;
    if (nvs_open(kNamespace, NVS_READWRITE_PURGE, &handle) != ESP_OK) return false;
    auto err = nvs_erase_all(handle);
    if (err == ESP_OK) err = nvs_purge_all(handle);
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err == ESP_OK;
}
