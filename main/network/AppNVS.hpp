#pragma once

#include "CredentialStorage.hpp"
#include "../manifest/manifest_parser.h"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <cstring>

namespace app_nvs {
inline bool read_wifi(char (&ssid)[33], char (&password)[65], bool read_password) {
    nvs_handle_t core;
    if (nvs_open("xiaoke_net", NVS_READONLY, &core) != ESP_OK) return false;
    char transport[16]{};
    size_t transport_size = sizeof(transport), ssid_size = sizeof(ssid);
    uint8_t schema = 0, ready = 0;
    bool wifi = nvs_get_u8(core, "schema", &schema) == ESP_OK && schema == 1 &&
        nvs_get_u8(core, "ready", &ready) == ESP_OK && ready == 1 &&
        nvs_get_str(core, "transport", transport, &transport_size) == ESP_OK && !strcmp(transport, "wifi") &&
        nvs_get_str(core, "ssid", ssid, &ssid_size) == ESP_OK && ssid[0];
    if (wifi && read_password) {
        std::string value;
        wifi = credential_storage::Read(core, "pass", sizeof(password) - 1, value) == ESP_OK;
        if (wifi) memcpy(password, value.c_str(), value.size() + 1);
        credential_storage::Wipe(value.data(), value.size());
    }
    nvs_close(core);
    return wifi;
}

// Only use the verified App's private NVS partition. Leave existing keys intact.
inline void seed(const esp_partition_t *data, const ManifestNVS &rule,
                 const char *language, const char *theme, bool share_wifi) {
    if (data->subtype != ESP_PARTITION_SUBTYPE_DATA_NVS || !strcmp(data->label, "nvs")) return;
    char ssid[33]{}, password[65]{};
    const bool wifi = share_wifi && wifi_share_fields(rule) && read_wifi(ssid, password, rule.password_key[0]);
    if (!wifi && !rule.language_key[0] && !rule.theme_key[0]) return;
    if (nvs_flash_init_partition(data->label) != ESP_OK) return;
    nvs_handle_t app;
    if (nvs_open_from_partition(data->label, rule.name_space, NVS_READWRITE, &app) == ESP_OK) {
        const auto missing = [app](const char *key) {
            size_t length = 0;
            return !key[0] || nvs_get_str(app, key, nullptr, &length) == ESP_ERR_NVS_NOT_FOUND;
        };
        // Keep an existing Wi-Fi profile together, including an empty password.
        const bool write_wifi = wifi && missing(rule.ssid_key) && missing(rule.password_key);
        const struct { const char *key; const char *value; } settings[] = {
            {rule.password_key, write_wifi ? password : nullptr},
            {rule.ssid_key, write_wifi ? ssid : nullptr},
            {rule.language_key, language},
            {rule.theme_key, theme},
        };
        const char *attempted[sizeof(settings) / sizeof(settings[0])]{};
        size_t count = 0;
        esp_err_t err = ESP_OK;
        for (const auto &setting : settings) {
            if (!setting.key[0] || !setting.value || !missing(setting.key)) continue;
            attempted[count++] = setting.key;
            err = nvs_set_str(app, setting.key, setting.value);
            if (err != ESP_OK) break;
        }
        if (err == ESP_OK && count) err = nvs_commit(app);
        if (err != ESP_OK) {
            for (size_t i = 0; i < count; ++i) (void)nvs_erase_key(app, attempted[i]);
            (void)nvs_commit(app);
        }
        nvs_close(app);
    }
    nvs_flash_deinit_partition(data->label);
}
} // namespace app_nvs
