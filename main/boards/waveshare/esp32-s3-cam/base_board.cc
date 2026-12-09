#include "voice/audio.hpp"
#include <cstring>
// 微雪 S3-CAM 四种屏幕只编译当前变体需要的控制器。
// 引脚、电源及扩展器复位取自锁定上游；Base 不初始化摄像头和音频。
#include "spi_board.hpp"
#include "i2c_bus.hpp"
#include "ch32v003.hpp"
#include <optional>
#if BASE_CAM_LARGE_PANEL
#include "esp_lcd_st7796.h"
#endif

namespace {
const SpiBoardConfig kConfig{
    .type = "esp32-s3-cam",
    .width = BASE_CAM_WIDTH,
    .height = BASE_CAM_HEIGHT,
    .mosi = 1,
    .sclk = 5,
    .cs = 6,
    .dc = 3,
    .reset = -1,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = bool(BASE_CAM_LARGE_PANEL),
    .mirror_y = false,
    .swap_xy = false,
    .invert = true,
    .bgr = bool(BASE_CAM_LARGE_PANEL),
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
};
#if BASE_CAM_LARGE_PANEL
constexpr auto kFactory = esp_lcd_new_panel_st7796;
#else
constexpr auto kFactory = esp_lcd_new_panel_st7789;
#endif
}

class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 8;
    c.scl = 7;
    c.mclk = 10;
    c.bclk = 11;
    c.ws = 12;
    c.dout = 14;
    c.din = 13;
    c.pa = -1;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_slot = 0;
    c.input_gain = 30;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, kFactory) {}
protected:
    void InitializePower() override {
        expander_.emplace(bus_.Get());
        expander_->SetBrightness(0);
        // EXIO0/1 为本板共享复位；EXIO4/6 必须保持上游的高电平。
        expander_->ConfigureOutputs(0x53, 0x53);
        vTaskDelay(pdMS_TO_TICKS(10));
        expander_->Set(0x03, false);
        vTaskDelay(pdMS_TO_TICKS(10));
        expander_->Set(0x03, true);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    void ConfigurePanel() override { expander_->SetBrightness(80); }
private:
    BoardI2cBus bus_{8, 7};
    // 声明顺序确保扩展器设备先销毁，再释放它依赖的 I2C 总线。
    std::optional<Ch32v003> expander_;
};

DECLARE_BOARD(HardwareBoard)
