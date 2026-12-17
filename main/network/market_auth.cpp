#include "market_auth.h"
#include <algorithm>
#include <string>

#include <cstring>
#include <strings.h>

#include "HttpTransport.hpp"
#include "CredentialStorage.hpp"
#include "HubClock.hpp"
#include "HttpsRedirect.hpp"
#include "MarketReply.hpp"
#include "ReleaseVersion.hpp"
#include "board.h"
#include "cJSON.h"
#include "config.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_http_client.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "http_client.h"
#include "i18n_strings.h"
#include "mbedtls/base64.h"
#include "nvs.h"
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <memory>
#include <mutex>

namespace {
constexpr char kNamespace[] = "xiaoke_market";
constexpr char kKey[] = "device_token";
constexpr char kPairKey[] = "pair_key";
constexpr size_t kMaxTokenLength = 512;
constexpr size_t kPairKeyLength = 64;
std::mutex credential_mutex;

bool valid_token(const char *token) {
  if (!token || !token[0] || strlen(token) > kMaxTokenLength)
    return false;
  for (const unsigned char *p = reinterpret_cast<const unsigned char *>(token);
       *p; ++p) {
    // Token 只能是可打印 ASCII；拒绝 CR/LF，避免被注入到 HTTP header。
    if (*p < 0x21 || *p > 0x7e)
      return false;
  }
  return true;
}
} // namespace

static esp_err_t store_credential(const char *key, std::string_view value) {
  nvs_handle_t handle = 0;
  const auto opened = nvs_open(kNamespace, NVS_READWRITE_PURGE, &handle);
  if (opened != ESP_OK) return opened;
  auto err = credential_storage::Write(handle, key, value, credential_storage::Domain::Hub);
  if (err == ESP_OK)
    err = nvs_commit(handle);
  nvs_close(handle);
  return err;
}

static esp_err_t read_credential(const char *key, char *out, size_t limit,
                                 bool (*valid)(const char *)) {
  out[0] = 0;
  nvs_handle_t handle = 0;
  const esp_err_t opened = nvs_open(kNamespace, NVS_READONLY, &handle);
  if (opened != ESP_OK) return opened;
  std::string value;
  auto err = credential_storage::Read(handle, key, limit, value, credential_storage::Domain::Hub);
  nvs_close(handle);
  if (err == ESP_OK && (value.find('\0') != std::string::npos || !valid(value.c_str())))
    err = ESP_ERR_INVALID_CRC;
  if (err == ESP_OK)
    memcpy(out, value.c_str(), value.size() + 1);
  credential_storage::Wipe(value.data(), value.size());
  return err;
}

static esp_err_t read_token(char *out, size_t capacity) {
  std::lock_guard<std::mutex> lock(credential_mutex);
  return read_credential(kKey, out, std::min(capacity - 1, kMaxTokenLength), valid_token);
}

static bool valid_pair_key(const char *proof) {
  return strlen(proof) == kPairKeyLength &&
         strspn(proof, "0123456789abcdef") == kPairKeyLength;
}

static esp_err_t load_pair_key(char (&proof)[kPairKeyLength + 1]) {
  std::lock_guard<std::mutex> lock(credential_mutex);
  const auto err = read_credential(kPairKey, proof, kPairKeyLength, valid_pair_key);
  if (err != ESP_ERR_NVS_NOT_FOUND)
    return err;
  uint8_t random[kPairKeyLength / 2];
  esp_fill_random(random, sizeof(random));
  for (size_t i = 0; i < sizeof(random); ++i)
    snprintf(proof + 2 * i, 3, "%02x", random[i]);
  credential_storage::Wipe(random, sizeof(random));
  return store_credential(kPairKey, proof);
}

extern "C" bool market_auth_get(char *out, size_t capacity) {
  return out && capacity >= 2 && read_token(out, capacity) == ESP_OK && valid_token(out);
}

bool market_auth_binding(uint64_t &user, uint64_t &device) {
  char token[512 + 1]{};
  return market_auth_get(token, sizeof(token)) && market_auth_token_binding(token, user, device);
}

