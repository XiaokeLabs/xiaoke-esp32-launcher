#pragma once

/* Host-test stand-in for ESP-IDF esp_log.h. The firmware build does not
 * put host_test/stubs on the include path, so this header is never used there.
 */
#ifndef HOST_TEST
#error "host_test/stubs/esp_log.h is only for HOST_TEST builds"
#endif

static inline void host_esp_log_noop(const char *tag)
{
    (void)tag;
}

#define ESP_LOGE(tag, ...) host_esp_log_noop(tag)
#define ESP_LOGW(tag, ...) host_esp_log_noop(tag)
#define ESP_LOGI(tag, ...) host_esp_log_noop(tag)
#define ESP_LOGD(tag, ...) host_esp_log_noop(tag)
#define ESP_LOGV(tag, ...) host_esp_log_noop(tag)
