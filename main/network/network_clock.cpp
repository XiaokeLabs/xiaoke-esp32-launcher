#include "network_clock.h"
#include "esp_netif_sntp.h"

bool network_clock_sync() {
  static bool initialized = false;
  if (!initialized) {
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(
        2, ESP_SNTP_SERVER_LIST("pool.ntp.org", "1.pool.ntp.org"));
    if (esp_netif_sntp_init(&config) != ESP_OK)
      return false;
    initialized = true;
  }
  // 时间失败时保留 TLS 时间/证书校验，允许用户在网络设置中重试。
  return esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000)) == ESP_OK;
}
