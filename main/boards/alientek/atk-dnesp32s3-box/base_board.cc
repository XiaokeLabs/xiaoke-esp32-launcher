#include "voice/audio.hpp"
#include <cstring>
// 只链接本板的 i80/扩展器/输入。商店、网络、安装业务保持公共实现。
#include "i80_board.hpp"
#include "i2c_bus.hpp"
#include "tca9555.hpp"
#include "board_config.h"
#include "esp_lcd_panel_ops.h"
#include "debounced_navigation.hpp"
#include <optional>
namespace {
const I80BoardConfig kConfig{
 .panel={
  .type=BOARD_TYPE_STR,
  .width=320,
  .height=240,
  .reset=-1,
  .backlight=-1,
  .offset_x=0,
  .offset_y=0,
  .mirror_x=true,
  .mirror_y=false,
  .swap_xy=true,
  .invert=true,
  .bgr=false,
  .backlight_active_low=false,
  .action=0,
  .up=-1,
  .down=-1,
  .back=-1,
  .vendor_config=nullptr,
  .apply_orientation=true,
  .direct_confirm=false,
 },
 .cs=1,
 .dc=2,
 .wr=42,
 .rd=41,
 .data={40, 39, 38, 12, 11, 10, 9, 46},
 .clock_hz=10000000,
 .dc_idle_high=false,
};
}
class HardwareBoard final : public I80Board {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.use_mclk = false;
    c.sda = 48;
    c.scl = 45;
    c.mclk = -1;
    c.bclk = 21;
    c.ws = 13;
    c.dout = 14;
    c.din = 47;
    c.pa = -1;
    if (!codec_present_) {c.codec=VoiceAudioConfig::Codec::I2sDuplex;}
    return true;
  }

 HardwareBoard() : I80Board(kConfig, esp_lcd_new_panel_st7789) {}
protected:
 void InitializePower() override {
  Tca9555 io(bus_.Get(), 0x20);
  // 锁定上游 XL9555 的最终输出集合及上电高电平，保留其它输入脚。
  io.Outputs(0x01e4, 0x01e4);
  io.Inputs(0xfe1b);
  codec_present_=i2c_master_probe(bus_.Get(),0x18,100)==ESP_OK;
 }
 void ConfigurePanel() override {
  const uint8_t madctl[] = {0x00}, colmod[] = {0x65};
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x36, madctl, sizeof(madctl)));
  ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(PanelIo(), 0x3a, colmod, sizeof(colmod)));
 }
private:
 bool codec_present_=false;
 BoardI2cBus bus_{48, 45};
};
DECLARE_BOARD(HardwareBoard)
