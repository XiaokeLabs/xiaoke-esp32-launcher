#pragma once

#include "touch_spi_board.hpp"
#include "esp_lcd_st77916.h"
#include "esp_log.h"

// 同一型号的两批屏幕共用 QSPI 传输，但需要不同的厂商初始化表。
// 表和引脚仍由各板目录提供；公共层只负责有限时的探测及 IO 所有权。
class St77916RevisionBoard : public TouchSpiBoard {
public:
    St77916RevisionBoard(const SpiBoardConfig &config,
                         const st77916_lcd_init_cmd_t *revision1, uint16_t count1,
                         const st77916_lcd_init_cmd_t *revision2, uint16_t count2,
                         const TouchConfig &touch, TouchFactory factory, i2c_port_num_t port = I2C_NUM_0)
        : TouchSpiBoard(config, esp_lcd_new_panel_st77916, touch, factory, port),
          revision1_(revision1), revision2_(revision2), count1_(count1), count2_(count2) {
        vendor_.flags.use_qspi_interface = 1;
    }
    bool RoundDisplay() const override { return true; }
protected:
    void ProbePanel(const esp_lcd_panel_io_spi_config_t &permanent) override {
        auto slow = permanent;
        slow.pclk_hz = 3000000;
        slow.on_color_trans_done = nullptr;
        slow.user_ctx = nullptr;
        esp_lcd_panel_io_handle_t io = nullptr;
        esp_err_t result = esp_lcd_new_panel_io_spi(SpiHost(), &slow, &io);
        uint8_t id[4]{};
        if (result == ESP_OK) {
            result = esp_lcd_panel_io_rx_param(io, 0x03000400, id, sizeof(id));
            // 无论读取成功与否，都先释放低速 IO，再由 SpiBoard 创建高速 IO。
            ESP_ERROR_CHECK(esp_lcd_panel_io_del(io));
        }
        const bool revision2 = result == ESP_OK && id[0] == 0 && id[1] == 2 &&
                               id[2] == 0x7f && id[3] == 0x7f;
        const bool revision1 = result == ESP_OK && id[0] == 0 && id[1] == 0x7f &&
                               id[2] == 0x7f && id[3] == 0x7f;
        if (!revision1 && !revision2) {
            ESP_LOGW("st77916_probe", "Unknown/unreadable panel ID (%s); using revision 1", esp_err_to_name(result));
        }
        vendor_.init_cmds = revision2 ? revision2_ : revision1_;
        vendor_.init_cmds_size = revision2 ? count2_ : count1_;
        ESP_LOGI("st77916_probe", "Selected panel revision %d", revision2 ? 2 : 1);
    }
    const void *PanelVendorConfig() const override { return &vendor_; }
private:
    const st77916_lcd_init_cmd_t *revision1_, *revision2_;
    uint16_t count1_, count2_;
    st77916_vendor_config_t vendor_{};
};
