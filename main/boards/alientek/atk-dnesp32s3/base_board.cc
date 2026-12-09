#include "voice/audio.hpp"
#include <cstring>
#include "i2c_registry.hpp"
// 只移植本板显示、原生输入与供电；不启动聊天、音频、摄像或动作控制。
#include "spi_board.hpp"
#include "i2c_registers.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "atk-dnesp32s3",
    .width = 320,
    .height = 240,
    .mosi = 11,
    .sclk = 12,
    .cs = 21,
    .dc = 40,
    .reset = -1,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 20000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = true,
    .action = 0,
    .up = -1,
    .down = -1,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8388;
    c.sda = 41;
    c.scl = 42;
    c.mclk = 3;
    c.bclk = 46;
    c.ws = 9;
    c.dout = 10;
    c.din = 14;
    c.pa = -1;
    c.address = 32;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
protected:
    void InitializePower() override {
        // XL9555 的 LCD reset/backlight 不在 ESP GPIO 上；只设置显示相关输出。
        i2c_master_bus_config_t config{};
        config.i2c_port = I2C_NUM_0;
        config.sda_io_num = GPIO_NUM_41;
        config.scl_io_num = GPIO_NUM_42;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = true;
        i2c_master_bus_handle_t bus = nullptr;
        ESP_ERROR_CHECK(base_i2c::Create(&config, &bus));
        {
            I2cRegisters io(bus, 0x20);
            io.Write(0x06, 0x03);
            io.Write(0x07, 0xf0);
            io.Update(0x03, 0x01, 0x01);
            io.Update(0x02, 0x04, 0);
        }
        ESP_ERROR_CHECK(base_i2c::Delete(bus));
    }
};
DECLARE_BOARD(HardwareBoard)
