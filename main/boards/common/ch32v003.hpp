#pragma once

#include "i2c_registers.hpp"

// 微雪 CH32V003 扩展器的 Base 所需子集：输出、复位与背光 PWM。
// 寄存器来自锁定上游 waveshare/custom_io_expander_ch32v003 2.0.0。
// 注意它与 TCA9554 不同：方向位 1 表示输出，不能套用 TCA 的寄存器表。
// 不引入摄像头、音频、ADC 轮询或额外任务。对象只由 UI/初始化任务访问。
class Ch32v003 {
public:
    explicit Ch32v003(i2c_master_bus_handle_t bus, bool brightness_active_low = true)
        : registers_(bus, 0x24), brightness_active_low_(brightness_active_low) {}
    void ConfigureOutputs(uint8_t mask, uint8_t levels) {
        outputs_ = mask;
        levels_ = levels & outputs_;
        // 先预置电平，再启用输出，避免电源脚产生不必要的低脉冲。
        registers_.Write(0x03, levels_);
        registers_.Write(0x02, outputs_);
    }
    void Set(uint8_t mask, bool high) {
        ESP_ERROR_CHECK((mask & ~outputs_) == 0 ? ESP_OK : ESP_ERR_INVALID_ARG);
        registers_.Update(0x03, mask, high ? mask : 0);
    }
    void SetBrightness(uint8_t percent) {
        ESP_ERROR_CHECK(percent <= 100 ? ESP_OK : ESP_ERR_INVALID_ARG);
        // 不同模组背光极性不同，必须由板级配置，不能只看扩展器型号。
        registers_.Write(0x05, (brightness_active_low_ ? 100 - percent : percent) * 255 / 100);
    }
private:
    I2cRegisters registers_;
    uint8_t outputs_ = 0;
    uint8_t levels_ = 0;
    bool brightness_active_low_;
};
