#include "network_handoff.h"
#include "CredentialStorage.hpp"

#include <cstring>
#include "nvs.h"

namespace {
constexpr char kNamespace[] = "xiaoke_net";
constexpr uint8_t kSchema = 1;

esp_err_t clear_password(nvs_handle_t handle)
{
    size_t legacy_size = 0;
    const bool was_plaintext = nvs_get_str(handle, "pass", nullptr, &legacy_size) == ESP_OK;
    const auto err = nvs_erase_key(handle, "pass");
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    return err == ESP_OK && was_plaintext ? nvs_purge_all(handle) : err;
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
