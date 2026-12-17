#include "wifi_manager.h"
#include "board.h"
#include "dns_server.h"
#include "HubClock.hpp"
#include "NvsRecovery.hpp"
#include "i18n_strings.h"
#include "list_renderer.hpp"
#include "network_handoff.h"
#include "pointer_gestures.hpp"
#include "primary_input_boundary.hpp"
#include "screen_profile.hpp"
#include "wifi_settings.hpp"
#ifdef XIAOKE_CARDPUTER_WIFI_SETUP
#include "wifi_keyboard_view.hpp"
#endif

#include <algorithm>
#include <atomic>
#include <cJSON.h>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/sockets.h"
#include "nvs.h"
#include "sdkconfig.h"

static const char *TAG = "wifi_manager";

extern const char wifi_configuration_html_start[] asm(
    "_binary_wifi_configuration_html_gz_start");
extern const char
    wifi_configuration_html_end[] asm("_binary_wifi_configuration_html_gz_end");
extern const char wifi_configuration_done_html_start[] asm(
    "_binary_wifi_configuration_done_html_gz_start");
extern const char wifi_configuration_done_html_end[] asm(
    "_binary_wifi_configuration_done_html_gz_end");

static EventGroupHandle_t s_events;
static const int CONNECTED_BIT = BIT0;
static const int FAIL_BIT = BIT1;
static const int PROVISIONED_BIT = BIT2;
static const int AUTH_EXPIRED_BIT = BIT3;
static std::atomic<bool> s_connected{false};
static std::atomic<bool> s_connecting{false};
static std::atomic<bool> s_portal_active{false};
static std::atomic<bool> s_retry_saved{false};
static std::atomic<bool> s_reconnect_allowed{false};
static httpd_handle_t s_httpd = nullptr;
static DnsServer s_dns;
static esp_timer_handle_t s_scan_timer = nullptr;
static std::mutex s_scan_mu;
static std::mutex s_portal_commit_mu;
static std::mutex s_portal_command_mu;
static std::vector<wifi_ap_record_t> s_scan_records;
#ifdef XIAOKE_CARDPUTER_WIFI_SETUP
static bool s_scan_complete = false;
static std::atomic<unsigned> s_scan_generation{0};
#endif
static std::string s_ap_ssid = "Xiaoke";
static wifi_settings::Settings s_settings;
static std::atomic<bool> s_submission_saved{false};
static bool s_portal_accepts_submission = false;
static std::atomic<bool> s_portal_cancelled{false};
enum class PortalNotice { Waiting, Failed, Connected, SaveFailed };
static std::atomic<PortalNotice> s_portal_notice{PortalNotice::Waiting};
static base_ui::StatusTone portal_tone() {
  using Tone = base_ui::StatusTone;
  if (s_connecting.load())
    return Tone::Notice;
  switch (s_portal_notice.load()) {
  case PortalNotice::Connected: return Tone::Success;
  case PortalNotice::Failed: return Tone::Failure;
  case PortalNotice::SaveFailed: return Tone::Warning;
  case PortalNotice::Waiting: return Tone::Notice;
  }
  return Tone::Notice;
}
static const char *portal_note() {
  if (s_connecting.load())
    return i18n_text("Connecting...");
  switch (s_portal_notice.load()) {
  case PortalNotice::Failed:
    return i18n_text("Connection failed. Try again");
  case PortalNotice::Connected:
    return i18n_text("Connected");
  case PortalNotice::SaveFailed:
    return i18n_text("Cannot save network. Retry");
  default:
    return i18n_text("Connect your phone");
  }
}

static void on_wifi_event(void *arg, esp_event_base_t base, int32_t id,
                          void *data) {
  if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
    if (s_reconnect_allowed && !s_connecting && !s_portal_active) {
      esp_wifi_connect();
    }
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
    s_connected = false;
    // During portal connect, ignore transient disconnects; wait for GOT_IP or
    // timeout.
    xEventGroupClearBits(s_events, CONNECTED_BIT);
    if (!s_portal_active && s_connecting && data) {
      const auto *event = static_cast<const wifi_event_sta_disconnected_t *>(data);
      // A deliberate disconnect from the preceding attempt is not a
      // response to the current one.
      if (event->reason != WIFI_REASON_ASSOC_LEAVE)
        xEventGroupSetBits(s_events, event->reason == WIFI_REASON_AUTH_EXPIRE
                                         ? AUTH_EXPIRED_BIT : FAIL_BIT);
    }
    if (s_reconnect_allowed && !s_connecting && !s_portal_active) {
      esp_wifi_connect();
    }
  } else if (base == WIFI_EVENT && id == WIFI_EVENT_SCAN_DONE) {
    uint16_t n = 0;
    esp_wifi_scan_get_ap_num(&n);
    if (n > 64) {
      n = 64;
    }
    std::vector<wifi_ap_record_t> rec(n);
    if (n > 0) {
      esp_wifi_scan_get_ap_records(&n, rec.data());
      rec.resize(n);
    }
    {
      std::lock_guard<std::mutex> lock(s_scan_mu);
      s_scan_records.swap(rec);
#ifdef XIAOKE_CARDPUTER_WIFI_SETUP
      s_scan_complete = true;
      ++s_scan_generation;
#endif
      ESP_LOGI(TAG, "Wi-Fi scan completed: %u networks",
               static_cast<unsigned>(n));
    }
  } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
    s_connected = true;
    xEventGroupSetBits(s_events, CONNECTED_BIT);
  }
}

