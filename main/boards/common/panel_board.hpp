#pragma once

#include "board.h"
#include "navigation_input.hpp"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// Base 内部的显示能力；独立 App 不链接此接口。总线引脚不放在公共配置中。
struct PanelBoardConfig {
    const char *type;
    int width, height, reset, backlight, offset_x, offset_y;
    bool mirror_x, mirror_y, swap_xy, invert, bgr, backlight_active_low;
    int action, up, down, back;
    const void *vendor_config;
    bool apply_orientation;
    // 上/下来自扩展器等外设时，GPIO 确认键仍使用单击确认。
    bool direct_confirm = false;
    int primary_alias = -1;
    // Some panels own inversion entirely through their initialization table.
    bool apply_inversion = true;
};

// SPI/QSPI/i80 共用屏幕生命周期、有限大小的内部 DMA 缓冲和输入语义。
// 每个传输结束前不复用缓冲；不直接把任意 PSRAM framebuffer 交给 DMA。
class PanelBoard : public Board {
public:
    using PanelFactory = esp_err_t (*)(esp_lcd_panel_io_handle_t,
                                     const esp_lcd_panel_dev_config_t *, esp_lcd_panel_handle_t *);
    PanelBoard(const PanelBoardConfig &config, PanelFactory factory)
        : config_(config), factory_(factory),
          input_(config.action, config.up, config.down, false, config.back,
                 config.direct_confirm, config.primary_alias) {}
    PanelBoard(const PanelBoard &) = delete;
    PanelBoard &operator=(const PanelBoard &) = delete;
    ~PanelBoard() override;
    void Initialize() override;
    const char *name() const override { return XIAOKE_BOARD_NAME; }
    const char *type() const override { return config_.type; }
    int DisplayWidth() const override { return config_.width; }
    int DisplayHeight() const override { return config_.height; }
    const char *NavigationHint() const override {
        return input_.Hint();
    }
    bool ButtonRead(BoardButton b) override { return input_.Read(b); }
    uint8_t PrimaryButtonSource() const override { return input_.PrimarySource(); }
    bool ButtonPressed(BoardButton b) override { return input_.Pressed(b); }
    bool ButtonLongPress(BoardButton b, uint32_t ms) override { return input_.LongPress(b, ms); }
    void FlushDisplay(const uint16_t *pixels) override;
    bool SupportsPartialFlush() const override { return true; }
    void FlushDisplayRows(const uint16_t *pixels, int y, int rows) override;
protected:
    virtual void InitializePower() {}
    virtual void InitializeInputs() {}
    virtual void PreparePanelInit() {}
    virtual void ConfigurePanel() {}
    virtual const void *PanelVendorConfig() const { return config_.vendor_config; }
    virtual esp_lcd_panel_io_handle_t InitializeTransport(
        size_t max_transfer_bytes, esp_lcd_panel_io_color_trans_done_cb_t callback, void *context) = 0;
    // 总线子类必须先释放 panel/IO，再释放总线；重复调用安全。
    void ReleasePanel();
    esp_lcd_panel_io_handle_t PanelIo() const { return io_; }
    esp_lcd_panel_handle_t Panel() const { return panel_; }
    static void SetOutput(int pin, bool high);
private:
    PanelBoardConfig config_;
    PanelFactory factory_;
    NavigationInput input_;
    esp_lcd_panel_io_handle_t io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    uint16_t *stripe_ = nullptr;
    StaticSemaphore_t done_storage_{};
    SemaphoreHandle_t done_ = nullptr;
};
