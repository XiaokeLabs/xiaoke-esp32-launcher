#include "voice/audio.hpp"
#include <cstring>
// 锁定上游的硬件参数；仅保留 Base 显示、输入和供电。实机验收尚未完成。
#include "touch_spi_board.hpp"
#include "esp_lcd_touch_cst816s.h"
#include "i2c_registers.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "lilygo-t-cameraplus-s3",
    .width = 240,
    .height = 240,
    .mosi = 35,
    .sclk = 36,
    .cs = 34,
    .dc = 45,
    .reset = 33,
    .backlight = 46,
    .spi_mode = 0,
    .clock_hz = 60000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = 17,
};
const TouchConfig kTouch{
    .sda = 1,
    .scl = 2,
    .reset = 48,
    .interrupt = 47,
    .x_max = 240,
    .y_max = 240,
    .address = 21,
    .command_bits = 8,
    .clock_hz = 100000,
    .swap_xy = false,
    .mirror_x = false,
    .mirror_y = false,
};
}
class HardwareBoard final : public TouchSpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.raw_bits = 16;
    c.tx_port = 1;
    c.rx_port = 0;
    c.raw_input_slots = 2;
    c.microphone_slot_mask = 3;
    c.speaker_slot_mask = 3;
    c.mic_bclk = 18;
    c.mic_ws = 39;
    c.din = 40;
    c.bclk = 41;
    c.ws = 42;
    c.dout = 38;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kConfig, esp_lcd_new_panel_st7789, kTouch, esp_lcd_touch_new_i2c_cst816s) {}
protected:
    void InitializePower() override {
        // SD 与 LCD 共用 SPI，先释放 SD 的片选，再初始化显示。
        SetOutput(21, true);
        I2cRegisters power(I2cBus(), 0x6a);
        power.Write(0x00, 0x08); // SY6970：禁用外部 ILIM。
        power.Write(0x02, 0xdd); // 保留上游电池测量配置。
        power.Write(0x07, 0x8d); // 关闭充电芯片周期喂狗，Base 不创建音频/相机任务。
    }
};
DECLARE_BOARD(HardwareBoard)
