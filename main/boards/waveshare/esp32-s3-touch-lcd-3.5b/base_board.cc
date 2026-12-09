#include "voice/audio.hpp"
#include <cstring>
// AXS15231B 的 QSPI 无任意行寻址；共用顺序整帧刷新与软件旋转。
#include "axs15231b_board.hpp"
#include "i2c_registers.hpp"
#include "axs15231b_init.hpp"
namespace {
const SpiBoardConfig kConfig{
 .type = "esp32-s3-touch-lcd-3.5b",
 .width = 320,
 .height = 480,
 .mosi = 1,
 .sclk = 5,
 .cs = 12,
 .dc = -1,
 .reset = -1,
 .backlight = 6,
 .spi_mode = 3,
 .clock_hz = 40000000,
 .offset_x = 0,
 .offset_y = 0,
 .mirror_x = false,
 .mirror_y = false,
 .swap_xy = false,
 .invert = false,
 .bgr = false,
 .backlight_active_low = false,
 .action = 0,
 .up = -1,
 .down = -1,
 .vendor_config = &s3_lcd35b::kVendor,
 .quad_mode=true,
 .data1=2, .data2=3, .data3=4,
};
const TouchConfig kTouch{
 .sda = 8,
 .scl = 7,
 .reset = -1,
 .interrupt = -1,
 .x_max = 320,
 .y_max = 480,
 .address = 59,
 .command_bits = 8,
 .clock_hz = 400000,
 .swap_xy = true,
 .mirror_x = true,
 .mirror_y = true,
};
}
class HardwareBoard final : public Axs15231bBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 8;
    c.scl = 7;
    c.mclk = 44;
    c.bclk = 13;
    c.ws = 15;
    c.dout = 16;
    c.din = 14;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    c.switches[0] = {8, 7, 32, 1, 128, 128, 0, true};
    return true;
  }

 HardwareBoard() : Axs15231bBoard(kConfig, kTouch, FramebufferTransform{true,true,false}) {}
protected:
 void InitializePower() override {
  // PMIC_ENABLE=0：不得套用其它微雪板的 AXP2101 供电配置。
  I2cRegisters io(I2cBus(), 0x20);
  io.Update(1, 0x83, 0x02); // LCD reset high，未用 EXIO0 与功放 EXIO7 低。
  io.Update(3, 0x83, 0);
  vTaskDelay(pdMS_TO_TICKS(100));
  io.Update(1, 0x02, 0); vTaskDelay(pdMS_TO_TICKS(100));
  io.Update(1, 0x02, 0x02); vTaskDelay(pdMS_TO_TICKS(120));
 }
};
DECLARE_BOARD(HardwareBoard)
