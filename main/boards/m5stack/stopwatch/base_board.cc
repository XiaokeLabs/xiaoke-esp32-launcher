#include "voice/audio.hpp"
#include <cstring>
// Stopwatch 的两枚物理侧键与圆屏。Base 不开启音频、马达或聊天业务。
#include "spi_board.hpp"
#include "i2c_bus.hpp"
#include "i2c_registers.hpp"
#include "co5300_init.hpp"
#include "power.hpp"
#include <initializer_list>
namespace {
const SpiBoardConfig kConfig{
    .type = "m5stack-stopwatch",
    .width = 466,
    .height = 466,
    .mosi = 41,
    .sclk = 40,
    .cs = 39,
    .dc = -1,
    .reset = -1,
    .backlight = -1,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 6,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    .invert = false,
    .bgr = false,
    .backlight_active_low = false,
    .action = 2,
    .up = -1,
    .down = 1,
    .vendor_config = &stopwatch_lcd::kVendor,
    .quad_mode = true,
    .data1 = 42, .data2 = 46, .data3 = 45,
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
    c.dout = 21;
    c.din = 16;
    c.pa = -1;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = false;
    c.pa_inverted = false;
    c.switches[0] = {47, 48, 79, 5, 4, 4, 0, false};
    c.switches[1] = {47, 48, 79, 6, 2, 2, 0, true};
    return true;
  }

 HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_co5300) {}
 bool RoundDisplay() const override { return true; }
 int DisplaySafeInset() const override { return 56; }
protected:
 void InitializePower() override {
  // 与 M5 驱动一致：START 唤醒后等待，通信失败有限重试，不创建轮询任务。
  const auto bus = bus_.Get();
  for (uint8_t address : {uint8_t(0x4f), uint8_t(0x6e)}) {
   (void)i2c_master_probe(bus, address, 10);
   vTaskDelay(pdMS_TO_TICKS(10));
   I2cRegisters device(bus, address);
   uint8_t version = 0;
   if (!device.TryRead(0, version)) {
    vTaskDelay(pdMS_TO_TICKS(800));
    (void)i2c_master_probe(bus, address, 10); vTaskDelay(pdMS_TO_TICKS(10));
    ESP_ERROR_CHECK(device.TryRead(0, version) ? ESP_OK : ESP_ERR_NOT_FOUND);
   }
  }
  I2cRegisters pmic(bus, 0x6e), io(bus, 0x4f);
  ConfigureStopwatchPower(pmic, io);
 }
private:
 BoardI2cBus bus_{47,48};
};
DECLARE_BOARD(HardwareBoard)
