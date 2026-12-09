#include "voice/audio.hpp"
#include <cstring>
#include "i2c_registry.hpp"
// 锁定上游的硬件参数；仅保留 Base 显示、输入和供电。实机验收尚未完成。
#include "spi_board.hpp"
#include "ml307_board.hpp"
#include "i2c_registers.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "zhengchen-cam-ml307",
    .width = 320,
    .height = 240,
    .mosi = 40,
    .sclk = 41,
    .cs = -1,
    .dc = 39,
    .reset = -1,
    .backlight = 42,
    .spi_mode = 0,
    .clock_hz = 80000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = true,
    .mirror_y = false,
    .swap_xy = true,
    .invert = true,
    .bgr = false,
    .backlight_active_low = true,
    .action = 0,
    .up = 3,
    .down = 46,
};
}
class HardwareBoard final : public Ml307Board<SpiBoard> {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 1;
    c.scl = 2;
    c.mclk = 38;
    c.bclk = 14;
    c.ws = 13;
    c.dout = 45;
    c.din = 12;
    c.pa = -1;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    c.switches[0] = {1, 2, 25, 1, 2, 2, 0, true};
    return true;
  }

    HardwareBoard() : Ml307Board(43, 44, -1, kConfig, esp_lcd_new_panel_st7789) {}
public:
    ~HardwareBoard() override { if (bus_) base_i2c::Delete(bus_); }
protected:
    void InitializePower() override {
        i2c_master_bus_config_t config{};
        config.i2c_port = I2C_NUM_0;
        config.sda_io_num = GPIO_NUM_1;
        config.scl_io_num = GPIO_NUM_2;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = true;
        ESP_ERROR_CHECK(base_i2c::Create(&config, &bus_));
        I2cRegisters io(bus_, 0x19);
        // PCA9557：bit0 为 LCD 控制，保持上游初始化电平；
        // bit1 PA 低电平关闭，bit2 摄像头电源高电平关闭。
        io.Write(0x01, 0x04);
        io.Write(0x03, 0xf8);
    }
private:
    i2c_master_bus_handle_t bus_ = nullptr;
};
DECLARE_BOARD(HardwareBoard)
