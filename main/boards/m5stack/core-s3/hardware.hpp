#include "voice/audio.hpp"
#include <cstring>
#pragma once

#include "touch_spi_board.hpp"
#include "i2c_registers.hpp"
#include "esp_lcd_ili9341.h"
#include "esp_lcd_touch_ft5x06.h"

// CoreS3 和 StackChan 的显示/供电是同一套硬件；复用板级组合，
// 不把厂商特有电压、扩展器位或外设业务放进通用 SPI/I2C 层。
namespace cores3_base {
const SpiBoardConfig kScreen{
    .type = BOARD_TYPE_STR,
    .width = 320,
    .height = 240,
    .mosi = 37,
    .sclk = 36,
    .cs = 3,
    .dc = 35,
    .reset = -1,
    .backlight = -1,
    .spi_mode = 2,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = true,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
};
const TouchConfig kTouch{
    .sda = 12,
    .scl = 11,
    .reset = -1,
    .interrupt = -1,
    .x_max = 320,
    .y_max = 240,
    .address = 56,
    .command_bits = 8,
    .clock_hz = 100000,
    .swap_xy = false,
    .mirror_x = false,
    .mirror_y = false,
};
}

class CoreS3BaseBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Aw88298;
    c.sda = 12;
    c.scl = 11;
    c.pa = -1;
    c.mclk = 0;
    c.bclk = 34;
    c.ws = 33;
    c.dout = 13;
    c.din = 14;
    c.address = 108;
    c.input_address = 128;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_slots = 4;
    c.mic_selected = 7;
    c.input_gain = 30;
    c.switches[0] = {12, 11, 88, 2, 4, 4, 0, false};
    return true;
  }

    CoreS3BaseBoard() : TouchSpiBoard(cores3_base::kScreen, esp_lcd_new_panel_ili9341,
                                    cores3_base::kTouch, esp_lcd_touch_new_i2c_ft5x06) {}
protected:
    void InitializePower() override {
        I2cRegisters power(I2cBus(), 0x34);
        // 上游 AXP2101 初始化序列。ALDO/BLDO 电压属于此板，不能推广给其他型号。
        power.Update(0x90, 0xb4, 0xb4);
        power.Write(0x99, 25);
        power.Write(0x97, 28);
        power.Write(0x69, 0x35);
        power.Write(0x30, 0x3f);
        power.Write(0x90, 0xbf);
        power.Write(0x94, 28);
        power.Write(0x95, 28);
        // 相当于上游 RestoreBrightness(100)，固定亮度不创建音频/休眠管理器。
        power.Write(0x99, (100 + 641) >> 5);

        I2cRegisters io(I2cBus(), 0x58);
        // 输出锁存先写，再配置方向。与上游的区别仅为 P0.2 保持低，
        // 将不用的 AW88298 功放维持复位，避免安装期间播放噪声。
        io.Write(0x02, 0x03);
        io.Write(0x03, 0x8f);
        io.Write(0x04, 0x18);
        io.Write(0x05, 0x0c);
        io.Write(0x11, 0x10); // AW9523 P0 推挽；不是 TCA9555 的寄存器布局。
        io.Write(0x12, 0xff);
        io.Write(0x13, 0xff);
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    void PreparePanelInit() override {
        I2cRegisters io(I2cBus(), 0x58);
        // LCD 的复位连在扩展器 P1.1，GPIO reset=-1 并不表示不需要复位。
        io.Write(0x03, 0x81);
        vTaskDelay(pdMS_TO_TICKS(20));
        io.Write(0x03, 0x83);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
};
