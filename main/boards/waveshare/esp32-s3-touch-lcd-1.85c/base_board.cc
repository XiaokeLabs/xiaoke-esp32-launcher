#include "voice/audio.hpp"
#include <cstring>
// 显示参数来自锁定的上游本板。按键手势覆盖全部 Base 页面，未猜测触控芯片。
#include "touch_spi_board.hpp"
#include "st77916_revision_board.hpp"
#include "i2c_bus.hpp"
#include "tca9554_reset.hpp"
#include "esp_lcd_st77916.h"
#include "esp_lcd_touch_cst816s.h"

namespace {
constexpr uint8_t kData0_0[] = {0x28};
constexpr uint8_t kData0_1[] = {0x28};
constexpr uint8_t kData0_2[] = {0xF0};
constexpr uint8_t kData0_3[] = {0xD1};
constexpr uint8_t kData0_4[] = {0xE0};
constexpr uint8_t kData0_5[] = {0x61};
constexpr uint8_t kData0_6[] = {0x82};
constexpr uint8_t kData0_7[] = {0x00};
constexpr uint8_t kData0_8[] = {0x01};
constexpr uint8_t kData0_9[] = {0x01};
constexpr uint8_t kData0_10[] = {0x56};
constexpr uint8_t kData0_11[] = {0x4D};
constexpr uint8_t kData0_12[] = {0x24};
constexpr uint8_t kData0_13[] = {0x87};
constexpr uint8_t kData0_14[] = {0x44};
constexpr uint8_t kData0_15[] = {0x8B};
constexpr uint8_t kData0_16[] = {0x40};
constexpr uint8_t kData0_17[] = {0x86};
constexpr uint8_t kData0_18[] = {0x00};
constexpr uint8_t kData0_19[] = {0x08};
constexpr uint8_t kData0_20[] = {0x08};
constexpr uint8_t kData0_21[] = {0x00};
constexpr uint8_t kData0_22[] = {0x80};
constexpr uint8_t kData0_23[] = {0x10};
constexpr uint8_t kData0_24[] = {0x37};
constexpr uint8_t kData0_25[] = {0x80};
constexpr uint8_t kData0_26[] = {0x10};
constexpr uint8_t kData0_27[] = {0x37};
constexpr uint8_t kData0_28[] = {0xA9};
constexpr uint8_t kData0_29[] = {0x41};
constexpr uint8_t kData0_30[] = {0x01};
constexpr uint8_t kData0_31[] = {0xA9};
constexpr uint8_t kData0_32[] = {0x41};
constexpr uint8_t kData0_33[] = {0x01};
constexpr uint8_t kData0_34[] = {0x91};
constexpr uint8_t kData0_35[] = {0x68};
constexpr uint8_t kData0_36[] = {0x68};
constexpr uint8_t kData0_37[] = {0x00, 0xA5};
constexpr uint8_t kData0_38[] = {0x4F};
constexpr uint8_t kData0_39[] = {0x4F};
constexpr uint8_t kData0_40[] = {0x10};
constexpr uint8_t kData0_41[] = {0x00};
constexpr uint8_t kData0_42[] = {0x02};
constexpr uint8_t kData0_43[] = {0xF0, 0x0A, 0x10, 0x09, 0x09, 0x36, 0x35, 0x33, 0x4A, 0x29, 0x15, 0x15, 0x2E, 0x34};
constexpr uint8_t kData0_44[] = {0xF0, 0x0A, 0x0F, 0x08, 0x08, 0x05, 0x34, 0x33, 0x4A, 0x39, 0x15, 0x15, 0x2D, 0x33};
constexpr uint8_t kData0_45[] = {0x10};
constexpr uint8_t kData0_46[] = {0x10};
constexpr uint8_t kData0_47[] = {0x07};
constexpr uint8_t kData0_48[] = {0x00};
constexpr uint8_t kData0_49[] = {0x00};
constexpr uint8_t kData0_50[] = {0x00};
constexpr uint8_t kData0_51[] = {0xE0};
constexpr uint8_t kData0_52[] = {0x06};
constexpr uint8_t kData0_53[] = {0x21};
constexpr uint8_t kData0_54[] = {0x01};
constexpr uint8_t kData0_55[] = {0x05};
constexpr uint8_t kData0_56[] = {0x02};
constexpr uint8_t kData0_57[] = {0xDA};
constexpr uint8_t kData0_58[] = {0x00};
constexpr uint8_t kData0_59[] = {0x00};
constexpr uint8_t kData0_60[] = {0x0F};
constexpr uint8_t kData0_61[] = {0x00};
constexpr uint8_t kData0_62[] = {0x00};
constexpr uint8_t kData0_63[] = {0x00};
constexpr uint8_t kData0_64[] = {0x00};
constexpr uint8_t kData0_65[] = {0x00};
constexpr uint8_t kData0_66[] = {0x00};
constexpr uint8_t kData0_67[] = {0x00};
constexpr uint8_t kData0_68[] = {0x00};
constexpr uint8_t kData0_69[] = {0x00};
constexpr uint8_t kData0_70[] = {0x00};
constexpr uint8_t kData0_71[] = {0x40};
constexpr uint8_t kData0_72[] = {0x04};
constexpr uint8_t kData0_73[] = {0x00};
constexpr uint8_t kData0_74[] = {0x42};
constexpr uint8_t kData0_75[] = {0xD9};
constexpr uint8_t kData0_76[] = {0x00};
constexpr uint8_t kData0_77[] = {0x00};
constexpr uint8_t kData0_78[] = {0x00};
constexpr uint8_t kData0_79[] = {0x00};
constexpr uint8_t kData0_80[] = {0x00};
constexpr uint8_t kData0_81[] = {0x00};
constexpr uint8_t kData0_82[] = {0x00};
constexpr uint8_t kData0_83[] = {0x40};
constexpr uint8_t kData0_84[] = {0x03};
constexpr uint8_t kData0_85[] = {0x00};
constexpr uint8_t kData0_86[] = {0x42};
constexpr uint8_t kData0_87[] = {0xD8};
constexpr uint8_t kData0_88[] = {0x00};
constexpr uint8_t kData0_89[] = {0x00};
constexpr uint8_t kData0_90[] = {0x00};
constexpr uint8_t kData0_91[] = {0x00};
constexpr uint8_t kData0_92[] = {0x00};
constexpr uint8_t kData0_93[] = {0x00};
constexpr uint8_t kData0_94[] = {0x00};
constexpr uint8_t kData0_95[] = {0x48};
constexpr uint8_t kData0_96[] = {0x00};
constexpr uint8_t kData0_97[] = {0x06};
constexpr uint8_t kData0_98[] = {0x02};
constexpr uint8_t kData0_99[] = {0xD6};
constexpr uint8_t kData0_100[] = {0x04};
constexpr uint8_t kData0_101[] = {0x00};
constexpr uint8_t kData0_102[] = {0x00};
constexpr uint8_t kData0_103[] = {0x48};
constexpr uint8_t kData0_104[] = {0x00};
constexpr uint8_t kData0_105[] = {0x08};
constexpr uint8_t kData0_106[] = {0x02};
constexpr uint8_t kData0_107[] = {0xD8};
constexpr uint8_t kData0_108[] = {0x04};
constexpr uint8_t kData0_109[] = {0x00};
constexpr uint8_t kData0_110[] = {0x00};
constexpr uint8_t kData0_111[] = {0x48};
constexpr uint8_t kData0_112[] = {0x00};
constexpr uint8_t kData0_113[] = {0x0A};
constexpr uint8_t kData0_114[] = {0x02};
constexpr uint8_t kData0_115[] = {0xDA};
constexpr uint8_t kData0_116[] = {0x04};
constexpr uint8_t kData0_117[] = {0x00};
constexpr uint8_t kData0_118[] = {0x00};
constexpr uint8_t kData0_119[] = {0x48};
constexpr uint8_t kData0_120[] = {0x00};
constexpr uint8_t kData0_121[] = {0x0C};
constexpr uint8_t kData0_122[] = {0x02};
constexpr uint8_t kData0_123[] = {0xDC};
constexpr uint8_t kData0_124[] = {0x04};
constexpr uint8_t kData0_125[] = {0x00};
constexpr uint8_t kData0_126[] = {0x00};
constexpr uint8_t kData0_127[] = {0x48};
constexpr uint8_t kData0_128[] = {0x00};
constexpr uint8_t kData0_129[] = {0x05};
constexpr uint8_t kData0_130[] = {0x02};
constexpr uint8_t kData0_131[] = {0xD5};
constexpr uint8_t kData0_132[] = {0x04};
constexpr uint8_t kData0_133[] = {0x00};
constexpr uint8_t kData0_134[] = {0x00};
constexpr uint8_t kData0_135[] = {0x48};
constexpr uint8_t kData0_136[] = {0x00};
constexpr uint8_t kData0_137[] = {0x07};
constexpr uint8_t kData0_138[] = {0x02};
constexpr uint8_t kData0_139[] = {0xD7};
constexpr uint8_t kData0_140[] = {0x04};
constexpr uint8_t kData0_141[] = {0x00};
constexpr uint8_t kData0_142[] = {0x00};
constexpr uint8_t kData0_143[] = {0x48};
constexpr uint8_t kData0_144[] = {0x00};
constexpr uint8_t kData0_145[] = {0x09};
constexpr uint8_t kData0_146[] = {0x02};
constexpr uint8_t kData0_147[] = {0xD9};
constexpr uint8_t kData0_148[] = {0x04};
constexpr uint8_t kData0_149[] = {0x00};
constexpr uint8_t kData0_150[] = {0x00};
constexpr uint8_t kData0_151[] = {0x48};
constexpr uint8_t kData0_152[] = {0x00};
constexpr uint8_t kData0_153[] = {0x0B};
constexpr uint8_t kData0_154[] = {0x02};
constexpr uint8_t kData0_155[] = {0xDB};
constexpr uint8_t kData0_156[] = {0x04};
constexpr uint8_t kData0_157[] = {0x00};
constexpr uint8_t kData0_158[] = {0x00};
constexpr uint8_t kData0_159[] = {0x10};
constexpr uint8_t kData0_160[] = {0x47};
constexpr uint8_t kData0_161[] = {0x56};
constexpr uint8_t kData0_162[] = {0x65};
constexpr uint8_t kData0_163[] = {0x74};
constexpr uint8_t kData0_164[] = {0x88};
constexpr uint8_t kData0_165[] = {0x99};
constexpr uint8_t kData0_166[] = {0x01};
constexpr uint8_t kData0_167[] = {0xBB};
constexpr uint8_t kData0_168[] = {0xAA};
constexpr uint8_t kData0_169[] = {0x10};
constexpr uint8_t kData0_170[] = {0x47};
constexpr uint8_t kData0_171[] = {0x56};
constexpr uint8_t kData0_172[] = {0x65};
constexpr uint8_t kData0_173[] = {0x74};
constexpr uint8_t kData0_174[] = {0x88};
constexpr uint8_t kData0_175[] = {0x99};
constexpr uint8_t kData0_176[] = {0x01};
constexpr uint8_t kData0_177[] = {0xBB};
constexpr uint8_t kData0_178[] = {0xAA};
constexpr uint8_t kData0_179[] = {0x01};
constexpr uint8_t kData0_180[] = {0x00};
constexpr uint8_t kData0_181[] = {0x00};
constexpr uint8_t kData0_182[] = {0x00};
constexpr uint8_t kData0_183[] = {0x00};
const st77916_lcd_init_cmd_t kInit0[] = {
    {0xF0, kData0_0, 1, 0},
    {0xF2, kData0_1, 1, 0},
    {0x73, kData0_2, 1, 0},
    {0x7C, kData0_3, 1, 0},
    {0x83, kData0_4, 1, 0},
    {0x84, kData0_5, 1, 0},
    {0xF2, kData0_6, 1, 0},
    {0xF0, kData0_7, 1, 0},
    {0xF0, kData0_8, 1, 0},
    {0xF1, kData0_9, 1, 0},
    {0xB0, kData0_10, 1, 0},
    {0xB1, kData0_11, 1, 0},
    {0xB2, kData0_12, 1, 0},
    {0xB4, kData0_13, 1, 0},
    {0xB5, kData0_14, 1, 0},
    {0xB6, kData0_15, 1, 0},
    {0xB7, kData0_16, 1, 0},
    {0xB8, kData0_17, 1, 0},
    {0xBA, kData0_18, 1, 0},
    {0xBB, kData0_19, 1, 0},
    {0xBC, kData0_20, 1, 0},
    {0xBD, kData0_21, 1, 0},
    {0xC0, kData0_22, 1, 0},
    {0xC1, kData0_23, 1, 0},
    {0xC2, kData0_24, 1, 0},
    {0xC3, kData0_25, 1, 0},
    {0xC4, kData0_26, 1, 0},
    {0xC5, kData0_27, 1, 0},
    {0xC6, kData0_28, 1, 0},
    {0xC7, kData0_29, 1, 0},
    {0xC8, kData0_30, 1, 0},
    {0xC9, kData0_31, 1, 0},
    {0xCA, kData0_32, 1, 0},
    {0xCB, kData0_33, 1, 0},
    {0xD0, kData0_34, 1, 0},
    {0xD1, kData0_35, 1, 0},
    {0xD2, kData0_36, 1, 0},
    {0xF5, kData0_37, 2, 0},
    {0xDD, kData0_38, 1, 0},
    {0xDE, kData0_39, 1, 0},
    {0xF1, kData0_40, 1, 0},
    {0xF0, kData0_41, 1, 0},
    {0xF0, kData0_42, 1, 0},
    {0xE0, kData0_43, 14, 0},
    {0xE1, kData0_44, 14, 0},
    {0xF0, kData0_45, 1, 0},
    {0xF3, kData0_46, 1, 0},
    {0xE0, kData0_47, 1, 0},
    {0xE1, kData0_48, 1, 0},
    {0xE2, kData0_49, 1, 0},
    {0xE3, kData0_50, 1, 0},
    {0xE4, kData0_51, 1, 0},
    {0xE5, kData0_52, 1, 0},
    {0xE6, kData0_53, 1, 0},
    {0xE7, kData0_54, 1, 0},
    {0xE8, kData0_55, 1, 0},
    {0xE9, kData0_56, 1, 0},
    {0xEA, kData0_57, 1, 0},
    {0xEB, kData0_58, 1, 0},
    {0xEC, kData0_59, 1, 0},
    {0xED, kData0_60, 1, 0},
    {0xEE, kData0_61, 1, 0},
    {0xEF, kData0_62, 1, 0},
    {0xF8, kData0_63, 1, 0},
    {0xF9, kData0_64, 1, 0},
    {0xFA, kData0_65, 1, 0},
    {0xFB, kData0_66, 1, 0},
    {0xFC, kData0_67, 1, 0},
    {0xFD, kData0_68, 1, 0},
    {0xFE, kData0_69, 1, 0},
    {0xFF, kData0_70, 1, 0},
    {0x60, kData0_71, 1, 0},
    {0x61, kData0_72, 1, 0},
    {0x62, kData0_73, 1, 0},
    {0x63, kData0_74, 1, 0},
    {0x64, kData0_75, 1, 0},
    {0x65, kData0_76, 1, 0},
    {0x66, kData0_77, 1, 0},
    {0x67, kData0_78, 1, 0},
    {0x68, kData0_79, 1, 0},
    {0x69, kData0_80, 1, 0},
    {0x6A, kData0_81, 1, 0},
    {0x6B, kData0_82, 1, 0},
    {0x70, kData0_83, 1, 0},
    {0x71, kData0_84, 1, 0},
    {0x72, kData0_85, 1, 0},
    {0x73, kData0_86, 1, 0},
    {0x74, kData0_87, 1, 0},
    {0x75, kData0_88, 1, 0},
    {0x76, kData0_89, 1, 0},
    {0x77, kData0_90, 1, 0},
    {0x78, kData0_91, 1, 0},
    {0x79, kData0_92, 1, 0},
    {0x7A, kData0_93, 1, 0},
    {0x7B, kData0_94, 1, 0},
    {0x80, kData0_95, 1, 0},
    {0x81, kData0_96, 1, 0},
    {0x82, kData0_97, 1, 0},
    {0x83, kData0_98, 1, 0},
    {0x84, kData0_99, 1, 0},
    {0x85, kData0_100, 1, 0},
    {0x86, kData0_101, 1, 0},
    {0x87, kData0_102, 1, 0},
    {0x88, kData0_103, 1, 0},
    {0x89, kData0_104, 1, 0},
    {0x8A, kData0_105, 1, 0},
    {0x8B, kData0_106, 1, 0},
    {0x8C, kData0_107, 1, 0},
    {0x8D, kData0_108, 1, 0},
    {0x8E, kData0_109, 1, 0},
    {0x8F, kData0_110, 1, 0},
    {0x90, kData0_111, 1, 0},
    {0x91, kData0_112, 1, 0},
    {0x92, kData0_113, 1, 0},
    {0x93, kData0_114, 1, 0},
    {0x94, kData0_115, 1, 0},
    {0x95, kData0_116, 1, 0},
    {0x96, kData0_117, 1, 0},
    {0x97, kData0_118, 1, 0},
    {0x98, kData0_119, 1, 0},
    {0x99, kData0_120, 1, 0},
    {0x9A, kData0_121, 1, 0},
    {0x9B, kData0_122, 1, 0},
    {0x9C, kData0_123, 1, 0},
    {0x9D, kData0_124, 1, 0},
    {0x9E, kData0_125, 1, 0},
    {0x9F, kData0_126, 1, 0},
    {0xA0, kData0_127, 1, 0},
    {0xA1, kData0_128, 1, 0},
    {0xA2, kData0_129, 1, 0},
    {0xA3, kData0_130, 1, 0},
    {0xA4, kData0_131, 1, 0},
    {0xA5, kData0_132, 1, 0},
    {0xA6, kData0_133, 1, 0},
    {0xA7, kData0_134, 1, 0},
    {0xA8, kData0_135, 1, 0},
    {0xA9, kData0_136, 1, 0},
    {0xAA, kData0_137, 1, 0},
    {0xAB, kData0_138, 1, 0},
    {0xAC, kData0_139, 1, 0},
    {0xAD, kData0_140, 1, 0},
    {0xAE, kData0_141, 1, 0},
    {0xAF, kData0_142, 1, 0},
    {0xB0, kData0_143, 1, 0},
    {0xB1, kData0_144, 1, 0},
    {0xB2, kData0_145, 1, 0},
    {0xB3, kData0_146, 1, 0},
    {0xB4, kData0_147, 1, 0},
    {0xB5, kData0_148, 1, 0},
    {0xB6, kData0_149, 1, 0},
    {0xB7, kData0_150, 1, 0},
    
    {0xB8, kData0_151, 1, 0},
    {0xB9, kData0_152, 1, 0},
    {0xBA, kData0_153, 1, 0},
    {0xBB, kData0_154, 1, 0},
    {0xBC, kData0_155, 1, 0},
    {0xBD, kData0_156, 1, 0},
    {0xBE, kData0_157, 1, 0},
    {0xBF, kData0_158, 1, 0},
    {0xC0, kData0_159, 1, 0},
    {0xC1, kData0_160, 1, 0},
    {0xC2, kData0_161, 1, 0},
    {0xC3, kData0_162, 1, 0},
    {0xC4, kData0_163, 1, 0},
    {0xC5, kData0_164, 1, 0},
    {0xC6, kData0_165, 1, 0},
    {0xC7, kData0_166, 1, 0},
    {0xC8, kData0_167, 1, 0},
    {0xC9, kData0_168, 1, 0},
    {0xD0, kData0_169, 1, 0},
    {0xD1, kData0_170, 1, 0},
    {0xD2, kData0_171, 1, 0},
    {0xD3, kData0_172, 1, 0},
    {0xD4, kData0_173, 1, 0},
    {0xD5, kData0_174, 1, 0},
    {0xD6, kData0_175, 1, 0},
    {0xD7, kData0_176, 1, 0},
    {0xD8, kData0_177, 1, 0},
    {0xD9, kData0_178, 1, 0},
    {0xF3, kData0_179, 1, 0},
    {0xF0, kData0_180, 1, 0},
    {0x21, kData0_181, 1, 0},
    {0x11, kData0_182, 1, 120},
    {0x29, kData0_183, 1, 0},  
};
const TouchConfig kTouch{
 .sda=11, .scl=10, .reset=-1, .interrupt=4,
 .x_max=360, .y_max=360, .address=0x15, .command_bits=8, .clock_hz=400000,
 .swap_xy=false, .mirror_x=false, .mirror_y=false,
};
const SpiBoardConfig kConfig{
 .type="esp32-s3-touch-lcd-1.85c",
 .width=360,
 .height=360,
 .mosi=46,
 .sclk=40,
 .cs=21,
 .dc=-1,
 .reset=-1,
 .backlight=5,
 .spi_mode=0,
 .clock_hz=80000000,
 .offset_x=0,
 .offset_y=0,
 .mirror_x=false,
 .mirror_y=false,
 .swap_xy=false,
 .invert=true,
 .bgr=false,
 .backlight_active_low=false,
 .action=0,
 .up=-1,
 .down=-1,
 .vendor_config=nullptr,
 .quad_mode=true,
 .data1=45,
 .data2=42,
 .data3=41,
 .apply_orientation=true,
};
}
class HardwareBoard final : public St77916RevisionBoard {
public:
  bool VoiceAudioProfile(VoiceAudioConfig &c) const override {
    c = {};
    c.codec = VoiceAudioConfig::Codec::Es8311;
    c.sda = 11;
    c.scl = 10;
    c.mclk = 2;
    c.bclk = 48;
    c.ws = 38;
    c.dout = 47;
    c.din = 39;
    c.pa = 15;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_slot = 0;
    c.input_gain = 30;
    return true;
  }

 HardwareBoard() : St77916RevisionBoard(kConfig, nullptr, 0, kInit0, sizeof(kInit0)/sizeof(kInit0[0]),
                                      kTouch, esp_lcd_touch_new_i2c_cst816s) {}
protected:
 void InitializePower() override {
  Tca9554Reset(I2cBus(), 0x20, 0x03, 300);
 }
};
DECLARE_BOARD(HardwareBoard)
