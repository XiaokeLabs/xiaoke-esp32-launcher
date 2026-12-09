#include "voice/audio.hpp"
#include <cstring>
// 锁定上游 movecall/moji2-esp32c5 的 Base 专用适配。
// 只保留供电、显示和输入；传输/商店/网络使用公共实现。
#include "spi_board.hpp"
#include "esp_lcd_st77916.h"

namespace {
constexpr uint8_t kData0[] = {0x28};
constexpr uint8_t kData1[] = {0x28};
constexpr uint8_t kData2[] = {0xF0};
constexpr uint8_t kData3[] = {0xD1};
constexpr uint8_t kData4[] = {0xE0};
constexpr uint8_t kData5[] = {0x61};
constexpr uint8_t kData6[] = {0x82};
constexpr uint8_t kData7[] = {0x00};
constexpr uint8_t kData8[] = {0x01};
constexpr uint8_t kData9[] = {0x01};
constexpr uint8_t kData10[] = {0x56};
constexpr uint8_t kData11[] = {0x4D};
constexpr uint8_t kData12[] = {0x24};
constexpr uint8_t kData13[] = {0x87};
constexpr uint8_t kData14[] = {0x44};
constexpr uint8_t kData15[] = {0x8B};
constexpr uint8_t kData16[] = {0x40};
constexpr uint8_t kData17[] = {0x86};
constexpr uint8_t kData18[] = {0x00};
constexpr uint8_t kData19[] = {0x08};
constexpr uint8_t kData20[] = {0x08};
constexpr uint8_t kData21[] = {0x00};
constexpr uint8_t kData22[] = {0x80};
constexpr uint8_t kData23[] = {0x10};
constexpr uint8_t kData24[] = {0x37};
constexpr uint8_t kData25[] = {0x80};
constexpr uint8_t kData26[] = {0x10};
constexpr uint8_t kData27[] = {0x37};
constexpr uint8_t kData28[] = {0xA9};
constexpr uint8_t kData29[] = {0x41};
constexpr uint8_t kData30[] = {0x01};
constexpr uint8_t kData31[] = {0xA9};
constexpr uint8_t kData32[] = {0x41};
constexpr uint8_t kData33[] = {0x01};
constexpr uint8_t kData34[] = {0x91};
constexpr uint8_t kData35[] = {0x68};
constexpr uint8_t kData36[] = {0x68};
constexpr uint8_t kData37[] = {0x00, 0xA5};
constexpr uint8_t kData38[] = {0x4F};
constexpr uint8_t kData39[] = {0x4F};
constexpr uint8_t kData40[] = {0x10};
constexpr uint8_t kData41[] = {0x00};
constexpr uint8_t kData42[] = {0x02};
constexpr uint8_t kData43[] = {0xF0, 0x0A, 0x10, 0x09, 0x09, 0x36, 0x35, 0x33, 0x4A, 0x29, 0x15, 0x15, 0x2E, 0x34};
constexpr uint8_t kData44[] = {0xF0, 0x0A, 0x0F, 0x08, 0x08, 0x05, 0x34, 0x33, 0x4A, 0x39, 0x15, 0x15, 0x2D, 0x33};
constexpr uint8_t kData45[] = {0x10};
constexpr uint8_t kData46[] = {0x10};
constexpr uint8_t kData47[] = {0x07};
constexpr uint8_t kData48[] = {0x00};
constexpr uint8_t kData49[] = {0x00};
constexpr uint8_t kData50[] = {0x00};
constexpr uint8_t kData51[] = {0xE0};
constexpr uint8_t kData52[] = {0x06};
constexpr uint8_t kData53[] = {0x21};
constexpr uint8_t kData54[] = {0x01};
constexpr uint8_t kData55[] = {0x05};
constexpr uint8_t kData56[] = {0x02};
constexpr uint8_t kData57[] = {0xDA};
constexpr uint8_t kData58[] = {0x00};
constexpr uint8_t kData59[] = {0x00};
constexpr uint8_t kData60[] = {0x0F};
constexpr uint8_t kData61[] = {0x00};
constexpr uint8_t kData62[] = {0x00};
constexpr uint8_t kData63[] = {0x00};
constexpr uint8_t kData64[] = {0x00};
constexpr uint8_t kData65[] = {0x00};
constexpr uint8_t kData66[] = {0x00};
constexpr uint8_t kData67[] = {0x00};
constexpr uint8_t kData68[] = {0x00};
constexpr uint8_t kData69[] = {0x00};
constexpr uint8_t kData70[] = {0x00};
constexpr uint8_t kData71[] = {0x40};
constexpr uint8_t kData72[] = {0x04};
constexpr uint8_t kData73[] = {0x00};
constexpr uint8_t kData74[] = {0x42};
constexpr uint8_t kData75[] = {0xD9};
constexpr uint8_t kData76[] = {0x00};
constexpr uint8_t kData77[] = {0x00};
constexpr uint8_t kData78[] = {0x00};
constexpr uint8_t kData79[] = {0x00};
constexpr uint8_t kData80[] = {0x00};
constexpr uint8_t kData81[] = {0x00};
constexpr uint8_t kData82[] = {0x00};
constexpr uint8_t kData83[] = {0x40};
constexpr uint8_t kData84[] = {0x03};
constexpr uint8_t kData85[] = {0x00};
constexpr uint8_t kData86[] = {0x42};
constexpr uint8_t kData87[] = {0xD8};
constexpr uint8_t kData88[] = {0x00};
constexpr uint8_t kData89[] = {0x00};
constexpr uint8_t kData90[] = {0x00};
constexpr uint8_t kData91[] = {0x00};
constexpr uint8_t kData92[] = {0x00};
constexpr uint8_t kData93[] = {0x00};
constexpr uint8_t kData94[] = {0x00};
constexpr uint8_t kData95[] = {0x48};
constexpr uint8_t kData96[] = {0x00};
constexpr uint8_t kData97[] = {0x06};
constexpr uint8_t kData98[] = {0x02};
constexpr uint8_t kData99[] = {0xD6};
constexpr uint8_t kData100[] = {0x04};
constexpr uint8_t kData101[] = {0x00};
constexpr uint8_t kData102[] = {0x00};
constexpr uint8_t kData103[] = {0x48};
constexpr uint8_t kData104[] = {0x00};
constexpr uint8_t kData105[] = {0x08};
constexpr uint8_t kData106[] = {0x02};
constexpr uint8_t kData107[] = {0xD8};
constexpr uint8_t kData108[] = {0x04};
constexpr uint8_t kData109[] = {0x00};
constexpr uint8_t kData110[] = {0x00};
constexpr uint8_t kData111[] = {0x48};
constexpr uint8_t kData112[] = {0x00};
constexpr uint8_t kData113[] = {0x0A};
constexpr uint8_t kData114[] = {0x02};
constexpr uint8_t kData115[] = {0xDA};
constexpr uint8_t kData116[] = {0x04};
constexpr uint8_t kData117[] = {0x00};
constexpr uint8_t kData118[] = {0x00};
constexpr uint8_t kData119[] = {0x48};
constexpr uint8_t kData120[] = {0x00};
constexpr uint8_t kData121[] = {0x0C};
constexpr uint8_t kData122[] = {0x02};
constexpr uint8_t kData123[] = {0xDC};
constexpr uint8_t kData124[] = {0x04};
constexpr uint8_t kData125[] = {0x00};
constexpr uint8_t kData126[] = {0x00};
constexpr uint8_t kData127[] = {0x48};
constexpr uint8_t kData128[] = {0x00};
constexpr uint8_t kData129[] = {0x05};
constexpr uint8_t kData130[] = {0x02};
constexpr uint8_t kData131[] = {0xD5};
constexpr uint8_t kData132[] = {0x04};
constexpr uint8_t kData133[] = {0x00};
constexpr uint8_t kData134[] = {0x00};
constexpr uint8_t kData135[] = {0x48};
constexpr uint8_t kData136[] = {0x00};
constexpr uint8_t kData137[] = {0x07};
constexpr uint8_t kData138[] = {0x02};
constexpr uint8_t kData139[] = {0xD7};
constexpr uint8_t kData140[] = {0x04};
constexpr uint8_t kData141[] = {0x00};
constexpr uint8_t kData142[] = {0x00};
constexpr uint8_t kData143[] = {0x48};
constexpr uint8_t kData144[] = {0x00};
constexpr uint8_t kData145[] = {0x09};
constexpr uint8_t kData146[] = {0x02};
constexpr uint8_t kData147[] = {0xD9};
constexpr uint8_t kData148[] = {0x04};
constexpr uint8_t kData149[] = {0x00};
constexpr uint8_t kData150[] = {0x00};
constexpr uint8_t kData151[] = {0x48};
constexpr uint8_t kData152[] = {0x00};
constexpr uint8_t kData153[] = {0x0B};
constexpr uint8_t kData154[] = {0x02};
constexpr uint8_t kData155[] = {0xDB};
constexpr uint8_t kData156[] = {0x04};
constexpr uint8_t kData157[] = {0x00};
constexpr uint8_t kData158[] = {0x00};
constexpr uint8_t kData159[] = {0x10};
constexpr uint8_t kData160[] = {0x47};
constexpr uint8_t kData161[] = {0x56};
constexpr uint8_t kData162[] = {0x65};
constexpr uint8_t kData163[] = {0x74};
constexpr uint8_t kData164[] = {0x88};
constexpr uint8_t kData165[] = {0x99};
constexpr uint8_t kData166[] = {0x01};
constexpr uint8_t kData167[] = {0xBB};
constexpr uint8_t kData168[] = {0xAA};
constexpr uint8_t kData169[] = {0x10};
constexpr uint8_t kData170[] = {0x47};
constexpr uint8_t kData171[] = {0x56};
constexpr uint8_t kData172[] = {0x65};
constexpr uint8_t kData173[] = {0x74};
constexpr uint8_t kData174[] = {0x88};
constexpr uint8_t kData175[] = {0x99};
constexpr uint8_t kData176[] = {0x01};
constexpr uint8_t kData177[] = {0xBB};
constexpr uint8_t kData178[] = {0xAA};
constexpr uint8_t kData179[] = {0x01};
constexpr uint8_t kData180[] = {0x00};
const st77916_lcd_init_cmd_t kInit[] = {
    {0xF0, kData0, 1, 0},
    {0xF2, kData1, 1, 0},
    {0x73, kData2, 1, 0},
    {0x7C, kData3, 1, 0},
    {0x83, kData4, 1, 0},
    {0x84, kData5, 1, 0},
    {0xF2, kData6, 1, 0},
    {0xF0, kData7, 1, 0},
    {0xF0, kData8, 1, 0},
    {0xF1, kData9, 1, 0},
    {0xB0, kData10, 1, 0},
    {0xB1, kData11, 1, 0},
    {0xB2, kData12, 1, 0},
    {0xB4, kData13, 1, 0},
    {0xB5, kData14, 1, 0},
    {0xB6, kData15, 1, 0},
    {0xB7, kData16, 1, 0},
    {0xB8, kData17, 1, 0},
    {0xBA, kData18, 1, 0},
    {0xBB, kData19, 1, 0},
    {0xBC, kData20, 1, 0},
    {0xBD, kData21, 1, 0},
    {0xC0, kData22, 1, 0},
    {0xC1, kData23, 1, 0},
    {0xC2, kData24, 1, 0},
    {0xC3, kData25, 1, 0},
    {0xC4, kData26, 1, 0},
    {0xC5, kData27, 1, 0},
    {0xC6, kData28, 1, 0},
    {0xC7, kData29, 1, 0},
    {0xC8, kData30, 1, 0},
    {0xC9, kData31, 1, 0},
    {0xCA, kData32, 1, 0},
    {0xCB, kData33, 1, 0},
    {0xD0, kData34, 1, 0},
    {0xD1, kData35, 1, 0},
    {0xD2, kData36, 1, 0},
    {0xF5, kData37, 2, 0},
    {0xDD, kData38, 1, 0},
    {0xDE, kData39, 1, 0},
    {0xF1, kData40, 1, 0},
    {0xF0, kData41, 1, 0},
    {0xF0, kData42, 1, 0},
    {0xE0, kData43, 14, 0},
    {0xE1, kData44, 14, 0},
    {0xF0, kData45, 1, 0},
    {0xF3, kData46, 1, 0},
    {0xE0, kData47, 1, 0},
    {0xE1, kData48, 1, 0},
    {0xE2, kData49, 1, 0},
    {0xE3, kData50, 1, 0},
    {0xE4, kData51, 1, 0},
    {0xE5, kData52, 1, 0},
    {0xE6, kData53, 1, 0},
    {0xE7, kData54, 1, 0},
    {0xE8, kData55, 1, 0},
    {0xE9, kData56, 1, 0},
    {0xEA, kData57, 1, 0},
    {0xEB, kData58, 1, 0},
    {0xEC, kData59, 1, 0},
    {0xED, kData60, 1, 0},
    {0xEE, kData61, 1, 0},
    {0xEF, kData62, 1, 0},
    {0xF8, kData63, 1, 0},
    {0xF9, kData64, 1, 0},
    {0xFA, kData65, 1, 0},
    {0xFB, kData66, 1, 0},
    {0xFC, kData67, 1, 0},
    {0xFD, kData68, 1, 0},
    {0xFE, kData69, 1, 0},
    {0xFF, kData70, 1, 0},
    {0x60, kData71, 1, 0},
    {0x61, kData72, 1, 0},
    {0x62, kData73, 1, 0},
    {0x63, kData74, 1, 0},
    {0x64, kData75, 1, 0},
    {0x65, kData76, 1, 0},
    {0x66, kData77, 1, 0},
    {0x67, kData78, 1, 0},
    {0x68, kData79, 1, 0},
    {0x69, kData80, 1, 0},
    {0x6A, kData81, 1, 0},
    {0x6B, kData82, 1, 0},
    {0x70, kData83, 1, 0},
    {0x71, kData84, 1, 0},
    {0x72, kData85, 1, 0},
    {0x73, kData86, 1, 0},
    {0x74, kData87, 1, 0},
    {0x75, kData88, 1, 0},
    {0x76, kData89, 1, 0},
    {0x77, kData90, 1, 0},
    {0x78, kData91, 1, 0},
    {0x79, kData92, 1, 0},
    {0x7A, kData93, 1, 0},
    {0x7B, kData94, 1, 0},
    {0x80, kData95, 1, 0},
    {0x81, kData96, 1, 0},
    {0x82, kData97, 1, 0},
    {0x83, kData98, 1, 0},
    {0x84, kData99, 1, 0},
    {0x85, kData100, 1, 0},
    {0x86, kData101, 1, 0},
    {0x87, kData102, 1, 0},
    {0x88, kData103, 1, 0},
    {0x89, kData104, 1, 0},
    {0x8A, kData105, 1, 0},
    {0x8B, kData106, 1, 0},
    {0x8C, kData107, 1, 0},
    {0x8D, kData108, 1, 0},
    {0x8E, kData109, 1, 0},
    {0x8F, kData110, 1, 0},
    {0x90, kData111, 1, 0},
    {0x91, kData112, 1, 0},
    {0x92, kData113, 1, 0},
    {0x93, kData114, 1, 0},
    {0x94, kData115, 1, 0},
    {0x95, kData116, 1, 0},
    {0x96, kData117, 1, 0},
    {0x97, kData118, 1, 0},
    {0x98, kData119, 1, 0},
    {0x99, kData120, 1, 0},
    {0x9A, kData121, 1, 0},
    {0x9B, kData122, 1, 0},
    {0x9C, kData123, 1, 0},
    {0x9D, kData124, 1, 0},
    {0x9E, kData125, 1, 0},
    {0x9F, kData126, 1, 0},
    {0xA0, kData127, 1, 0},
    {0xA1, kData128, 1, 0},
    {0xA2, kData129, 1, 0},
    {0xA3, kData130, 1, 0},
    {0xA4, kData131, 1, 0},
    {0xA5, kData132, 1, 0},
    {0xA6, kData133, 1, 0},
    {0xA7, kData134, 1, 0},
    {0xA8, kData135, 1, 0},
    {0xA9, kData136, 1, 0},
    {0xAA, kData137, 1, 0},
    {0xAB, kData138, 1, 0},
    {0xAC, kData139, 1, 0},
    {0xAD, kData140, 1, 0},
    {0xAE, kData141, 1, 0},
    {0xAF, kData142, 1, 0},
    {0xB0, kData143, 1, 0},
    {0xB1, kData144, 1, 0},
    {0xB2, kData145, 1, 0},
    {0xB3, kData146, 1, 0},
    {0xB4, kData147, 1, 0},
    {0xB5, kData148, 1, 0},
    {0xB6, kData149, 1, 0},
    {0xB7, kData150, 1, 0},
    {0xB8, kData151, 1, 0},
    {0xB9, kData152, 1, 0},
    {0xBA, kData153, 1, 0},
    {0xBB, kData154, 1, 0},
    {0xBC, kData155, 1, 0},
    {0xBD, kData156, 1, 0},
    {0xBE, kData157, 1, 0},
    {0xBF, kData158, 1, 0},
    {0xC0, kData159, 1, 0},
    {0xC1, kData160, 1, 0},
    {0xC2, kData161, 1, 0},
    {0xC3, kData162, 1, 0},
    {0xC4, kData163, 1, 0},
    {0xC5, kData164, 1, 0},
    {0xC6, kData165, 1, 0},
    {0xC7, kData166, 1, 0},
    {0xC8, kData167, 1, 0},
    {0xC9, kData168, 1, 0},
    {0xD0, kData169, 1, 0},
    {0xD1, kData170, 1, 0},
    {0xD2, kData171, 1, 0},
    {0xD3, kData172, 1, 0},
    {0xD4, kData173, 1, 0},
    {0xD5, kData174, 1, 0},
    {0xD6, kData175, 1, 0},
    {0xD7, kData176, 1, 0},
    {0xD8, kData177, 1, 0},
    {0xD9, kData178, 1, 0},
    {0xF3, kData179, 1, 0},
    {0xF0, kData180, 1, 0},
    {0x21, nullptr, 0, 0},
    {0x11, nullptr, 0, 0},
    {0x00, nullptr, 0, 120},
};
const st77916_vendor_config_t kVendor{
    .init_cmds = kInit,
    .init_cmds_size = sizeof(kInit) / sizeof(kInit[0]),
    .flags = {.use_mipi_interface = 0, .use_qspi_interface = 1},
};
const SpiBoardConfig kConfig{
    .type = "movecall-moji2-esp32c5",
    .width = 360,
    .height = 360,
    .mosi = 9,
    .sclk = 0,
    .cs = 3,
    .dc = -1,
    .reset = 1,
    .backlight = 2,
    .spi_mode = 0,
    .clock_hz = 40000000,
    .offset_x = 0,
    .offset_y = 0,
    .mirror_x = false,
    .mirror_y = false,
    .swap_xy = false,
    // 上游厂商命令表使用 INVON；公共初始化不能再把它覆盖为 INVOFF。
    .invert = true,
    .bgr = false,
    .backlight_active_low = false,
    .action = 28,
    .up = -1,
    .down = -1,
    .back = -1,
    .vendor_config = &kVendor,
    .quad_mode = true,
    .data1 = 8,
    .data2 = 7,
    .data3 = 6,
};
}

class HardwareBoard final : public SpiBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 26;
    c.scl = 27;
    c.mclk = 25;
    c.bclk = 11;
    c.ws = 24;
    c.dout = 23;
    c.din = 12;
    c.pa = 5;
    c.address = 48;
    c.i2c_port = 0;
    c.use_mclk = true;
    c.pa_inverted = false;
    return true;
  }

    HardwareBoard() : SpiBoard(kConfig, esp_lcd_new_panel_st77916) {}
    bool RoundDisplay() const override { return true; }
protected:
};

DECLARE_BOARD(HardwareBoard)