bool market_auth_token_binding(const char *credential, uint64_t &user, uint64_t &device) {
  if (!valid_token(credential))
    return false;
  const char *payload = strchr(credential, '.');
  const char *end = payload ? strchr(++payload, '.') : nullptr;
  if (!end)
    return false;
  size_t size = end - payload;
  char encoded[516]{};
  if (!size || size > sizeof(encoded) - 4)
    return false;
  for (size_t i = 0; i < size; ++i) {
    const char c = payload[i];
    encoded[i] = c == '-' ? '+' : c == '_' ? '/' : c;
  }
  while (size % 4)
    encoded[size++] = '=';
  unsigned char decoded[385]{};
  size_t length = 0;
  if (mbedtls_base64_decode(decoded, sizeof(decoded) - 1, &length,
                            reinterpret_cast<unsigned char *>(encoded), size) != 0)
    return false;
  // The Hub emits decimal uint64 claims. Parse the original digits so large
  // IDs are never rounded through cJSON's floating-point representation.
  const auto claim = [&](const char *key, uint64_t &value) {
    const char *digits = strstr(reinterpret_cast<const char *>(decoded), key);
    if (!digits)
      return false;
    digits += strlen(key);
    value = 0;
    while (*digits >= '0' && *digits <= '9') {
      const unsigned digit = *digits++ - '0';
      if (value > (UINT64_MAX - digit) / 10)
        return false;
      value = value * 10 + digit;
    }
    return value && (*digits == ',' || *digits == '}');
  };
  return claim("\"uid\":", user) && claim("\"did\":", device);
}

static bool clear_token() {
  nvs_handle_t handle = 0;
  if (nvs_open(kNamespace, NVS_READWRITE_PURGE, &handle) != ESP_OK)
    return false;
  esp_err_t err = nvs_erase_key(handle, kKey);
  if (err == ESP_ERR_NVS_NOT_FOUND)
    err = ESP_OK;
  if (err == ESP_OK)
    err = nvs_purge_all(handle);
  if (err == ESP_OK)
    err = nvs_commit(handle);
  nvs_close(handle);
  return err == ESP_OK;
}

extern "C" bool market_auth_clear(void) {
  std::lock_guard<std::mutex> lock(credential_mutex);
  return clear_token();
}

enum class TokenUpdate { Applied, Stale, Failed };

static TokenUpdate update_token_if_current(const char *expected, const char *replacement) {
  std::lock_guard<std::mutex> lock(credential_mutex);
  char current[513]{};
  const esp_err_t err = read_credential(kKey, current, kMaxTokenLength, valid_token);
  const bool matches = strcmp(current, expected) == 0;
  credential_storage::Wipe(current, sizeof(current));
  if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) return TokenUpdate::Failed;
  if (!matches)
    return TokenUpdate::Stale;
  const bool applied = replacement ? store_credential(kKey, replacement) == ESP_OK
                                   : err == ESP_ERR_NVS_NOT_FOUND || clear_token();
  return applied ? TokenUpdate::Applied : TokenUpdate::Failed;
}

bool market_auth_clear_if(const char *token) {
  return valid_token(token) && update_token_if_current(token, nullptr) == TokenUpdate::Applied;
}

bool market_auth_is_current(const char *token) {
  char current[513]{};
  const bool matches = token && market_auth_get(current, sizeof(current)) && !strcmp(current, token);
  credential_storage::Wipe(current, sizeof(current));
  return matches;
}

static bool add_launcher_profile(cJSON *payload) {
  uint32_t flash = 0;
  if (esp_flash_get_size(nullptr, &flash) != ESP_OK || !flash)
    return false;
  auto *ota = cJSON_AddObjectToObject(payload, "ota");
  return ota && cJSON_AddStringToObject(ota, "base_code", http_base_code()) &&
         cJSON_AddStringToObject(ota, "language", i18n_current_lang()) &&
         cJSON_AddStringToObject(ota, "theme", http_ui_theme()) &&
         cJSON_AddNumberToObject(ota, "ota_identity", XIAOKE_OTA_LAUNCHER_CODE) &&
         cJSON_AddStringToObject(ota, "target", CONFIG_IDF_TARGET) &&
         cJSON_AddNumberToObject(ota, "flash_size", flash);
}

