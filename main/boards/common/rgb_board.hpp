#pragma once

#include "board.h"
#include "navigation_input.hpp"
#include "i2c_bus.hpp"
#include "touch_input.hpp"
#include "framebuffer_transform.hpp"
#include "esp_lcd_panel_rgb.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// RGB 需要连续扫描，不能套用 SPI 的一次传输完成语义。具体时序和引脚
// 留在板目录；公共层只管理两个驱动帧缓冲与 bounce-buffer 边界交接。
class RgbBoard : public Board {
public:
    RgbBoard(const char *type, const esp_lcd_rgb_panel_config_t &screen,
             const TouchConfig &touch, TouchInput::Factory factory, int action = -1,
             FramebufferTransform transform = {})
        : type_(type), config_(screen), touch_config_(touch), touch_factory_(factory),
          input_(action), has_button_(action >= 0), transform_(transform), bus_(touch.sda, touch.scl) {}
    RgbBoard(const RgbBoard &) = delete;
    RgbBoard &operator=(const RgbBoard &) = delete;
    ~RgbBoard() override;
    void Initialize() override;
    const char *name() const override { return XIAOKE_BOARD_NAME; }
    const char *type() const override { return type_; }
    int DisplayWidth() const override { return transform_.Width(config_.timings.h_res, config_.timings.v_res); }
    int DisplayHeight() const override { return transform_.Height(config_.timings.h_res, config_.timings.v_res); }
    bool HasPointer() const override { return touch_.Available(); }
    bool ReadPointer(BoardPointer &point) override { return touch_.Read(point, DisplayWidth(), DisplayHeight()); }
    const char *PhysicalNavigationHint() const override { return input_.Hint(); }
    const char *NavigationHint() const override { return HasPointer() ? "Tap: open; swipe: choose; swipe right: return" : input_.Hint(); }
    bool ButtonRead(BoardButton b) override { return input_.Read(b); }
    bool ButtonPressed(BoardButton b) override { return input_.Pressed(b); }
    bool ButtonLongPress(BoardButton b, uint32_t ms) override { return input_.LongPress(b, ms); }
    void FlushDisplay(const uint16_t *pixels) override;
protected:
    virtual void InitializePower() {}
    virtual void EnableBacklight() {}
    virtual void ConfigureTouch(esp_lcd_touch_config_t &, uint8_t) {}
    i2c_master_bus_handle_t I2cBus() { return bus_.Get(); }
    // 后续带控制通道的 RGB 面板在此创建自己的面板，仍复用帧缓冲交接。
    virtual esp_err_t CreatePanel(const esp_lcd_rgb_panel_config_t &config, esp_lcd_panel_handle_t *panel) {
        return esp_lcd_new_rgb_panel(&config, panel);
    }
    static void SetOutput(int pin, bool level);
private:
    static bool FrameComplete(esp_lcd_panel_handle_t, const esp_lcd_rgb_panel_event_data_t *, void *context);
    const char *type_;
    esp_lcd_rgb_panel_config_t config_;
    TouchConfig touch_config_;
    TouchInput::Factory touch_factory_;
    NavigationInput input_;
    bool has_button_;
    FramebufferTransform transform_;
    BoardI2cBus bus_;
    TouchInput touch_;
    esp_lcd_panel_handle_t panel_ = nullptr;
    void *frames_[2]{};
    unsigned front_ = 0;
    StaticSemaphore_t boundary_storage_{};
    SemaphoreHandle_t boundary_ = nullptr;
};
