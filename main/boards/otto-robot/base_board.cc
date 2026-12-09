#include "voice/audio.hpp"
#include <cstring>
// OTTO 同一上游变体包括摄像头/非摄像头两种 PCB。仅按原厂板型检测选择
// 显示接线，不初始化摄像头、音频、舵机或控制 WebSocket。
#include "spi_board.hpp"
#include "esp_rom_sys.h"
namespace {
bool camera_board = false;
SpiBoardConfig DetectDisplay() {
    // 上游判定：15/16 输入下拉，静置 5 ms，连续 8 次均高才是摄像头版。
    gpio_config_t detect{};
    detect.pin_bit_mask = (1ULL << 15) | (1ULL << 16);
    detect.mode = GPIO_MODE_INPUT;
    detect.pull_down_en = GPIO_PULLDOWN_ENABLE;
    ESP_ERROR_CHECK(gpio_config(&detect));
    esp_rom_delay_us(5000);
    bool camera = true;
    for (int i = 0; i < 8; ++i) {
        if (!gpio_get_level(GPIO_NUM_15) || !gpio_get_level(GPIO_NUM_16)) {
            camera = false;
            break;
        }
        if (i != 7) esp_rom_delay_us(1000);
    }
    camera_board = camera;
    return SpiBoardConfig{
        .type = "otto-robot",
        .width = 240, .height = 240,
        .mosi = camera ? 45 : 10,
        .sclk = camera ? 48 : 9,
        .cs = camera ? -1 : 12,
        .dc = camera ? 47 : 46,
        .reset = camera ? 1 : 11,
        .backlight = camera ? 38 : 3,
        .spi_mode = 3, .clock_hz = 40000000,
        .offset_x = 0, .offset_y = 0,
        .mirror_x = false, .mirror_y = false, .swap_xy = false,
        .invert = true, .bgr = false, .backlight_active_low = false,
        .action = 0, .up = -1, .down = -1,
    };
}
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 15;
    c.ws = 16;
    c.dout = 7;
    c.mic_bclk = 5;
    c.mic_ws = 4;
    c.din = 6;
    if (camera_board) {
      c.codec = VoiceAudioConfig::Codec::I2sDuplex;
      c.bclk=42;c.ws=40;c.dout=39;c.din=41;
    }
    return true;
  }

    HardwareBoard() : SpiBoard(DetectDisplay(), esp_lcd_new_panel_st7789) {}
};
DECLARE_BOARD(HardwareBoard)
