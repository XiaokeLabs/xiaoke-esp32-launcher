#include "i80_board.hpp"
#include <algorithm>

esp_lcd_panel_io_handle_t I80Board::InitializeTransport(
    size_t max_transfer_bytes, esp_lcd_panel_io_color_trans_done_cb_t callback, void *context) {
    // 只写模式的 RD 必须保持高；先预置再使能输出，避免意外读周期。
    SetOutput(config_.rd, true);
    esp_lcd_i80_bus_config_t bus{};
    bus.dc_gpio_num = static_cast<gpio_num_t>(config_.dc);
    bus.wr_gpio_num = static_cast<gpio_num_t>(config_.wr);
    bus.clk_src = LCD_CLK_SRC_DEFAULT;
    for (int i = 0; i < 8; ++i) bus.data_gpio_nums[i] = static_cast<gpio_num_t>(config_.data[i]);
    bus.bus_width = 8;
    bus.max_transfer_bytes = max_transfer_bytes;
    bus.dma_burst_size = 64;
    ESP_ERROR_CHECK(esp_lcd_new_i80_bus(&bus, &bus_));
    esp_lcd_panel_io_i80_config_t io{};
    io.cs_gpio_num = static_cast<gpio_num_t>(config_.cs);
    io.pclk_hz = config_.clock_hz;
    io.trans_queue_depth = 1;
    io.on_color_trans_done = callback;
    io.user_ctx = context;
    io.lcd_cmd_bits = 8;
    io.lcd_param_bits = 8;
    io.dc_levels.dc_idle_level = config_.dc_idle_high;
    io.dc_levels.dc_data_level = 1;
    esp_lcd_panel_io_handle_t handle = nullptr;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i80(bus_, &io, &handle));
    return handle;
}

I80Board::~I80Board() {
    ReleasePanel();
    if (bus_) esp_lcd_del_i80_bus(bus_);
}
