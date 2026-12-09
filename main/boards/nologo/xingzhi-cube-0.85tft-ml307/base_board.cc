#include "voice/audio.hpp"
#include <cstring>
// 屏幕、按键及供电配置取自锁定小智上游 nologo/xingzhi-cube-0.85tft-ml307。
// Base 不链接音频、聊天或电机；仅编译本板实际使用的屏幕与输入驱动。
#include "spi_board.hpp"
#include "ml307_board.hpp"
#include "esp_lcd_nv3023.h"

namespace {
constexpr uint8_t kData0[] = {0xa5};
constexpr uint8_t kData1[] = {0x09};
constexpr uint8_t kData2[] = {0x65};
constexpr uint8_t kData3[] = {0x00};
constexpr uint8_t kData4[] = {0x00};
constexpr uint8_t kData5[] = {0x0f};
constexpr uint8_t kData6[] = {0x0f};
constexpr uint8_t kData7[] = {0x34};
constexpr uint8_t kData8[] = {0x30};
constexpr uint8_t kData9[] = {0x03};
constexpr uint8_t kData10[] = {0x04};
constexpr uint8_t kData11[] = {0x16};
constexpr uint8_t kData12[] = {0x0A};
constexpr uint8_t kData13[] = {0x27};
constexpr uint8_t kData14[] = {0x63};
constexpr uint8_t kData15[] = {0x81};
constexpr uint8_t kData16[] = {0x10};
constexpr uint8_t kData17[] = {0x00};
constexpr uint8_t kData18[] = {0x01};
constexpr uint8_t kData19[] = {0x09};
constexpr uint8_t kData20[] = {0x1D};
constexpr uint8_t kData21[] = {0x14};
constexpr uint8_t kData22[] = {0x0a};
constexpr uint8_t kData23[] = {0x11};
constexpr uint8_t kData24[] = {0x16};
constexpr uint8_t kData25[] = {0x38};
constexpr uint8_t kData26[] = {0x0B};
constexpr uint8_t kData27[] = {0x08};
constexpr uint8_t kData28[] = {0x3E};
constexpr uint8_t kData29[] = {0x07};
constexpr uint8_t kData30[] = {0x0D};
constexpr uint8_t kData31[] = {0x16};
constexpr uint8_t kData32[] = {0x0F};
constexpr uint8_t kData33[] = {0x14};
constexpr uint8_t kData34[] = {0x05};
constexpr uint8_t kData35[] = {0x04};
constexpr uint8_t kData36[] = {0x28};
constexpr uint8_t kData37[] = {0x0c};
constexpr uint8_t kData38[] = {0x11};
constexpr uint8_t kData39[] = {0x0b};
constexpr uint8_t kData40[] = {0x23};
constexpr uint8_t kData41[] = {0x45};
constexpr uint8_t kData42[] = {0x07};
constexpr uint8_t kData43[] = {0x0a};
constexpr uint8_t kData44[] = {0x3b};
constexpr uint8_t kData45[] = {0x0d};
constexpr uint8_t kData46[] = {0x18};
constexpr uint8_t kData47[] = {0x14};
constexpr uint8_t kData48[] = {0x0F};
constexpr uint8_t kData49[] = {0x19};
constexpr uint8_t kData50[] = {0x08};
constexpr uint8_t kData51[] = {0x00};
const nv3023_lcd_init_cmd_t kInit[] = {
    {0xff, kData0, 1, 0},
    {0x3E, kData1, 1, 0},
    {0x3A, kData2, 1, 0},
    {0x82, kData3, 1, 0},
    {0x98, kData4, 1, 0},
    {0x63, kData5, 1, 0},
    {0x64, kData6, 1, 0},
    {0xB4, kData7, 1, 0},
    {0xB5, kData8, 1, 0},
    {0x83, kData9, 1, 0},
    {0x86, kData10, 1, 0},
    {0x87, kData11, 1, 0},
    {0x88, kData12, 1, 0},
    {0x89, kData13, 1, 0},
    {0x93, kData14, 1, 0},
    {0x96, kData15, 1, 0},
    {0xC3, kData16, 1, 0},
    {0xE6, kData17, 1, 0},
    {0x99, kData18, 1, 0},
    {0x70, kData19, 1, 0},
    {0x71, kData20, 1, 0},
    {0x72, kData21, 1, 0},
    {0x73, kData22, 1, 0},
    {0x74, kData23, 1, 0},
    {0x75, kData24, 1, 0},
    {0x76, kData25, 1, 0},
    {0x77, kData26, 1, 0},
    {0x78, kData27, 1, 0},
    {0x79, kData28, 1, 0},
    {0x7a, kData29, 1, 0},
    {0x7b, kData30, 1, 0},
    {0x7c, kData31, 1, 0},
    {0x7d, kData32, 1, 0},
    {0x7e, kData33, 1, 0},
    {0x7f, kData34, 1, 0},
    {0xa0, kData35, 1, 0},
    {0xa1, kData36, 1, 0},
    {0xa2, kData37, 1, 0},
    {0xa3, kData38, 1, 0},
    {0xa4, kData39, 1, 0},
    {0xa5, kData40, 1, 0},
    {0xa6, kData41, 1, 0},
    {0xa7, kData42, 1, 0},
    {0xa8, kData43, 1, 0},
    {0xa9, kData44, 1, 0},
    {0xaa, kData45, 1, 0},
    {0xab, kData46, 1, 0},
    {0xac, kData47, 1, 0},
    {0xad, kData48, 1, 0},
    {0xae, kData49, 1, 0},
    {0xaf, kData50, 1, 0},
    {0xff, kData51, 1, 0},
    {0x11, nullptr, 0, 120},
    {0x29, nullptr, 0, 10},
};
const nv3023_vendor_config_t kVendor{.init_cmds = kInit, .init_cmds_size = sizeof(kInit) / sizeof(kInit[0])};
const SpiBoardConfig kConfig{
    .type = "xingzhi-cube-0.85tft-ml307",
    .width = 128,
    .height = 128,
    .mosi = 10,
    .sclk = 9,
    .cs = 14,
    .dc = 8,
    .reset = 18,
    .backlight = 13,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = true,
    .swap_xy = false,
    .invert = false,
    .bgr = true,
    .backlight_active_low = false,
    .action = 0,
    .up = -1,
    .down = -1,
    .back = -1,
    .vendor_config = &kVendor,
};
}

class HardwareBoard final : public Ml307Board<SpiBoard> {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::I2sSimplex;
    c.bclk = 15;
    c.ws = 16;
    c.dout = 7;
    c.mic_bclk = 5;
    c.mic_ws = 4;
    c.din = 6;
    return true;
  }

    HardwareBoard() : Ml307Board(12, 11, -1, kConfig, esp_lcd_new_panel_nv3023) {}
protected:
    void InitializePower() override {
        SetOutput(21, true);
        SetOutput(45, false);
    }
};

DECLARE_BOARD(HardwareBoard)