static esp_err_t send_json(httpd_req_t *req, const char *json) {
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Connection", "close");
  return httpd_resp_sendstr(req, json);
}

static esp_err_t portal_captive(httpd_req_t *req);

static esp_err_t portal_index(httpd_req_t *req) {
  if (!strstr(req->uri, "lang="))
    return portal_captive(req);
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  const size_t len = static_cast<size_t>(wifi_configuration_html_end -
                                         wifi_configuration_html_start);
  return httpd_resp_send(req, wifi_configuration_html_start, len);
}

static esp_err_t portal_done(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  const size_t len = static_cast<size_t>(wifi_configuration_done_html_end -
                                         wifi_configuration_done_html_start);
  return httpd_resp_send(req, wifi_configuration_done_html_start, len);
}

static esp_err_t portal_captive(httpd_req_t *req) {
  char loc[96];
  snprintf(loc, sizeof(loc), "http://192.168.4.1/?lang=%s&_=%lld",
           strcmp(i18n_current_lang(), "en") == 0   ? "en-US"
           : strcmp(i18n_current_lang(), "ja") == 0 ? "ja-JP"
                                                    : i18n_current_lang(),
           static_cast<long long>(esp_timer_get_time()));
  httpd_resp_set_status(req, "302 Found");
  httpd_resp_set_hdr(req, "Location", loc);
  httpd_resp_set_hdr(req, "Connection", "close");
  httpd_resp_send(req, nullptr, 0);
  return ESP_OK;
}

static esp_err_t portal_scan(httpd_req_t *req) {
  bool support_5g = false;
#ifdef CONFIG_SOC_WIFI_SUPPORT_5G
  support_5g = true;
#endif
  cJSON *root = cJSON_CreateObject();
  cJSON *aps = cJSON_CreateArray();
  if (!root || !aps) {
    cJSON_Delete(root);
    cJSON_Delete(aps);
    return ESP_ERR_NO_MEM;
  }
  cJSON_AddBoolToObject(root, "support_5g", support_5g);
  cJSON_AddItemToObject(root, "aps", aps);
  {
    std::lock_guard<std::mutex> lock(s_scan_mu);
    for (size_t i = 0; i < s_scan_records.size(); ++i) {
      const auto &r = s_scan_records[i];
      cJSON *item = cJSON_CreateObject();
      if (!item)
        continue;
      char ssid[33] = {};
      memcpy(ssid, r.ssid, 32);
      cJSON_AddStringToObject(item, "ssid", ssid);
      cJSON_AddNumberToObject(item, "rssi", r.rssi);
      cJSON_AddNumberToObject(item, "authmode", static_cast<int>(r.authmode));
      cJSON_AddItemToArray(aps, item);
    }
  }
  char *text = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  if (!text)
    return ESP_ERR_NO_MEM;
  const esp_err_t err = send_json(req, text);
  cJSON_free(text);
  return err;
}

