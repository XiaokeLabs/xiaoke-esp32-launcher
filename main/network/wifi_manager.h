#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Wi-Fi via Espressif esp_wifi / esp_netif / esp_http_server.
 * Loads NVS STA creds. Empty profiles or manual setup open the captive portal
 * (78/esp-wifi-connect HTML pages under network/wifi_portal/).
 */
bool wifi_manager_start(void);
bool wifi_manager_retry_pending(void);
bool wifi_manager_configure(void);
bool wifi_manager_show_setup(void);
bool wifi_manager_finish_setup(void);
bool wifi_manager_is_connected(void);
bool wifi_manager_portal_active(void);
bool wifi_manager_sync_time(void);

#ifdef __cplusplus
}
#endif
