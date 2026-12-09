#pragma once

#include "panel_board.hpp"
#include "esp_lcd_io_i80.h"

struct I80BoardConfig {
    PanelBoardConfig panel;
    int cs, dc, wr, rd;
    int data[8];
    uint32_t clock_hz;
    bool dc_idle_high = false;
};

// ESP-IDF 原生 i80 总线；DMA 字节交换在 PanelBoard 完成，不再硬件交换一次。
class I80Board : public PanelBoard {
public:
    I80Board(const I80BoardConfig &config, PanelFactory factory)
        : PanelBoard(config.panel, factory), config_(config) {}
    ~I80Board() override;
protected:
    esp_lcd_panel_io_handle_t InitializeTransport(
        size_t max_transfer_bytes, esp_lcd_panel_io_color_trans_done_cb_t callback, void *context) override;
private:
    I80BoardConfig config_;
    esp_lcd_i80_bus_handle_t bus_ = nullptr;
};
