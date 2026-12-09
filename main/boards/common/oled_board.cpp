#include "i2c_registry.hpp"
#include "oled_board.hpp"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

void OledBoard::Initialize() {
    // SSD1306 两种已审查屏幕规格共用传输，不能把未知大屏裁掉冒充适配。
    ESP_ERROR_CHECK(config_.width == 128 && (config_.height == 32 || config_.height == 64) ? ESP_OK : ESP_ERR_INVALID_ARG);
    InitializePower();
    input_.Initialize();
    i2c_master_bus_config_t bus{};
    bus.i2c_port = I2C_NUM_0;
    bus.sda_io_num = static_cast<gpio_num_t>(config_.sda);
    bus.scl_io_num = static_cast<gpio_num_t>(config_.scl);
    bus.clk_source = I2C_CLK_SRC_DEFAULT;
    bus.glitch_ignore_cnt = 7;
    bus.flags.enable_internal_pullup = true;
    ESP_ERROR_CHECK(base_i2c::Create(&bus, &bus_));
    esp_lcd_panel_io_i2c_config_t io{};
    io.dev_addr = config_.address;
    io.scl_speed_hz = 400000;
    io.control_phase_bytes = 1;
    io.dc_bit_offset = 6;
    io.lcd_cmd_bits = io.lcd_param_bits = 8;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c(bus_, &io, &io_));
    esp_lcd_panel_ssd1306_config_t vendor{};
    vendor.height = config_.height;
    esp_lcd_panel_dev_config_t panel{};
    panel.reset_gpio_num = static_cast<gpio_num_t>(config_.reset);
    panel.bits_per_pixel = 1;
    panel.vendor_config = &vendor;
    ESP_ERROR_CHECK(esp_lcd_new_panel_ssd1306(io_, &panel, &panel_));
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel_));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel_));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(panel_, config_.mirror_x, config_.mirror_y));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel_, true));
}
void OledBoard::FlushDisplay(const uint16_t *rgb) {
    ESP_ERROR_CHECK(rgb && panel_ ? ESP_OK : ESP_ERR_INVALID_STATE);
    pixels_.fill(0);
    for (int y = 0; y < config_.height; ++y) for (int x = 0; x < config_.width; ++x) {
        const uint16_t pixel = rgb[y * config_.width + x];
        const unsigned light = ((pixel >> 11) & 31) * 598 + ((pixel >> 5) & 63) * 587 + (pixel & 31) * 228;
        if (light >= 32000) pixels_[(y / 8) * config_.width + x] |= 1U << (y % 8);
    }
    ESP_ERROR_CHECK(esp_lcd_panel_draw_bitmap(panel_, 0, 0, config_.width, config_.height, pixels_.data()));
}
OledBoard::~OledBoard() {
    if (panel_) esp_lcd_panel_del(panel_);
    if (io_) esp_lcd_panel_io_del(io_);
    if (bus_) base_i2c::Delete(bus_);
}