static bool connect_sta(const char *ssid, const char *pass, int timeout_ms,
                        bool provisioning = false, uint8_t channel = 0) {
  wifi_config_t cfg = {};
  strncpy(reinterpret_cast<char *>(cfg.sta.ssid), ssid, sizeof(cfg.sta.ssid));
  strncpy(reinterpret_cast<char *>(cfg.sta.password), pass ? pass : "",
          sizeof(cfg.sta.password));
  cfg.sta.threshold.authmode = WIFI_AUTH_OPEN;
  cfg.sta.scan_method = provisioning ? WIFI_ALL_CHANNEL_SCAN : WIFI_FAST_SCAN;
  cfg.sta.failure_retry_cnt = provisioning ? 1 : 0;
  cfg.sta.channel = channel;
  if (s_settings.remember_bssid) {
    for (const auto &network : s_settings.networks) {
      if (network.ssid != ssid || network.bssid.empty())
        continue;
      unsigned bytes[6];
      if (sscanf(network.bssid.c_str(), "%2x%2x%2x%2x%2x%2x", &bytes[0],
                 &bytes[1], &bytes[2], &bytes[3], &bytes[4], &bytes[5]) == 6) {
        cfg.sta.bssid_set = true;
        for (int i = 0; i < 6; ++i)
          cfg.sta.bssid[i] = bytes[i];
      }
      break;
    }
  }

  constexpr EventBits_t outcome = CONNECTED_BIT | FAIL_BIT | AUTH_EXPIRED_BIT;
  xEventGroupClearBits(s_events, outcome);
  if (provisioning && s_portal_cancelled)
    return false;
  s_connecting = true;
  if (esp_wifi_set_config(WIFI_IF_STA, &cfg) != ESP_OK) {
    s_connecting = false;
    return false;
  }
  if (provisioning) {
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  // After a hardware reset the AP can still be expiring the old session.
  // Retry only a timed-out authentication exchange, on this same profile.
  int auth_retries = provisioning || s_retry_saved ? 0 : 5;
  EventBits_t bits = 0;
  do {
    if (esp_wifi_connect() != ESP_OK) {
      s_connecting = false;
      return false;
    }
    bits = xEventGroupWaitBits(s_events, outcome, pdTRUE, pdFALSE, pdMS_TO_TICKS(timeout_ms));
  } while (bits == AUTH_EXPIRED_BIT && auth_retries-- > 0);
  const bool connected = (bits & CONNECTED_BIT) && s_connected;
  if (!connected)
    esp_wifi_disconnect();
  s_connecting = false;
  return connected;
}

// Callers serialize provisioning commands before accessing Wi-Fi settings.
static PortalNotice save_portal_credentials(const char *ssid, const char *pass, int timeout_ms) {
  if (s_portal_cancelled) return PortalNotice::Failed;
  s_submission_saved = false;
  if (!connect_sta(ssid, pass, timeout_ms, true)) {
    s_portal_notice = PortalNotice::Failed;
    return PortalNotice::Failed;
  }
  wifi_ap_record_t connected{};
  char bssid[13]{};
  if (esp_wifi_sta_get_ap_info(&connected) == ESP_OK)
    snprintf(bssid, sizeof(bssid), "%02x%02x%02x%02x%02x%02x",
             connected.bssid[0], connected.bssid[1], connected.bssid[2],
             connected.bssid[3], connected.bssid[4], connected.bssid[5]);
  bool persisted = false;
  {
    std::lock_guard<std::mutex> lock(s_portal_commit_mu);
    if (s_portal_accepts_submission) {
      const auto previous = s_settings;
      persisted = wifi_settings::Add(s_settings, {ssid, pass, bssid});
      if (persisted && !network_handoff_publish("wifi", ssid, pass, nullptr)) {
        persisted = false;
        (void)wifi_settings::Save(previous);
        s_settings = previous;
      }
      s_submission_saved = persisted;
    }
  }
  const auto result = persisted ? PortalNotice::Connected : PortalNotice::SaveFailed;
  s_portal_notice = result;
  return result;
}

static esp_err_t portal_submit(httpd_req_t *req) {
  // 防止其它网站利用浏览器向配网页面发起跨站配置请求。原生设备配网
  // 客户端可不发送 Origin；网页请求只允许本机 AP 的固定 origin。
  char origin[96] = {};
  const size_t origin_length = httpd_req_get_hdr_value_len(req, "Origin");
  if (origin_length && (origin_length >= sizeof(origin) ||
                        httpd_req_get_hdr_value_str(req, "Origin", origin,
                                                    sizeof(origin)) != ESP_OK ||
                        strcmp(origin, "http://192.168.4.1") != 0)) {
    httpd_resp_send_err(req, HTTPD_403_FORBIDDEN,
                        "Cross-origin request denied");
    return ESP_OK;
  }
  if (req->content_len <= 0 || req->content_len > 1024) {
    return send_json(req, "{\"success\":false,\"error\":\"bad payload\"}");
  }
  std::string body(static_cast<size_t>(req->content_len) + 1, '\0');
  size_t received = 0;
  while (received < static_cast<size_t>(req->content_len)) {
    const int n = httpd_req_recv(req, body.data() + received,
                                 req->content_len - received);
    if (n <= 0)
      return send_json(req, "{\"success\":false,\"error\":\"recv failed\"}");
    received += static_cast<size_t>(n);
  }
  body.resize(received);

  cJSON *json = cJSON_Parse(body.c_str());
  if (!json) {
    return send_json(req, "{\"success\":false,\"error\":\"invalid json\"}");
  }
  cJSON *ssid_j = cJSON_GetObjectItemCaseSensitive(json, "ssid");
  cJSON *pass_j = cJSON_GetObjectItemCaseSensitive(json, "password");
  if (!cJSON_IsString(ssid_j) || !ssid_j->valuestring ||
      ssid_j->valuestring[0] == '\0') {
    cJSON_Delete(json);
    return send_json(req, "{\"success\":false,\"error\":\"ssid required\"}");
  }
  const char *ssid = ssid_j->valuestring;
  const char *pass =
      cJSON_IsString(pass_j) && pass_j->valuestring ? pass_j->valuestring : "";

  // Wi-Fi 原生字段上限：SSID 32 bytes，WPA 密码最多 64 bytes。
  if (strlen(ssid) > 32 || strlen(pass) > 64) {
    cJSON_Delete(json);
    return send_json(req,
                     "{\"success\":false,\"error\":\"credentials too long\"}");
  }
  PortalNotice result;
  {
    std::lock_guard<std::mutex> lock(s_portal_command_mu);
    result = save_portal_credentials(ssid, pass, 20000);
  }
  cJSON_Delete(json);
  switch (result) {
  case PortalNotice::Connected: return send_json(req, "{\"success\":true}");
  case PortalNotice::SaveFailed:
    return send_json(req, "{\"success\":false,\"error\":\"save failed\"}");
  default:
    return send_json(req, "{\"success\":false,\"error\":\"Connection failed\"}");
  }
}

// The HTML is the pinned upstream page. These endpoints preserve its complete
// network-management flow while retaining Core's bounded storage and handoff.
static bool portal_same_origin(httpd_req_t *req) {
  char value[160]{};
  for (const char *name : {"Origin", "Referer"}) {
    const auto length = httpd_req_get_hdr_value_len(req, name);
    if (!length)
      continue;
    if (length >= sizeof(value) ||
        httpd_req_get_hdr_value_str(req, name, value, sizeof(value)) != ESP_OK)
      return false;
    if (!strcmp(name, "Origin")) {
      if (strcmp(value, "http://192.168.4.1"))
        return false;
    } else if (strncmp(value, "http://192.168.4.1/", 19))
      return false;
  }
  return true;
}
static esp_err_t portal_json(httpd_req_t *req, cJSON *json) {
  char *text = cJSON_PrintUnformatted(json);
  cJSON_Delete(json);
  if (!text)
    return ESP_ERR_NO_MEM;
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  const auto result = send_json(req, text);
  cJSON_free(text);
  return result;
}
static cJSON *portal_read_json(httpd_req_t *req) {
  if (!portal_same_origin(req) || req->content_len <= 0 ||
      req->content_len > 1024)
    return nullptr;
  std::string body(req->content_len, '\0');
  size_t received = 0;
  while (received < body.size()) {
    int count =
        httpd_req_recv(req, body.data() + received, body.size() - received);
    if (count <= 0)
      return nullptr;
    received += count;
  }
  const char *end = nullptr;
  return cJSON_ParseWithLengthOpts(body.c_str(), body.size() + 1, &end, true);
}
static esp_err_t portal_saved_list(httpd_req_t *req) {
  std::lock_guard<std::mutex> lock(s_portal_command_mu);
  cJSON *list = cJSON_CreateArray();
  if (!list)
    return ESP_ERR_NO_MEM;
  for (const auto &network : s_settings.networks)
    cJSON_AddItemToArray(list, cJSON_CreateString(network.ssid.c_str()));
  return portal_json(req, list);
}
static bool portal_index_value(httpd_req_t *req, size_t &index) {
  if (!portal_same_origin(req))
    return false;
  char query[48]{}, value[12]{};
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK ||
      httpd_query_key_value(query, "index", value, sizeof(value)) != ESP_OK ||
      !value[0])
    return false;
  for (char c : std::string(value))
    if (c < '0' || c > '9')
      return false;
  char *end = nullptr;
  unsigned long parsed = strtoul(value, &end, 10);
  if (!end || *end || parsed >= s_settings.networks.size())
    return false;
  index = parsed;
  return true;
}
static esp_err_t portal_saved_default(httpd_req_t *req) {
  std::lock_guard<std::mutex> lock(s_portal_command_mu);
  size_t index;
  if (!portal_index_value(req, index))
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                               "Invalid network index");
  return send_json(req, wifi_settings::Select(s_settings, index)
                            ? "{}"
                            : "{\"success\":false,\"error\":\"Save failed\"}");
}
static bool forget_portal_network(size_t index) {
  wifi_ap_record_t current{};
  const bool connected = esp_wifi_sta_get_ap_info(&current) == ESP_OK;
  char ssid[33]{};
  memcpy(ssid, current.ssid, 32);
  const bool forget_current =
      connected && s_settings.networks[index].ssid == ssid;
  if (forget_current && !network_handoff_clear())
    return false;
  if (!wifi_settings::Remove(s_settings, index))
    return false;
  if (forget_current) {
    s_submission_saved = false;
    esp_wifi_disconnect();
  }
  return true;
}
static esp_err_t portal_saved_delete(httpd_req_t *req) {
  std::lock_guard<std::mutex> lock(s_portal_command_mu);
  size_t index;
  if (!portal_index_value(req, index))
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid network index");
  return send_json(req, forget_portal_network(index) ? "{}"
      : "{\"success\":false,\"error\":\"Save failed\"}");
}
static esp_err_t portal_advanced_config(httpd_req_t *req) {
  std::lock_guard<std::mutex> lock(s_portal_command_mu);
  cJSON *json = cJSON_CreateObject();
  if (!json)
    return ESP_ERR_NO_MEM;
  cJSON_AddNumberToObject(json, "max_tx_power", s_settings.max_tx_power);
  cJSON_AddBoolToObject(json, "remember_bssid", s_settings.remember_bssid);
  cJSON_AddBoolToObject(json, "sleep_mode", s_settings.sleep_mode);
  return portal_json(req, json);
}
static esp_err_t portal_advanced_submit(httpd_req_t *req) {
  cJSON *json = portal_read_json(req);
  if (!json)
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                               "Invalid configuration");
  auto *power = cJSON_GetObjectItemCaseSensitive(json, "max_tx_power");
  auto *remember = cJSON_GetObjectItemCaseSensitive(json, "remember_bssid");
  auto *sleep = cJSON_GetObjectItemCaseSensitive(json, "sleep_mode");
  const bool valid = cJSON_IsNumber(power) &&
                     power->valuedouble == power->valueint &&
                     power->valueint >= 8 && power->valueint <= 84 &&
                     cJSON_IsBool(remember) && cJSON_IsBool(sleep);
  if (!valid) {
    cJSON_Delete(json);
    return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                               "Invalid configuration");
  }
  std::lock_guard<std::mutex> lock(s_portal_command_mu);
  auto next = s_settings;
  next.max_tx_power = power->valueint;
  next.remember_bssid = cJSON_IsTrue(remember);
  next.sleep_mode = cJSON_IsTrue(sleep);
  cJSON_Delete(json);
  bool ok = esp_wifi_set_max_tx_power(next.max_tx_power) == ESP_OK &&
            esp_wifi_set_ps(next.sleep_mode ? WIFI_PS_MIN_MODEM
                                            : WIFI_PS_NONE) == ESP_OK;
  if (ok)
    ok = wifi_settings::Save(next);
  if (ok)
    s_settings = std::move(next);
  else {
    esp_wifi_set_max_tx_power(s_settings.max_tx_power);
    esp_wifi_set_ps(s_settings.sleep_mode ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
  }
  return send_json(req, ok ? "{\"success\":true}"
                           : "{\"success\":false,\"error\":\"Save failed\"}");
}

