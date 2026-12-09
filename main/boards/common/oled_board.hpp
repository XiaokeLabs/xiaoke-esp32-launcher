#pragma once
#include "board.h"
#include "navigation_input.hpp"
#include "driver/i2c_master.h"
#include "esp_lcd_panel_vendor.h"
#include <array>

struct OledBoardConfig {
    const char *type;
    int width, height, sda, scl, reset;
    uint8_t address;
    bool mirror_x, mirror_y;
    int action, up, down, back;
    int primary_alias = -1;
};

class OledBoard : public Board {
public:
    explicit OledBoard(const OledBoardConfig &config)
        : config_(config), input_(config.action, config.up, config.down, false, config.back,
                                  false, config.primary_alias) {}
    ~OledBoard() override;
    void Initialize() override;
    const char *name() const override { return XIAOKE_BOARD_NAME; }
    const char *type() const override { return config_.type; }
    int DisplayWidth() const override { return config_.width; }
    int DisplayHeight() const override { return config_.height; }
    bool MonochromeDisplay() const override { return true; }
    const char *NavigationHint() const override { return input_.Hint(); }
    bool ButtonRead(BoardButton b) override { return input_.Read(b); }
    uint8_t PrimaryButtonSource() const override { return input_.PrimarySource(); }
    bool ButtonPressed(BoardButton b) override { return input_.Pressed(b); }
    bool ButtonLongPress(BoardButton b, uint32_t ms) override { return input_.LongPress(b, ms); }
    void FlushDisplay(const uint16_t *pixels) override;
protected:
    virtual void InitializePower() {}
private:
    OledBoardConfig config_;
    NavigationInput input_;
    i2c_master_bus_handle_t bus_ = nullptr;
    esp_lcd_panel_io_handle_t io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    std::array<uint8_t, 128 * 64 / 8> pixels_{};
};
