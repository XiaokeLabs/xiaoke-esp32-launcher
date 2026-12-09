#include "voice_power.hpp"
#include "i2c_bus.hpp"
#include "voice/audio.hpp"
#include <cstring>
#include "i2c_registry.hpp"
// M5Stack AtomS3R + Echo Base 的纯 Base 适配。
// Echo 音频编解码器属于 xiaozhi App；Core 只初始化屏幕、背光和退出键。
#include "spi_board.hpp"
#include "esp_lcd_gc9a01.h"
#include "driver/i2c_master.h"
#include "esp_check.h"

namespace {
constexpr gpio_num_t kBacklightSda = GPIO_NUM_45;
constexpr gpio_num_t kBacklightScl = GPIO_NUM_0;
constexpr uint8_t kBacklightAddress = 0x30;

// GC9107 在 AtomS3R 面板上的厂商初始化序列，数据全部位于只读 Flash。
static const gc9a01_lcd_init_cmd_t kGc9107Init[] = {
    {0xfe, nullptr, 0, 0}, {0xef, nullptr, 0, 0},
    {0xb0, (const uint8_t[]){0xc0}, 1, 0}, {0xb2, (const uint8_t[]){0x2f}, 1, 0},
    {0xb3, (const uint8_t[]){0x03}, 1, 0}, {0xb6, (const uint8_t[]){0x19}, 1, 0},
    {0xb7, (const uint8_t[]){0x01}, 1, 0}, {0xac, (const uint8_t[]){0xcb}, 1, 0},
    {0xab, (const uint8_t[]){0x0e}, 1, 0}, {0xb4, (const uint8_t[]){0x04}, 1, 0},
    {0xa8, (const uint8_t[]){0x19}, 1, 0}, {0xb8, (const uint8_t[]){0x08}, 1, 0},
    {0xe8, (const uint8_t[]){0x24}, 1, 0}, {0xe9, (const uint8_t[]){0x48}, 1, 0},
    {0xea, (const uint8_t[]){0x22}, 1, 0}, {0xc6, (const uint8_t[]){0x30}, 1, 0},
    {0xc7, (const uint8_t[]){0x18}, 1, 0},
};
static const gc9a01_vendor_config_t kPanelVendor = {
    .init_cmds = kGc9107Init,
    .init_cmds_size = sizeof(kGc9107Init) / sizeof(kGc9107Init[0]),
};

const SpiBoardConfig kConfig{
    .type = "atoms3r-echo-pyramid", .width = 128, .height = 128,
    .mosi = 21, .sclk = 15, .cs = 14, .dc = 42, .reset = 48, .backlight = -1,
    .spi_mode = 0, .clock_hz = 40000000, .offset_x = 0, .offset_y = 0,
    .mirror_x = true, .mirror_y = true, .swap_xy = false, .invert = false,
    .bgr = true, .backlight_active_low = false, .action = 41, .up = -1, .down = -1,
    .sio_mode = false, .back = -1, .vendor_config = &kPanelVendor,
};
}

class AtomS3rEchoBaseBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 38;
    c.scl = 39;
    c.mclk = -1;
    c.bclk = 6;
    c.ws = 8;
    c.dout = 7;
    c.din = 5;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 2;
    c.mic_selected = 5;
    c.use_mclk = true;
    c.input_gain = 30;
    c.i2c_port = 1;
    c.context=const_cast<AtomS3rEchoBaseBoard*>(this);
    c.power=[](void *context,bool enabled){
      auto *board=static_cast<AtomS3rEchoBaseBoard*>(context);
      return PyramidVoicePower(board->audio_bus_.Get(),enabled);
    };
    c.speaker=[](void *context,bool enabled){
      auto *board=static_cast<AtomS3rEchoBaseBoard*>(context);
      VoiceRegisters amp(board->audio_bus_.Get(),0x5b);
      return amp.Update(1,8,enabled ? 8 : 0);
    };
    return true;
  }

    AtomS3rEchoBaseBoard() : SpiBoard(kConfig, esp_lcd_new_panel_gc9a01) {}
    ~AtomS3rEchoBaseBoard() override {
        if (backlight_device_) (void)i2c_master_bus_rm_device(backlight_device_);
        if (backlight_bus_) (void)base_i2c::Delete(backlight_bus_);
    }

protected:
    void InitializePower() override {
        i2c_master_bus_config_t bus_config{};
        bus_config.i2c_port = I2C_NUM_0;
        bus_config.sda_io_num = kBacklightSda;
        bus_config.scl_io_num = kBacklightScl;
        bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
        bus_config.glitch_ignore_cnt = 7;
        bus_config.flags.enable_internal_pullup = 1;
        ESP_ERROR_CHECK(base_i2c::Create(&bus_config, &backlight_bus_));

        i2c_device_config_t device_config{};
        device_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        device_config.device_address = kBacklightAddress;
        device_config.scl_speed_hz = 400000;
        ESP_ERROR_CHECK(i2c_master_bus_add_device(backlight_bus_, &device_config, &backlight_device_));

        // LP5562：启用芯片、内部时钟并把 LED 输出切到 I2C PWM 寄存器。
        write_register(0x00, 0x40);
        write_register(0x08, 0x01);
        write_register(0x70, 0x00);
        write_register(0x08, 0x41);
        write_register(0x0e, 0xff); // Base 启动时使用 100% 背光
    }

private:
    void write_register(uint8_t reg, uint8_t value) {
        uint8_t packet[2] = {reg, value};
        ESP_ERROR_CHECK(i2c_master_transmit(backlight_device_, packet, sizeof(packet), 100));
    }

    BoardI2cBus audio_bus_{38,39,I2C_NUM_1};
    i2c_master_bus_handle_t backlight_bus_ = nullptr;
    i2c_master_dev_handle_t backlight_device_ = nullptr;
};

DECLARE_BOARD(AtomS3rEchoBaseBoard)