static void read_launcher_hint(const cJSON *json, LauncherUpdateHint &hint) {
  const auto *ota = cJSON_GetObjectItemCaseSensitive(json, "ota");
  if (cJSON_IsNull(ota)) {
    hint.checked = true;
    return;
  }
  const auto *version = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ota, "version"));
  const auto *sha = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(ota, "sha256"));
  if (!version || strlen(version) >= sizeof(hint.version) ||
      !release_version::newer(version, esp_app_get_description()->version) ||
      !sha || strlen(sha) != 64 || strspn(sha, "0123456789abcdefABCDEF") != 64)
    return;
  strcpy(hint.version, version);
  strcpy(hint.sha256, sha);
  hint.checked = true;
}

static int registration_request(char code[7], bool watch, bool bound,
                                const std::atomic<bool> *interrupt, uint32_t *valid_ms = nullptr,
                                uint32_t *expires_at = nullptr, LauncherUpdateHint *update = nullptr) {
  if (update) *update = {};
  if (expires_at) *expires_at = 0;
  if (valid_ms) *valid_ms = 0;
  if (!code)
    return -1;
  code[0] = 0;
  const char *url = watch ? PLATFORM_BASE_URL "/api/v1/device/registration/events"
                          : PLATFORM_BASE_URL "/api/v1/device/pair";
  if (!https_redirect::safe(url) || !Board::GetInstance().NetworkConnected())
    return -1;
  char expected_token[513]{};
  const esp_err_t token_result = read_token(expected_token, sizeof(expected_token));
  if (token_result != ESP_OK && token_result != ESP_ERR_NVS_NOT_FOUND) return -1;
  const auto revoke = [&] {
    const auto changed = update_token_if_current(expected_token, nullptr);
    return changed == TokenUpdate::Applied ? -2 : changed == TokenUpdate::Stale && watch ? 2 : -1;
  };
  // 单独的密钥与只读商店令牌分开；刷新令牌不需要复制账户登录凭据。
  char proof[kPairKeyLength + 1]{};
  if (load_pair_key(proof) != ESP_OK)
    return -1;
  uint8_t mac[6];
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK)
    return -1;
  char device[18];
  snprintf(device, sizeof(device), "%02x:%02x:%02x:%02x:%02x:%02x",
           MAC2STR(mac));
  using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
  Json payload(cJSON_CreateObject(), cJSON_Delete);
  if (!payload ||
      !cJSON_AddStringToObject(payload.get(), "board_type",
                               Board::GetInstance().name()) ||
      !cJSON_AddStringToObject(payload.get(), "fw_version",
                               esp_app_get_description()->version) ||
      !cJSON_AddBoolToObject(payload.get(), "bound", bound))
    return -1;
  const bool requested = update && add_launcher_profile(payload.get());
  if (update && !requested)
    cJSON_DeleteItemFromObjectCaseSensitive(payload.get(), "ota");
  std::unique_ptr<char, decltype(&cJSON_free)> body(
      cJSON_PrintUnformatted(payload.get()), cJSON_free);
  if (!body)
    return -1;
  esp_http_client_config_t config = {};
  config.url = url;
  config.method = HTTP_METHOD_POST;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.timeout_ms = 10000;
  config.disable_auto_redirect = true;
  HttpTransport transport;
  if (!transport.Configure(config))
    return -1;
  hub_clock::DateHeader hub_date;
  if (!watch && transport.UsesNativeTls() && !strncmp(config.url, "https://", 8)) {
    config.user_data = &hub_date;
    config.event_handler = [](esp_http_client_event_t *event) -> esp_err_t {
      if (event->event_id == HTTP_EVENT_ON_HEADER && event->user_data && event->header_key &&
          !strcasecmp(event->header_key, "Date"))
        static_cast<hub_clock::DateHeader *>(event->user_data)->observe(event->header_value);
      return ESP_OK;
    };
  }
  const size_t length = strlen(body.get());
  std::unique_ptr<esp_http_client, decltype(&esp_http_client_cleanup)> owned(
      esp_http_client_init(&config), esp_http_client_cleanup);
  auto *client = owned.get();
  if (!client ||
      esp_http_client_set_header(client, "Content-Type", "application/json") != ESP_OK ||
      esp_http_client_set_header(client, "Device-Id", device) != ESP_OK ||
      esp_http_client_set_header(client, "Pairing-Key", proof) != ESP_OK)
    return -1;
  // Wi-Fi starts SNTP at GOT_IP. Prepare the entire request in parallel.
  // Only native TLS needs the system clock before the first handshake.
  // Modems own TLS and can read their clock on the background watch.
  if ((transport.UsesNativeTls() || watch) && std::time(nullptr) < hub_clock::kFirstValidUtc)
    Board::GetInstance().SynchronizeClock();
  if (esp_http_client_open(client, length) != ESP_OK)
    return -1;
  size_t written = 0;
  while (written < length) {
    const int n =
        esp_http_client_write(client, body.get() + written, length - written);
    if (n <= 0)
      return -1;
    written += n;
  }
  if (esp_http_client_fetch_headers(client) < 0)
    return -1;
  if (esp_http_client_get_status_code(client) == 401)
    return revoke();
  if (esp_http_client_get_status_code(client) != 200)
    return -1;
  if (watch)
    esp_http_client_set_timeout_ms(client, 1000);
  char response[1536] = {};
  size_t received = 0;
  Json json(nullptr, cJSON_Delete);
  const auto watch_deadline = watch ? esp_timer_get_time() + 310000000LL : 0;
  for (;;) {
    if (interrupt && interrupt->load())
      return 2;
    if (watch && esp_timer_get_time() > watch_deadline)
      return -1;
    const int n =
        esp_http_client_read(client, response + received,
                             watch ? 1 : sizeof(response) - received - 1);
    if (n < 0) {
      if (watch && (n == -ESP_ERR_HTTP_EAGAIN || errno == EAGAIN ||
                    errno == EWOULDBLOCK || errno == ETIMEDOUT))
        continue;
      return -1;
    }
    if (!n) {
      if (!esp_http_client_is_complete_data_received(client))
        return -1;
      if (watch)
        return 2; // Server lease ended; reconnect, no periodic SQL poll.
      if (memchr(response, 0, received)) return -1;
      response[received] = 0;
      json.reset(cJSON_ParseWithOpts(response, nullptr, true));
      break;
    }
    received += static_cast<size_t>(n);
    if (received >= sizeof(response) - 1)
      return -1;
    if (watch && response[received - 1] == '\n') {
      if (memchr(response, 0, received)) return -1;
      response[received] = 0;
      json.reset(cJSON_ParseWithOpts(response, nullptr, true));
      if (!json)
        return -1;
      if (cJSON_IsTrue(
              cJSON_GetObjectItemCaseSensitive(json.get(), "waiting"))) {
        received = 0;
        json.reset();
        continue;
      }
      break;
    }
  }
  const auto reply = market_reply::registration(json.get());
  using State = market_reply::RegistrationState;
  if (reply.state == State::Revoked) return revoke();
  if (reply.state == State::Invalid || (reply.state == State::Bound && !valid_token(reply.value))) return -1;
  const auto changed = update_token_if_current(expected_token, reply.state == State::Bound ? reply.value : nullptr);
  if (changed != TokenUpdate::Applied) return changed == TokenUpdate::Stale && watch ? 2 : -1;
  if (requested && reply.state == State::Bound)
    read_launcher_hint(json.get(), *update);
  if (reply.state == State::Code) {
    memcpy(code, reply.value, 7);
    if (valid_ms) *valid_ms = reply.valid_ms;
    if (expires_at) *expires_at = reply.expires_at;
  }
  hub_date.use_if_unset();
  return reply.state == State::Bound ? 1 : 0;
}

