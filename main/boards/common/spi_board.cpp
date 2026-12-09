#include "spi_board.hpp"

esp_lcd_panel_io_handle_t SpiBoard::InitializeTransport(
    size_t max_transfer_bytes, esp_lcd_panel_io_color_trans_done_cb_t callback, void *context) {
    spi_bus_config_t bus{};
    bus.mosi_io_num = config_.mosi;
    bus.miso_io_num = -1;
    bus.sclk_io_num = config_.sclk;
    bus.quadwp_io_num = bus.quadhd_io_num = -1;
    if (config_.quad_mode) {
        bus.data1_io_num = config_.data1;
        bus.data2_io_num = config_.data2;
        bus.data3_io_num = config_.data3;
        bus.flags = SPICOMMON_BUSFLAG_QUAD;
    }
    bus.max_transfer_sz = max_transfer_bytes;
    ESP_ERROR_CHECK(spi_bus_initialize(config_.spi_host, &bus, SPI_DMA_CH_AUTO));
    bus_started_ = true;
    esp_lcd_panel_io_spi_config_t io{};
    io.cs_gpio_num = static_cast<gpio_num_t>(config_.cs);
    io.dc_gpio_num = static_cast<gpio_num_t>(config_.dc);
    io.spi_mode = config_.spi_mode;
    io.pclk_hz = config_.clock_hz;
    io.trans_queue_depth = config_.queue_depth;
    io.lcd_cmd_bits = config_.quad_mode ? 32 : 8;
    io.lcd_param_bits = 8;
    io.flags.sio_mode = config_.sio_mode;
    io.flags.quad_mode = config_.quad_mode;
    io.user_ctx = context;
    io.on_color_trans_done = callback;
    ProbePanel(io);
    esp_lcd_panel_io_handle_t handle = nullptr;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(config_.spi_host, &io, &handle));
    return handle;
}

SpiBoard::~SpiBoard() {
    ReleasePanel();
    if (bus_started_) spi_bus_free(config_.spi_host);
}