static void request_portal_finish() {
  std::lock_guard<std::mutex> lock(s_portal_commit_mu);
  s_portal_accepts_submission = false;
  s_portal_cancelled = true;
  xEventGroupSetBits(s_events, PROVISIONED_BIT);
}

static esp_err_t portal_exit(httpd_req_t *req) {
  if (!portal_same_origin(req))
    return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN,
                               "Cross-origin request denied");
  std::lock_guard<std::mutex> lock(s_portal_command_mu);
  if (!s_submission_saved || !s_connected)
    return send_json(
        req, "{\"success\":false,\"error\":\"Network not configured\"}");
  const auto result = send_json(req, "{\"success\":true}");
  if (result == ESP_OK && !s_portal_cancelled)
    request_portal_finish();
  return result;
}

static void register_uri(httpd_handle_t server, const char *uri,
                         httpd_method_t method,
                         esp_err_t (*handler)(httpd_req_t *)) {
  httpd_uri_t u = {};
  u.uri = uri;
  u.method = method;
  u.handler = handler;
  u.user_ctx = nullptr;
  httpd_register_uri_handler(server, &u);
}

static void build_ap_ssid(void) {
  uint8_t mac[6] = {0};
  esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
  char buf[32];
  snprintf(buf, sizeof(buf), "Xiaoke-%02X%02X", mac[4], mac[5]);
  s_ap_ssid = buf;
}