extern "C" int market_auth_pair(char code[7]) {
  return registration_request(code, false, false, nullptr);
}
int market_auth_pair(char code[7], uint32_t &valid_ms, uint32_t *expires_at, LauncherUpdateHint *update) {
  return registration_request(code, false, false, nullptr, &valid_ms, expires_at, update);
}
int market_auth_wait(char code[7], bool bound,
                     const std::atomic<bool> &interrupt, uint32_t *valid_ms, uint32_t *expires_at,
                     LauncherUpdateHint *update) {
  return registration_request(code, true, bound, &interrupt, valid_ms, expires_at, update);
}

extern "C" bool market_auth_identity(char *out, size_t capacity) {
  if (!out || capacity < 18)
    return false;
  uint8_t mac[6];
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK)
    return false;
  snprintf(out, capacity, "%02x:%02x:%02x:%02x:%02x:%02x", MAC2STR(mac));
  return true;
}

int market_auth_favorite(const char *id, bool favorite) {
  if (!id || !*id || strlen(id) > 63)
    return -1;
  char token[513]{}, device[18]{};
  if (!market_auth_get(token, sizeof(token)) ||
      !market_auth_identity(device, sizeof(device)))
    return -2;
  using Json = std::unique_ptr<cJSON, decltype(&cJSON_Delete)>;
  Json payload(cJSON_CreateObject(), cJSON_Delete);
  if (!payload)
    return -1;
  cJSON_AddStringToObject(payload.get(), "id", id);
  cJSON_AddBoolToObject(payload.get(), "favorite", favorite);
  std::unique_ptr<char, decltype(&cJSON_free)> body(
      cJSON_PrintUnformatted(payload.get()), cJSON_free);
  if (!body)
    return -1;
  // Board identities have already passed the fixed ASCII board catalog
  // contract.
  std::string url =
      std::string(PLATFORM_BASE_URL) +
      "/api/v1/device/favorite?board_type=" + Board::GetInstance().name();
  if (!https_redirect::safe(url.c_str())) return -1;
  esp_http_client_config_t config = {};
  config.url = url.c_str();
  config.method = HTTP_METHOD_POST;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.disable_auto_redirect = true;
  config.timeout_ms = 10000;
  HttpTransport transport;
  if (!transport.Configure(config))
    return -1;
  auto *client = esp_http_client_init(&config);
  if (!client)
    return -1;
  auto cleanup = [](esp_http_client *h) { esp_http_client_cleanup(h); };
  std::unique_ptr<esp_http_client, decltype(cleanup)> owned(client, cleanup);
  char header[544]{};
  snprintf(header, sizeof(header), "Bearer %s", token);
  if (esp_http_client_set_header(client, "Authorization", header) != ESP_OK ||
      esp_http_client_set_header(client, "Device-Id", device) != ESP_OK ||
      esp_http_client_set_header(client, "Content-Type", "application/json") !=
          ESP_OK)
    return -1;
  size_t size = strlen(body.get());
  if (esp_http_client_open(client, size) != ESP_OK)
    return -1;
  for (size_t sent = 0; sent < size;) {
    int n = esp_http_client_write(client, body.get() + sent, size - sent);
    if (n <= 0)
      return -1;
    sent += n;
  }
  if (esp_http_client_fetch_headers(client) < 0)
    return -1;
  int status = esp_http_client_get_status_code(client);
  if (status == 401)
    return market_auth_clear_if(token) ? -2 : -1;
  if (status != 200)
    return -1;
  char response[256]{};
  size_t used = 0;
  for (;;) {
    int n = esp_http_client_read(client, response + used,
                                 sizeof(response) - 1 - used);
    if (n < 0)
      return -1;
    if (n == 0)
      break;
    used += n;
    if (used == sizeof(response) - 1)
      return -1;
  }
  return esp_http_client_is_complete_data_received(client) && !memchr(response, 0, used) &&
         market_auth_is_current(token) &&
         market_reply::favorite(response, id, favorite) ? 1 : -1;
}
