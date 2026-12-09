#include "voice/audio.hpp"
#include <cstring>
#include "i2c_registry.hpp"
// 锁定上游的硬件参数；仅保留 Base 显示、输入和供电。实机验收尚未完成。
#include "spi_board.hpp"
#include "i2c_registers.hpp"

namespace {
const SpiBoardConfig kConfig{
    .type = "m5stack-stick-s3",
    .width = 135,
    .height = 240,
    .mosi = 39,
    .sclk = 40,
    .cs = 41,
    .dc = 45,
    .reset = 21,
    .backlight = 38,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 52,
    .offset_y = 40,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 11,
    .up = -1,
    .down = 12,
};
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 47;
    c.scl = 48;
    c.mclk = 18;
    c.bclk = 17;
    c.ws = 15;
    c.dout = 14;
    c.din = 16;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = false;
    c.pa_inverted = false;
    c.switches[0] = {47, 48, 110, 6, 8, 8, 0, false};
    c.switches[1] = {47, 48, 110, 17, 8, 8, 0, true};
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st7789) {}
public:
    ~HardwareBoard() override { if (bus_) base_i2c::Delete(bus_); }
protected:
    void InitializePower() override {
        i2c_master_bus_config_t config{};
        config.i2c_port = I2C_NUM_0;
        config.sda_io_num = GPIO_NUM_47;
        config.scl_io_num = GPIO_NUM_48;
        config.clk_source = I2C_CLK_SRC_DEFAULT;
        config.glitch_ignore_cnt = 7;
        config.flags.enable_internal_pullup = true;
        ESP_ERROR_CHECK(base_i2c::Create(&config, &bus_));
        // PM1 的 I2C START 唤醒；第一次 NACK 可以是正常睡眠状态。
        (void)i2c_master_probe(bus_, 0x6e, 10);
        vTaskDelay(pdMS_TO_TICKS(10));
        if (i2c_master_probe(bus_, 0x6e, 100) != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(800));
            ESP_ERROR_CHECK(i2c_master_probe(bus_, 0x6e, 100));
        }
        I2cRegisters pm1(bus_, 0x6e);
        (void)pm1.Read(0x00); // 与上游相同，先读取身份确认通信。
        pm1.Update(0x09, 0x1f, 0x00); // 100 kHz，禁用总线自动睡眠。
        pm1.Update(0x06, 0x09, 0x01); // 充电使能、BOOST 关闭，其余供电位保留。
        pm1.Update(0x16, 0xf3, 0x00); // G0/G2/G3 选择 GPIO 功能。
        pm1.Update(0x14, 0xf3, 0x00); // G0 输入无上下拉；G2/G3 不使用内部拉电阻。
        pm1.Update(0x11, 0x0c, 0x04); // G2 LCD 电源高，G3 音频 PA 关闭。
        pm1.Update(0x13, 0x0c, 0x00); // G2/G3 推挽。
        pm1.Update(0x10, 0x0d, 0x0c); // G0 输入，G2/G3 输出。
        vTaskDelay(pdMS_TO_TICKS(100));
        pm1.Update(0x4a, 0x01, 0x00); // 保留上游双击电源键关机能力。
        vTaskDelay(pdMS_TO_TICKS(20));
    }
private:
    i2c_master_bus_handle_t bus_ = nullptr;
};
DECLARE_BOARD(HardwareBoard)