static bool start_portal(void) {
  xEventGroupClearBits(s_events, PROVISIONED_BIT);
  {
    std::lock_guard<std::mutex> lock(s_portal_commit_mu);
    s_portal_accepts_submission = true;
    s_submission_saved = false;
    s_portal_cancelled = false;
  }
  s_portal_active = true;
  s_retry_saved = false;
  s_portal_notice = PortalNotice::Waiting;
  s_reconnect_allowed = false;
  // Stop any stale STA attempt before APSTA scanning, including a timed-out
  // saved network.
  esp_wifi_disconnect();
  build_ap_ssid();
  wifi_config_t ap = {};
  strncpy(reinterpret_cast<char *>(ap.ap.ssid), s_ap_ssid.c_str(),
          sizeof(ap.ap.ssid));
  ap.ap.ssid_len = static_cast<uint8_t>(s_ap_ssid.size());
  ap.ap.max_connection = 4;
  // Match the upstream provisioning hotspot: no AP password.
  ap.ap.authmode = WIFI_AUTH_OPEN;
  ap.ap.channel = 1;
  esp_wifi_set_mode(WIFI_MODE_APSTA);
  esp_wifi_set_config(WIFI_IF_AP, &ap);
  // Startup can open the portal without taking ownership of the device display.

  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.uri_match_fn = httpd_uri_match_wildcard;
  cfg.max_uri_handlers = 32;
  cfg.recv_wait_timeout = 30;
  cfg.send_wait_timeout = 30;
  cfg.stack_size = 8192;
  // HTTP 监听器本身使用通配地址，但只接受连到 AP 地址的会话。
  // 防止设备在 STA 局域网上暴露修改网络凭据的接口。
  cfg.open_fn = [](httpd_handle_t, int socket) -> esp_err_t {
    sockaddr_in local{};
    socklen_t size = sizeof(local);
    if (getsockname(socket, reinterpret_cast<sockaddr *>(&local), &size) != 0 ||
        local.sin_family != AF_INET ||
        local.sin_addr.s_addr != inet_addr("192.168.4.1"))
      return ESP_FAIL;
    return ESP_OK;
  };

  if (httpd_start(&s_httpd, &cfg) != ESP_OK) {
    ESP_LOGE(TAG, "httpd_start failed");
    return false;
  }

  register_uri(s_httpd, "/", HTTP_GET, portal_index);
  register_uri(s_httpd, "/done.html", HTTP_GET, portal_done);
  register_uri(s_httpd, "/scan", HTTP_GET, portal_scan);
  register_uri(s_httpd, "/submit", HTTP_POST, portal_submit);
  register_uri(s_httpd, "/saved/list", HTTP_GET, portal_saved_list);
  register_uri(s_httpd, "/saved/delete", HTTP_GET, portal_saved_delete);
  register_uri(s_httpd, "/saved/set_default", HTTP_GET, portal_saved_default);
  register_uri(s_httpd, "/advanced/config", HTTP_GET, portal_advanced_config);
  register_uri(s_httpd, "/advanced/submit", HTTP_POST, portal_advanced_submit);
  register_uri(s_httpd, "/exit", HTTP_POST, portal_exit);

  const char *captive[] = {
      "/hotspot-detect.html",
      "/generate_204*",
      "/mobile/status.php",
      "/check_network_status.txt",
      "/ncsi.txt",
      "/connecttest.txt",
      "/redirect",
      "/canonical.html",
      "/success.txt",
      "/fwlink/",
      "/connectivity-check.html",
      "/portal.html",
      "/library/test/success.html",
  };
  for (const char *u : captive) {
    register_uri(s_httpd, u, HTTP_GET, portal_captive);
  }

  esp_ip4_addr_t gw = {.addr = ESP_IP4TOADDR(192, 168, 4, 1)};
  s_dns.Start(gw);
  {
    std::lock_guard<std::mutex> lock(s_scan_mu);
    s_scan_records.clear();
#ifdef XIAOKE_CARDPUTER_WIFI_SETUP
    s_scan_complete = false;
    ++s_scan_generation;
#endif
  }
  esp_wifi_scan_start(nullptr, false);
  esp_timer_create_args_t targs = {};
  targs.callback = [](void *) {
    if (!s_connecting) {
      esp_wifi_scan_start(nullptr, false);
    }
  };
  targs.name = "wifi_scan";
  esp_timer_create(&targs, &s_scan_timer);
  esp_timer_start_periodic(s_scan_timer, 10 * 1000 * 1000);

  ESP_LOGI(TAG, "SoftAP '%s' portal http://192.168.4.1/", s_ap_ssid.c_str());
  return true;
}

