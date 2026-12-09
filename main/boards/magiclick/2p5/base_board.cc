#include "voice/audio.hpp"
#include <cstring>
// Magiclick 2.5 在 GPIO3 读取板型电阻，同一精确变体可有两种屏幕。
// 识别方法及厂商初始化来自锁定上游；不引入聊天/音频/电池采样任务。
#include "spi_board.hpp"
#include "adc_input.hpp"
#include "esp_lcd_gc9a01.h"
namespace {
constexpr uint8_t kData0[] = {0x00};
constexpr uint8_t kData1[] = {0x00};
constexpr uint8_t kData2[] = {0xc0};
constexpr uint8_t kData3[] = {0x80};
constexpr uint8_t kData4[] = {0x27};
constexpr uint8_t kData5[] = {0x13};
constexpr uint8_t kData6[] = {0x19};
constexpr uint8_t kData7[] = {0x05};
constexpr uint8_t kData8[] = {0xc8};
constexpr uint8_t kData9[] = {0x0f};
constexpr uint8_t kData10[] = {0x05};
constexpr uint8_t kData11[] = {0x04};
constexpr uint8_t kData12[] = {0x08};
constexpr uint8_t kData13[] = {0x08};
constexpr uint8_t kData14[] = {0x02};
constexpr uint8_t kData15[] = {0x2A};
constexpr uint8_t kData16[] = {0x47};
constexpr uint8_t kData17[] = {0x5f};
constexpr uint8_t kData18[] = {0x21};
constexpr uint8_t kData19[] = {0x15};
constexpr uint8_t kData20[] = {0x1D, 0x38, 0x09, 0x4D, 0x92, 0x2F, 0x35, 0x52, 0x1E, 0x0C,
                0x04, 0x12, 0x14, 0x1f};
constexpr uint8_t kData21[] = {0x16, 0x40, 0x1C, 0x54, 0xA9, 0x2D, 0x2E, 0x56, 0x10, 0x0D,
                0x0C, 0x1A, 0x14, 0x1E};
constexpr uint8_t kData22[] = {0x00, 0x00, 0xFF};
constexpr uint8_t kData23[] = {0xFF, 0xFF};
const gc9a01_lcd_init_cmd_t kInit[] = {
    {0xfe, kData0, 0, 0},
    {0xef, kData1, 0, 0},
    {0xb0, kData2, 1, 0},
    {0xb1, kData3, 1, 0},
    {0xb2, kData4, 1, 0},
    {0xb3, kData5, 1, 0},
    {0xb6, kData6, 1, 0},
    {0xb7, kData7, 1, 0},
    {0xac, kData8, 1, 0},
    {0xab, kData9, 1, 0},
    {0x3a, kData10, 1, 0},
    {0xb4, kData11, 1, 0},
    {0xa8, kData12, 1, 0},
    {0xb8, kData13, 1, 0},
    {0xea, kData14, 1, 0},
    {0xe8, kData15, 1, 0},
    {0xe9, kData16, 1, 0},
    {0xe7, kData17, 1, 0},
    {0xc6, kData18, 1, 0},
    {0xc7, kData19, 1, 0},
    {0xf0, kData20, 14, 0},
    {0xf1, kData21, 14, 0},
    {0xf4, kData22, 3, 0},
    {0xba, kData23, 2, 0},
};
const gc9a01_vendor_config_t kVendor{
    .init_cmds = kInit,
    .init_cmds_size = sizeof(kInit) / sizeof(kInit[0]),
};
struct DisplayChoice { SpiBoardConfig config; PanelBoard::PanelFactory factory; };
DisplayChoice DetectDisplay() {
    // 与上游相同：10 次 12-bit 原始值平均，再按名义 3.3V 比例判断低电平板型。
    // 这不是电池电压测量，不伪称校准后的毫伏。未知/采样失败确定地选 ST7735。
    AdcInput adc(3);
    int raw = 0;
    const bool gc9107 = adc.ReadAverage(raw, 10) && (raw * 3300 / 4095 < 100);
    return {SpiBoardConfig{
        .type = "magiclick-2p5",
        .width = 128, .height = 128,
        .mosi = 16, .sclk = 15, .cs = 14, .dc = 18, .reset = 17, .backlight = 13,
        .spi_mode = 0, .clock_hz = 20000000,
        .offset_x = gc9107 ? 0 : 2, .offset_y = gc9107 ? 0 : 3,
        .mirror_x = !gc9107, .mirror_y = !gc9107, .swap_xy = false,
        .invert = !gc9107, .bgr = !gc9107, .backlight_active_low = true,
        .action = 21, .up = 0, .down = 47,
        .vendor_config = gc9107 ? &kVendor : nullptr,
    }, gc9107 ? esp_lcd_new_panel_gc9a01 : esp_lcd_new_panel_st7789};
}
}
class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 5;
    c.scl = 6;
    c.mclk = 8;
    c.bclk = 9;
    c.ws = 11;
    c.dout = 12;
    c.din = 10;
    c.pa = 4;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : HardwareBoard(DetectDisplay()) {}
protected:
    void InitializePower() override {
        SetOutput(40, false); // Base Wi-Fi 路径不用 ML307。
        SetOutput(4, false);  // 音频功放关闭。
        SetOutput(39, true);  // 低有效 LED 电源关闭，不运行聊天灯效。
    }
private:
    explicit HardwareBoard(const DisplayChoice &choice) : SpiBoard(choice.config, choice.factory) {}
};
DECLARE_BOARD(HardwareBoard)
