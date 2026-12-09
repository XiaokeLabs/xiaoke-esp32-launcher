#pragma once
#include "esp_lcd_touch.h"
#ifdef __cplusplus
extern "C" {
#endif
// 总线与 panel IO 由调用方拥有；驱动只拥有触摸状态与复位脚。
esp_err_t esp_lcd_touch_new_i2c_cst226se(esp_lcd_panel_io_handle_t io,
    const esp_lcd_touch_config_t *config, esp_lcd_touch_handle_t *touch);
#ifdef __cplusplus
}
#endif