static void stop_portal(void) {
  {
    std::lock_guard<std::mutex> lock(s_portal_commit_mu);
    s_portal_accepts_submission = false;
    s_portal_cancelled = true;
  }
  xEventGroupSetBits(s_events, FAIL_BIT);
  if (s_scan_timer) {
    esp_timer_stop(s_scan_timer);
    esp_timer_delete(s_scan_timer);
    s_scan_timer = nullptr;
  }
  s_dns.Stop();
  if (s_httpd) {
    httpd_stop(s_httpd);
    s_httpd = nullptr;
  }
  esp_wifi_set_mode(WIFI_MODE_STA);
  // A saved submission may lose the station link just before the phone
  // closes the portal. The saved credentials still own the retry.
  s_reconnect_allowed = s_submission_saved.load() || s_connected.load();
  s_portal_active = false;
  if (!s_connected && s_reconnect_allowed)
    esp_wifi_connect();
}

bool wifi_manager_configure(void) {
  if (!s_events) return false;
  if (s_portal_active || start_portal()) return true;
  stop_portal();
  return false;
}

bool wifi_manager_finish_setup(void) {
  if (!s_portal_active ||
      !(xEventGroupWaitBits(s_events, PROVISIONED_BIT, pdTRUE, pdFALSE, 0) &
        PROVISIONED_BIT))
    return false;
  stop_portal();
  return true;
}

#ifdef XIAOKE_CARDPUTER_WIFI_SETUP
namespace {
class CardputerProvisioning {
public:
  explicit CardputerProvisioning(Board &board) : board_(board) {
    cardputer_setup::CaptureKeys(true);
  }
  ~CardputerProvisioning() { cardputer_setup::CaptureKeys(false); }
  bool Active() const { return setup_.page != Page::Phone; }
  void DrawPhone(const char *note, bool offer_scan) {
    cardputer_setup::Draw(board_, setup_, networks_, scan_complete_, false,
                          s_ap_ssid.c_str(), note, portal_tone(), offer_scan);
  }

  void Refresh(bool entering = false) {
    if (setup_.page == Page::Scan && !s_connecting &&
        (entering || scan_generation_ != s_scan_generation)) {
      std::vector<Network> next;
      bool complete;
      {
        std::lock_guard<std::mutex> lock(s_scan_mu);
        complete = s_scan_complete;
        scan_generation_ = s_scan_generation;
        for (const auto &ap : s_scan_records) {
          const auto *ssid = reinterpret_cast<const char *>(ap.ssid);
          const std::string name(ssid, strnlen(ssid, 32));
          if (!name.empty() &&
              std::none_of(next.begin(), next.end(), [&](const auto &entry) {
                return entry.name == name;
              }))
            next.push_back({name, ap.authmode != WIFI_AUTH_OPEN});
        }
      }
      if (entering || scan_complete_ != complete || next != networks_) {
        const auto focus = Selected().name;
        networks_.swap(next);
        auto selected = std::find_if(networks_.begin(), networks_.end(),
                                     [&](const auto &entry) { return entry.name == focus; });
        setup_.selected = entering ? std::min(setup_.selected, networks_.empty() ? 0 : networks_.size() - 1)
                         : selected != networks_.end() ? static_cast<size_t>(selected - networks_.begin()) : 0;
        scan_complete_ = complete;
        Draw();
      }
    }
  }

  bool Key(char key) {
    const auto previous = setup_.page;
    const auto selected = Selected();
    const auto command = setup_.Handle(key, networks_.size(), selected.name, selected.secured);
    if (command == Command::Back) return false;
    if (command == Command::Finish) {
      std::lock_guard<std::mutex> lock(s_portal_command_mu);
      if (s_submission_saved && s_connected) {
        if (!s_portal_cancelled) request_portal_finish();
        return true;
      }
      setup_.ConnectResult(false);
      result_ = PortalNotice::Failed;
    } else if (command == Command::Connect || command == Command::ConnectSaved) {
      Draw();
      {
        std::lock_guard<std::mutex> lock(s_portal_command_mu);
        if (command == Command::ConnectSaved) {
          const auto saved = SavedIndex();
          if (saved == s_settings.networks.size()) {
            result_ = PortalNotice::SaveFailed;
          } else {
            setup_.password = s_settings.networks[saved].password;
            result_ = save_portal_credentials(setup_.ssid.c_str(), setup_.password.c_str(), 10000);
          }
        } else
          result_ = save_portal_credentials(setup_.ssid.c_str(), setup_.password.c_str(), 10000);
      }
      setup_.ConnectResult(result_ == PortalNotice::Connected);
      cardputer_setup::CaptureKeys(true);
    } else if (command == Command::Forget) {
      std::lock_guard<std::mutex> lock(s_portal_command_mu);
      setup_.ssid = selected.name;
      const auto index = SavedIndex();
      if (index < s_settings.networks.size() && !forget_portal_network(index))
        result_ = PortalNotice::SaveFailed;
      else
        result_ = PortalNotice::Waiting;
      SnapshotSaved();
    } else if (setup_.page != previous) {
      result_ = PortalNotice::Waiting;
      if (setup_.page == Page::Saved) {
        std::lock_guard<std::mutex> lock(s_portal_command_mu);
        SnapshotSaved();
      } else if (setup_.page == Page::Scan) {
        Refresh(true);
      }
    }
    if (Active()) Draw();
    return true;
  }

private:
  using Page = cardputer_setup::Page;
  using Command = cardputer_setup::Command;
  using Network = cardputer_setup::Network;
  Network Selected() const {
    return setup_.selected < networks_.size() ? networks_[setup_.selected] : Network{"", false};
  }
  size_t SavedIndex() const {
    const auto &saved = s_settings.networks;
    return std::find_if(saved.begin(), saved.end(), [&](const auto &entry) {
      return entry.ssid == setup_.ssid;
    }) - saved.begin();
  }
  void SnapshotSaved() {
    networks_.clear();
    for (const auto &network : s_settings.networks)
      networks_.push_back({network.ssid, !network.password.empty()});
    setup_.selected = std::min(setup_.selected, networks_.empty() ? 0 : networks_.size() - 1);
  }
  void Draw() {
    cardputer_setup::Draw(board_, setup_, networks_, scan_complete_,
                          result_ == PortalNotice::SaveFailed, s_ap_ssid.c_str(),
                          portal_note(), portal_tone());
  }

