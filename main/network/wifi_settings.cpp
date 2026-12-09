#include "wifi_settings.hpp"
#include "CredentialStorage.hpp"
#include "nvs.h"
#include <algorithm>
#include <cJSON.h>
#include <cstring>

namespace wifi_settings {
namespace {
constexpr size_t kMaxNetworks = 10;
constexpr size_t kMaxJSON = 4096;
bool Valid(const Settings &s) {
  if (s.networks.size() > kMaxNetworks || s.max_tx_power < 8 ||
      s.max_tx_power > 84)
    return false;
  for (size_t i = 0; i < s.networks.size(); ++i) {
    const auto &n = s.networks[i];
    if (n.ssid.empty() || n.ssid.size() > 32 || n.password.size() > 64 ||
        (!n.bssid.empty() &&
         (n.bssid.size() != 12 ||
          n.bssid.find_first_not_of("0123456789abcdefABCDEF") !=
              std::string::npos)))
      return false;
    for (size_t j = 0; j < i; ++j)
      if (s.networks[j].ssid == n.ssid)
        return false;
  }
  return true;
}
} // namespace
bool Save(const Settings &settings) {
  if (!Valid(settings))
    return false;
  cJSON *root = cJSON_CreateObject();
  if (!root)
    return false;
  cJSON *networks = cJSON_AddArrayToObject(root, "networks");
  bool ok =
      networks &&
      cJSON_AddNumberToObject(root, "max_tx_power", settings.max_tx_power) &&
      cJSON_AddBoolToObject(root, "remember_bssid", settings.remember_bssid) &&
      cJSON_AddBoolToObject(root, "sleep_mode", settings.sleep_mode);
  for (const auto &n : settings.networks) {
    cJSON *item = cJSON_CreateObject();
    if (!item) {
      ok = false;
      break;
    }
    const bool complete =
        cJSON_AddStringToObject(item, "ssid", n.ssid.c_str()) &&
        cJSON_AddStringToObject(item, "password", n.password.c_str()) &&
        cJSON_AddStringToObject(item, "bssid", n.bssid.c_str());
    if (!complete || !networks) {
      cJSON_Delete(item);
      ok = false;
      break;
    }
    cJSON_AddItemToArray(networks, item);
  }
  char *text = ok ? cJSON_PrintUnformatted(root) : nullptr;
  cJSON_Delete(root);
  if (!text)
    return false;
  nvs_handle_t h;
  const size_t size = std::strlen(text);
  esp_err_t err = nvs_open("wifi", NVS_READWRITE_PURGE, &h);
  if (err == ESP_OK) {
    err = credential_storage::Write(h, "profiles", {text, size});
    if (err == ESP_OK)
      err = nvs_commit(h);
    nvs_close(h);
  }
  credential_storage::Wipe(text, size);
  cJSON_free(text);
  return err == ESP_OK;
}
bool Load(Settings &settings, bool *legacy) {
  if (legacy) *legacy = false;
  nvs_handle_t h;
  auto err = nvs_open("wifi", NVS_READONLY, &h);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    settings = Settings{};
    return true;
  }
  if (err != ESP_OK)
    return false;
  std::string text;
  err = credential_storage::Read(h, "profiles", kMaxJSON - 1, text, legacy);
  nvs_close(h);
  if (err == ESP_ERR_NVS_NOT_FOUND) {
    settings = Settings{};
    return true;
  }
  if (err != ESP_OK)
    return false;
  cJSON *root = cJSON_Parse(text.c_str());
  credential_storage::Wipe(text.data(), text.size());
  if (!root)
    return false;
  const auto *list = cJSON_GetObjectItemCaseSensitive(root, "networks");
  const auto *power = cJSON_GetObjectItemCaseSensitive(root, "max_tx_power");
  const auto *remember =
      cJSON_GetObjectItemCaseSensitive(root, "remember_bssid");
  const auto *sleep = cJSON_GetObjectItemCaseSensitive(root, "sleep_mode");
  Settings loaded;
  bool ok = cJSON_IsArray(list) &&
            cJSON_GetArraySize(list) <= static_cast<int>(kMaxNetworks) &&
            cJSON_IsNumber(power) && power->valuedouble == power->valueint &&
            cJSON_IsBool(remember) && cJSON_IsBool(sleep);
  if (ok) {
    loaded.max_tx_power = power->valueint;
    loaded.remember_bssid = cJSON_IsTrue(remember);
    loaded.sleep_mode = cJSON_IsTrue(sleep);
    const cJSON *item;
    cJSON_ArrayForEach(item, list) {
      const auto *ssid = cJSON_GetObjectItemCaseSensitive(item, "ssid");
      const auto *password = cJSON_GetObjectItemCaseSensitive(item, "password");
      const auto *bssid = cJSON_GetObjectItemCaseSensitive(item, "bssid");
      if (!cJSON_IsString(ssid) || !cJSON_IsString(password) ||
          !cJSON_IsString(bssid)) {
        ok = false;
        break;
      }
      loaded.networks.push_back(
          {ssid->valuestring, password->valuestring, bssid->valuestring});
    }
  }
  cJSON_Delete(root);
  if (!ok || !Valid(loaded))
    return false;
  settings = std::move(loaded);
  return true;
}
bool Add(Settings &settings, const Network &network) {
  Settings next = settings;
  next.networks.erase(
      std::remove_if(next.networks.begin(), next.networks.end(),
                     [&](const Network &n) { return n.ssid == network.ssid; }),
      next.networks.end());
  next.networks.insert(next.networks.begin(), network);
  if (next.networks.size() > kMaxNetworks)
    next.networks.resize(kMaxNetworks);
  if (!Save(next))
    return false;
  settings = std::move(next);
  return true;
}
bool Select(Settings &settings, size_t index) {
  if (index >= settings.networks.size())
    return false;
  Settings next = settings;
  std::rotate(next.networks.begin(), next.networks.begin() + index,
              next.networks.begin() + index + 1);
  if (!Save(next))
    return false;
  settings = std::move(next);
  return true;
}
bool Remove(Settings &settings, size_t index) {
  if (index >= settings.networks.size())
    return false;
  Settings next = settings;
  next.networks.erase(next.networks.begin() + index);
  if (!Save(next))
    return false;
  settings = std::move(next);
  return true;
}
} // namespace wifi_settings
