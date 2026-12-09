#include "touch_input.hpp"
#include "esp_err.h"
#include "esp_log.h"

void TouchInput::Initialize(i2c_master_bus_handle_t bus, const TouchConfig &settings, Factory factory,
                            Configure configure, void *context) {
    ESP_ERROR_CHECK(!io_ && !touch_ && bus && factory && settings.x_max && settings.y_max ? ESP_OK : ESP_ERR_INVALID_STATE);
    const uint8_t addresses[] = {settings.address, settings.backup_address};
    for (uint8_t address : addresses) {
        if (!address) continue;
        esp_lcd_panel_io_i2c_config_t io{};
        io.dev_addr = address;
        io.scl_speed_hz = settings.clock_hz;
        io.control_phase_bytes = 1;
        io.lcd_cmd_bits = settings.command_bits;
        io.flags.disable_control_phase = true;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(bus, &io, &io_));
        esp_lcd_touch_config_t config{};
        // 官方驱动的软件 mirror 使用 max - coordinate，max 应为最后一个像素。
        config.x_max = settings.x_max - 1;
        config.y_max = settings.y_max - 1;
        config.rst_gpio_num = static_cast<gpio_num_t>(settings.reset);
        config.int_gpio_num = static_cast<gpio_num_t>(settings.interrupt);
        config.flags.swap_xy = settings.swap_xy;
        config.flags.mirror_x = settings.mirror_x;
        config.flags.mirror_y = settings.mirror_y;
        if (configure) configure(context, config, address);
        // 不创建额外触摸任务，不申请全屏 touch framebuffer。UI 在自己的任务采样。
        esp_lcd_touch_handle_t candidate = nullptr;
        const esp_err_t err = factory(io_, &config, &candidate);
        if (err == ESP_OK) {
            touch_ = candidate;
            return;
        }
        ESP_LOGW("base_touch", "Touch address 0x%02x unavailable (%s)", address, esp_err_to_name(err));
        esp_lcd_panel_io_del(io_);
        io_ = nullptr;
    }
}

bool TouchInput::Read(BoardPointer &point, int width, int height) {
    if (!touch_ || esp_lcd_touch_read_data(touch_) != ESP_OK) return false;
    esp_lcd_touch_point_data_t data{};
    uint8_t count = 0;
    if (esp_lcd_touch_get_data(touch_, &data, &count, 1) != ESP_OK) return false;
    point.down = count != 0;
    if (point.down) {
        // 异常坐标不裁剪成某个按钮；这次手势应取消，避免误操作。
        if (data.x >= width || data.y >= height) return false;
        point.x = data.x;
        point.y = data.y;
    }
    return true;
}

TouchInput::~TouchInput() {
    if (touch_) esp_lcd_touch_del(touch_);
    if (io_) esp_lcd_panel_io_del(io_);
}