  Board &board_;
  cardputer_setup::Setup setup_;
  std::vector<Network> networks_;
  bool scan_complete_ = false;
  unsigned scan_generation_ = 0;
  PortalNotice result_ = PortalNotice::Waiting;
};
} // namespace
#endif

bool wifi_manager_show_setup(void) {
  if (!s_portal_active) return false;
  auto &board = Board::GetInstance();
  base_ui::reset_text_pages();
#ifndef XIAOKE_CARDPUTER_WIFI_SETUP
  const bool touch = board.HasPointer();
#endif
  const bool single = base_ui::single_primary_key(board);
  const bool independent_back = base_ui::has_independent_back(board);
  const bool swap_boot = base_ui::swaps_primary_key(board);
  base_ui::PrimaryClick boot;
  base_ui::discard_primary_input(board, boot);
  char key_hint[96];
  base_ui::back_key_hint(board, key_hint, sizeof(key_hint));
#ifdef XIAOKE_CARDPUTER_WIFI_SETUP
  CardputerProvisioning keyboard(board);
#endif
  base_ui::PointerGestures pointer;
  pointer.Cancel();
  const char *last_note = portal_note();
  int64_t voice_notice_until = 0;
  unsigned phase = 0;
  int pages = 1;
  int64_t next_frame = esp_timer_get_time() + 4500000;
  const auto draw = [&](const char *note) {
    const bool offer_scan = !s_connecting.load() && esp_timer_get_time() >= voice_notice_until &&
                            s_portal_notice.load() != PortalNotice::Connected;
#ifdef XIAOKE_CARDPUTER_WIFI_SETUP
    keyboard.DrawPhone(note, offer_scan);
#else
    pages = base_ui::wifi_setup(board, s_ap_ssid.c_str(), note, key_hint,
                                touch || single, phase, true, s_connecting.load(), portal_tone(), offer_scan);
#endif
  };
  draw(last_note);
  // Returning hides the instructions. The phone can still complete setup.
  for (;;) {
    base_ui::animate_footer(board);
    if (wifi_manager_finish_setup()) return true;
#ifdef XIAOKE_CARDPUTER_WIFI_SETUP
    if (const char key = cardputer_setup::TakeKey(); key && !keyboard.Key(key)) break;
    keyboard.Refresh();
    if (keyboard.Active()) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }
#endif
    const auto now = esp_timer_get_time();
    const char *note = now < voice_notice_until
        ? i18n_text("Voice needs a registered online device") : portal_note();
    if (last_note != note) {
      last_note = note;
      phase = 0;
      next_frame = now + 4500000;
      draw(last_note);
    } else if (pages > 1 && now >= next_frame) {
      next_frame = now + 4500000;
      ++phase;
      draw(last_note);
    }
    const bool ok_down = board.ButtonRead(BoardButton::Ok);
    const bool back_down = board.ButtonRead(BoardButton::Back);
    const bool primary_down = swap_boot ? back_down : ok_down;
    bool back_requested = false, voice_requested = false;
    const auto handle = [&](bool, base_ui::PrimaryAction press, uint8_t) {
      back_requested |= press == base_ui::PrimaryAction::Back;
      voice_requested |= press == base_ui::PrimaryAction::Hold;
      if (single && pages > 1 && press == base_ui::PrimaryAction::Execute) {
        ++phase;
        next_frame = esp_timer_get_time() + 4500000;
        draw(last_note);
      }
    };
    PrimaryButtonInput buffered;
    if (!swap_boot && board.TakePrimaryButtonInput(buffered))
      boot.Replay(buffered, esp_timer_get_time(), true, handle);
    else
      handle(primary_down, boot.UpdateLevel(primary_down, esp_timer_get_time(), true,
                                           board.PrimaryButtonSource()), board.PrimaryButtonSource());
    const auto back_key = swap_boot ? BoardButton::Ok : BoardButton::Back;
    const bool secondary_back = independent_back && board.ButtonPressed(back_key) &&
                                (swap_boot ? ok_down : back_down) && !primary_down;
    if (back_requested || secondary_back)
      break;
    if (voice_requested) {
      voice_notice_until = now + 4500000;
      last_note = i18n_text("Voice needs a registered online device");
      phase = 0;
      draw(last_note);
    }
    if (board.HasPointer()) {
      BoardPointer sample;
      if (!board.ReadPointer(sample))
        pointer.Cancel();
      else {
        const auto event = pointer.Update(sample, esp_timer_get_time());
        const auto view = base_ui::layout(board);
        if (base_ui::provisioning_back(event, base_ui::message_back_box(view)))
          break;
      }
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

// A radio hint only. The station still scans other channels if the AP moved.
static uint8_t last_channel() {
  nvs_handle_t h;
  uint8_t channel = 0;
  if (nvs_open("wifi", NVS_READONLY, &h) == ESP_OK) {
    nvs_get_u8(h, "last_channel", &channel);
    nvs_close(h);
  }
  return channel;
}

static void remember_channel(uint8_t previous) {
  wifi_ap_record_t ap{};
  nvs_handle_t h;
  if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK || !ap.primary || ap.primary == previous ||
      nvs_open("wifi", NVS_READWRITE_PURGE, &h) != ESP_OK)
    return;
  if (nvs_set_u8(h, "last_channel", ap.primary) == ESP_OK)
    nvs_commit(h);
  nvs_close(h);
}

// A single profile can associate immediately. For multiple profiles, scan
// once in saved priority order and start association on the observed channel.
// A hidden AP or failed scan still gets a directed connection attempt.
static std::vector<uint8_t> saved_channels() {
  const auto &networks = s_settings.networks;
  std::vector<uint8_t> channels(networks.size());
  if (networks.size() == 1)
    return {last_channel()};
  if (networks.empty())
    return channels;
  wifi_scan_config_t config{};
  config.show_hidden = true;
  if (esp_wifi_scan_start(&config, true) != ESP_OK)
    return channels;
  uint16_t count = 0;
  bool complete = esp_wifi_scan_get_ap_num(&count) == ESP_OK;
  for (uint16_t i = 0; i < count; ++i) {
    wifi_ap_record_t ap{};
    if (esp_wifi_scan_get_ap_record(&ap) != ESP_OK) {
      complete = false;
      break;
    }
    if (!ap.ssid[0])
      complete = false;
    for (size_t j = 0; j < networks.size(); ++j)
      if (!channels[j] && networks[j].ssid == reinterpret_cast<const char *>(ap.ssid))
        channels[j] = ap.primary;
  }
  esp_wifi_clear_ap_list();
  if (complete)
    for (auto &channel : channels)
      if (!channel) channel = UINT8_MAX;
  return channels;
}

static bool begin_wifi_clock() {
  static bool initialized = false;
  if (!initialized) {
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        2, ESP_SNTP_SERVER_LIST("pool.ntp.org", "1.pool.ntp.org"));
    initialized = esp_netif_sntp_init(&config) == ESP_OK;
  }
  return initialized;
}

