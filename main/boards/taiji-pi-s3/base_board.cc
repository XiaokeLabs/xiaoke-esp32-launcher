#include "voice/audio.hpp"
#include <cstring>
// 太极派圆屏：与小智共用硬件事实，Base 不链接音频业务。
#include "touch_spi_board.hpp"
#include "esp_lcd_st77916.h"
#include "esp_lcd_touch_cst816s.h"
namespace {
#if XIAOKE_TAIJI_GLASS == 1
#include "init_std.hpp"
#else
#include "init_pdm.hpp"
#endif
const st77916_vendor_config_t kVendor = [] {
    st77916_vendor_config_t config{};
    config.init_cmds = kInit;
    config.init_cmds_size = sizeof(kInit) / sizeof(kInit[0]);
    config.flags.use_qspi_interface = 1;
    return config;
}();
const SpiBoardConfig kScreen{
    .type = "taiji-pi-s3",
    .width = 360,
    .height = 360,
    .mosi = 11,
    .sclk = 9,
    .cs = 10,
    .dc = -1,
    .reset = 47,
    .backlight = 15,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = true,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = -1,
    .up = -1,
    .down = -1,
    .vendor_config = &kVendor,
    .quad_mode = true,
    .data1 = 12,
    .data2 = 13,
    .data3 = 14,
};
const TouchConfig kTouch{
    .sda = 7,
    .scl = 8,
    .reset = 40,
    .interrupt = 41,
    .x_max = 360,
    .y_max = 360,
    .address = 21,
    .command_bits = 8,
    .clock_hz = 400000,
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
    c.bclk = 18;
    c.ws = 16;
    c.dout = 17;
    c.mic_bclk = 42;
    c.mic_ws = 45;
    c.din = 46;
    if (std::strcmp(XIAOKE_BOARD_NAME,"taiji-pi-s3-pdm")==0) {
      c.codec=VoiceAudioConfig::Codec::Pdm;c.raw_bits=16;c.tx_port=1;c.rx_port=0;
    }
    c.pa=48;
    return true;
  }

    HardwareBoard() : TouchSpiBoard(kScreen, esp_lcd_new_panel_st77916,
                                   kTouch, esp_lcd_touch_new_i2c_cst816s) {}
    bool RoundDisplay() const override { return true; }
protected:
    void InitializePower() override {
        SetOutput(48, false); // 低电平静音；Base 不启动音频任务。
    }
};
DECLARE_BOARD(HardwareBoard)
