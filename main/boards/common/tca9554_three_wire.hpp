#pragma once
#include "i2c_registers.hpp"

// TCA9554 的三线 9-bit 面板命令通道；仅用于启动，不传像素。
// 模式 0，MSB first，DC=0 命令/DC=1 参数，每字节独立 CS，匹配上游
// esp_lcd_panel_io_additions。方向/输出保留不相关位，无任务/动态缓冲。
class Tca9554ThreeWire {
public:
    Tca9554ThreeWire(i2c_master_bus_handle_t bus, uint8_t address, uint8_t cs, uint8_t clock, uint8_t data)
        : io_(bus, address), cs_(cs), clock_(clock), data_(data) {
        ESP_ERROR_CHECK(cs && clock && data && !(cs & clock) && !(cs & data) && !(clock & data) ? ESP_OK : ESP_ERR_INVALID_ARG);
        levels_ = (io_.Read(1) & ~(cs | clock | data)) | cs;
        io_.Write(1, levels_);
        io_.Update(3, cs | clock | data, 0);
    }
    ~Tca9554ThreeWire() {
        Set(cs_, true);
        // CS 保持高，其余两线回输入，保留扩展器其它输出状态。
        io_.Update(3, clock_ | data_, clock_ | data_);
    }
    void Send(bool parameter, uint8_t value) {
        Set(cs_, false);
        Set(clock_, false);
        const uint16_t word = (uint16_t(parameter) << 8) | value;
        for (int bit = 8; bit >= 0; --bit) {
            Set(data_, (word >> bit) & 1);
            Set(clock_, false);
            Set(clock_, true); // I2C 事务已提供充分的建立/保持时间。
        }
        Set(clock_, false);
        Set(data_, false);
        Set(cs_, true);
    }
private:
    void Set(uint8_t bit, bool high) {
        levels_ = high ? levels_ | bit : levels_ & ~bit;
        io_.Write(1, levels_);
    }
    I2cRegisters io_;
    uint8_t cs_, clock_, data_, levels_ = 0;
};