bool wifi_manager_retry_pending(void) { return s_retry_saved && !s_portal_active; }

static bool join_saved_networks() {
  const auto channels = saved_channels();
  for (size_t i = 0; i < channels.size(); ++i) {
    const auto &network = s_settings.networks[i];
    if (channels[i] == UINT8_MAX ||
        !connect_sta(network.ssid.c_str(), network.password.c_str(), 8000, false, channels[i]))
      continue;
    s_retry_saved = false;
    s_reconnect_allowed = true;
    if (std::time(nullptr) < hub_clock::kFirstValidUtc)
      begin_wifi_clock();
    if (channels.size() == 1)
      remember_channel(channels[0]);
    return network_handoff_publish("wifi", network.ssid.c_str(),
                                   network.password.c_str(), nullptr);
  }
  if (s_settings.networks.empty())
    return wifi_manager_configure();
  // The UI schedules the next pass after entering offline mode.
  s_retry_saved = true;
  return false;
}

bool wifi_manager_start(void) {
  if (wifi_manager_retry_pending())
    return join_saved_networks();
  if (!s_events) {
    s_events = xEventGroupCreate();
  }

  static bool net_ready = false;
  if (!net_ready) {
    esp_err_t e = esp_netif_init();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {
      ESP_ERROR_CHECK(e);
    }
    e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) {
      ESP_ERROR_CHECK(e);
    }
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t icfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&icfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                               &on_wifi_event, nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                               &on_wifi_event, nullptr));
    net_ready = true;
  }

  if (!wifi_settings::Load(s_settings)) {
    ESP_LOGE(TAG, "Cannot read saved network settings");
    return false;
  }
  ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
  ESP_ERROR_CHECK(esp_wifi_start());
  // PHY calibration can retire entries after the early NVS recovery pass.
  if (!finish_interrupted_nvs_purge())
    ESP_LOGW(TAG, "NVS purge incomplete after radio startup");
  if (esp_wifi_set_max_tx_power(s_settings.max_tx_power) != ESP_OK)
    ESP_LOGW(TAG, "Saved TX power unavailable on this radio");
  esp_wifi_set_ps(s_settings.sleep_mode ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
  return join_saved_networks();
}

bool wifi_manager_is_connected(void) { return s_connected && !s_portal_active; }
bool wifi_manager_portal_active(void) { return s_portal_active; }

bool wifi_manager_sync_time(void) {
  if (!s_connected || !begin_wifi_clock())
    return false;
  // 不关闭 TLS 的证书或时间验证。时间同步失败则清单请求保持失败可重试。
  return esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000)) == ESP_OK;
}
