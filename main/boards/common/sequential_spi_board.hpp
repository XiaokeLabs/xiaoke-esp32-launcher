#pragma once
#include "touch_spi_board.hpp"
#include "framebuffer_transform.hpp"
#include "esp_heap_caps.h"
#include <algorithm>

// AXS15231B QSPI 等没有任意行寻址的面板必须从 y=0 连续写完整帧。
// 共用 SPI DMA/触控，旋转只使用 8 行临时缓冲，不复制原生 App 的 LVGL 刷新器。
class SequentialSpiBoard : public TouchSpiBoard {
public:
    SequentialSpiBoard(const SpiBoardConfig &screen, PanelFactory panel,
                       const TouchConfig &touch, TouchFactory factory,
                       FramebufferTransform transform)
        : TouchSpiBoard(screen, panel, touch, factory), physical_width_(screen.width),
          physical_height_(screen.height), transform_(transform) {}
    ~SequentialSpiBoard() override { heap_caps_free(rows_); }
    void Initialize() override {
        TouchSpiBoard::Initialize();
        if (NeedsTransform()) {
            rows_ = static_cast<uint16_t *>(heap_caps_malloc(size_t(physical_width_) * 8 * sizeof(uint16_t), MALLOC_CAP_8BIT));
            ESP_ERROR_CHECK(rows_ ? ESP_OK : ESP_ERR_NO_MEM);
        }
    }
    int DisplayWidth() const override { return transform_.Width(physical_width_, physical_height_); }
    int DisplayHeight() const override { return transform_.Height(physical_width_, physical_height_); }
    bool SupportsPartialFlush() const override { return false; }
    void FlushDisplay(const uint16_t *pixels) override {
        ESP_ERROR_CHECK(pixels && (!NeedsTransform() || rows_) ? ESP_OK : ESP_ERR_INVALID_STATE);
        for (int y = 0; y < physical_height_; y += 8) {
            const int count = std::min(8, physical_height_ - y);
            const uint16_t *stripe = pixels + size_t(y) * physical_width_;
            if (NeedsTransform()) {
                transform_.CopyRows(rows_, pixels, physical_width_, physical_height_, y, count);
                stripe = rows_;
            }
            // 显式调用公共条带传输，每条 DMA 完成后才复用转换缓冲。
            PanelBoard::FlushDisplayRows(stripe, y, count);
        }
    }
    void FlushDisplayRows(const uint16_t *, int, int) override {
        // 不接受外部任意脏矩形；否则 RAMWRC 会把数据写进上一帧的游标位置。
        ESP_ERROR_CHECK(ESP_ERR_NOT_SUPPORTED);
    }
private:
    bool NeedsTransform() const { return transform_.swap_xy || transform_.mirror_x || transform_.mirror_y; }
    int physical_width_, physical_height_;
    FramebufferTransform transform_;
    uint16_t *rows_ = nullptr;
};
