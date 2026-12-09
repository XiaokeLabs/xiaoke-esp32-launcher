#include "voice/audio.hpp"
#include <cstring>
// Yunliao S3：只移植 Base 必需的显示、按键和供电；不启动聊天外设。
#include "spi_board.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "yunliao-s3",
    .width = 320,
    .height = 240,
    .mosi = 40,
    .sclk = 42,
    .cs = -1,
    .dc = 41,
    .reset = 45,
    .backlight = 46,
    .spi_mode = 3,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 2,
    .up = -1,
    .down = -1,
};
}
class YunliaoBaseBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8388;
    c.sda = 18;
    c.scl = 21;
    c.mclk = 14;
    c.bclk = 13;
    c.ws = 11;
    c.dout = 12;
    c.din = 10;
    c.pa = 17;
    c.address = 32;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    YunliaoBaseBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
protected:
    void InitializePower() override {
        // 与上游 power_manager 的电平保持一致；先配置再输出，保持 5V 升压。
        // 当前 Base 走原生 Wi-Fi，关闭 ML307 的供电/使能及功放。
        SetOutput(5, false);
        SetOutput(6, false);
        SetOutput(17, false);
        SetOutput(3, true);
    }
};
DECLARE_BOARD(YunliaoBaseBoard)
