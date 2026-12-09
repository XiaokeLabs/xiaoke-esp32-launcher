#pragma once
#include "spi_board.hpp"
#include "i2c_bus.hpp"
#include "esp_log.h"

// 部分 ST77922 模组附带 0x55 地址、16 位寄存器的触控控制器。
// 这是触控协议复用，尺寸、引脚和面板厂商初始化表仍由板目录传入。
class St77922TouchBoard : public SpiBoard {
public:
    St77922TouchBoard(const SpiBoardConfig &screen, PanelFactory panel,
                     int sda, int scl, int reset)
        : SpiBoard(screen, panel), bus_(sda, scl), reset_(reset) {}
    ~St77922TouchBoard() override {
        if (device_) i2c_master_bus_rm_device(device_);
    }
    bool HasPointer() const override { return device_ != nullptr; }
    const char *PhysicalNavigationHint() const override { return SpiBoard::NavigationHint(); }
    const char *NavigationHint() const override {
        return HasPointer() ? "Tap: open; swipe: choose; swipe right: return" : SpiBoard::NavigationHint();
    }
    bool ReadPointer(BoardPointer &point) override {
        if (!device_) return false;
        uint8_t info = 0;
        if (!Read(0x0010, &info, 1)) return false;
        point.down = false;
        if (!(info & 0x08)) return true;
        // 固定上界缓冲，不根据 I2C 返回的点数分配内存或越界读取。
        uint8_t data[7 * 5]{};
        if (!Read(0x0014, data, 7 * points_)) return false;
        for (unsigned i = 0; i < points_; ++i) {
            const uint8_t *p = data + i * 7;
            if (!(p[0] & 0x80)) continue;
            const int x = ((p[0] & 0x3f) << 8) | p[1];
            const int y = ((p[2] & 0x3f) << 8) | p[3];
            if (x >= DisplayWidth() || y >= DisplayHeight()) return false;
            point = {x, y, true};
            break;
        }
        return true;
    }
protected:
    void InitializeInputs() override {
        SetOutput(reset_, false);
        vTaskDelay(pdMS_TO_TICKS(10));
        SetOutput(reset_, true);
        vTaskDelay(pdMS_TO_TICKS(100));
        i2c_device_config_t config{};
        config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        config.device_address = 0x55;
        config.scl_speed_hz = 400000;
        ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_.Get(), &config, &device_));
        uint8_t count = 0;
        if (!Read(0x0009, &count, 1)) {
            ESP_LOGW("st77922_touch", "Touch unavailable; use physical controls");
            i2c_master_bus_rm_device(device_);
            device_ = nullptr;
            return;
        }
        if (count >= 1 && count <= 5) points_ = count;
    }
private:
    bool Read(uint16_t reg, uint8_t *bytes, size_t size) {
        const uint8_t address[] = {uint8_t(reg >> 8), uint8_t(reg)};
        return i2c_master_transmit_receive(device_, address, 2, bytes, size, 100) == ESP_OK;
    }
    BoardI2cBus bus_;
    int reset_;
    i2c_master_dev_handle_t device_ = nullptr;
    uint8_t points_ = 1;
};
