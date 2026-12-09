// 可直接复制到独立 App 的主循环中；完整说明见仓库根目录 exit_to_base.md。
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"

void xiaoke_app_exit_poll(void)
{
    static int64_t pressed_at_us = 0;
    if (gpio_get_level(GPIO_NUM_0) != 0) {
        pressed_at_us = 0;
        return;
    }
    if (pressed_at_us == 0) {
        pressed_at_us = esp_timer_get_time();
        return;
    }
    if (esp_timer_get_time() - pressed_at_us < 3 * 1000 * 1000LL) {
        return;
    }
    const esp_partition_t *factory = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (!factory) {
        ESP_LOGE("app_exit", "factory partition not found");
        return;
    }
    if (esp_ota_set_boot_partition(factory) != ESP_OK) {
        ESP_LOGE("app_exit", "failed to select factory");
        return;
    }
    esp_restart();
}
