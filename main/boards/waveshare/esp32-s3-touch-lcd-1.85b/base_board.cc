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
constexpr uint8_t kData0_2[] = {0xD1};
constexpr uint8_t kData0_3[] = {0xE0};
constexpr uint8_t kData0_4[] = {0x61};
constexpr uint8_t kData0_5[] = {0x82};
constexpr uint8_t kData0_6[] = {0x00};
constexpr uint8_t kData0_7[] = {0x01};
constexpr uint8_t kData0_8[] = {0x01};
constexpr uint8_t kData0_9[] = {0x49};
constexpr uint8_t kData0_10[] = {0x4A};
constexpr uint8_t kData0_11[] = {0x1F};
constexpr uint8_t kData0_12[] = {0x46};
constexpr uint8_t kData0_13[] = {0x34};
constexpr uint8_t kData0_14[] = {0xD5};
constexpr uint8_t kData0_15[] = {0x30};
constexpr uint8_t kData0_16[] = {0x04};
constexpr uint8_t kData0_17[] = {0x00};
constexpr uint8_t kData0_18[] = {0x08};
constexpr uint8_t kData0_19[] = {0x08};
constexpr uint8_t kData0_20[] = {0x00};
constexpr uint8_t kData0_21[] = {0x80};
constexpr uint8_t kData0_22[] = {0x10};
constexpr uint8_t kData0_23[] = {0x37};
constexpr uint8_t kData0_24[] = {0x80};
constexpr uint8_t kData0_25[] = {0x10};
constexpr uint8_t kData0_26[] = {0x37};
constexpr uint8_t kData0_27[] = {0xA9};
constexpr uint8_t kData0_28[] = {0x41};
constexpr uint8_t kData0_29[] = {0x01};
constexpr uint8_t kData0_30[] = {0xA9};
constexpr uint8_t kData0_31[] = {0x41};
constexpr uint8_t kData0_32[] = {0x01};
constexpr uint8_t kData0_33[] = {0x91};
constexpr uint8_t kData0_34[] = {0x68};
constexpr uint8_t kData0_35[] = {0x68};
constexpr uint8_t kData0_36[] = {0x00, 0xA5};
constexpr uint8_t kData0_37[] = {0x35};
constexpr uint8_t kData0_38[] = {0x35};
constexpr uint8_t kData0_39[] = {0x3F};
constexpr uint8_t kData0_40[] = {0x3F};
constexpr uint8_t kData0_41[] = {0x10};
constexpr uint8_t kData0_42[] = {0x00};
constexpr uint8_t kData0_43[] = {0x02};
constexpr uint8_t kData0_44[] = {0x70, 0x09, 0x12, 0x0C, 0x0B, 0x27, 0x38, 0x54, 0x4E, 0x19, 0x15, 0x15, 0x2C, 0x2F};
constexpr uint8_t kData0_45[] = {0x70, 0x08, 0x11, 0x0C, 0x0B, 0x27, 0x38, 0x43, 0x4C, 0x18, 0x14, 0x14, 0x2B, 0x2D};
constexpr uint8_t kData0_46[] = {0xF0, 0x0E, 0x15, 0x0B, 0x0B, 0x07, 0x3C, 0x44, 0x51, 0x38, 0x15, 0x15, 0x32, 0x36};
constexpr uint8_t kData0_47[] = {0xF0, 0x0D, 0x15, 0x0A, 0x0A, 0x26, 0x3B, 0x43, 0x50, 0x37, 0x14, 0x15, 0x31, 0x36};
constexpr uint8_t kData0_48[] = {0x10};
constexpr uint8_t kData0_49[] = {0x10};
constexpr uint8_t kData0_50[] = {0x08};
constexpr uint8_t kData0_51[] = {0x00};
constexpr uint8_t kData0_52[] = {0x0B};
constexpr uint8_t kData0_53[] = {0x00};
constexpr uint8_t kData0_54[] = {0xE0};
constexpr uint8_t kData0_55[] = {0x06};
constexpr uint8_t kData0_56[] = {0x21};
constexpr uint8_t kData0_57[] = {0x00};
constexpr uint8_t kData0_58[] = {0x05};
constexpr uint8_t kData0_59[] = {0x82};
constexpr uint8_t kData0_60[] = {0xDF};
constexpr uint8_t kData0_61[] = {0x89};
constexpr uint8_t kData0_62[] = {0x20};
constexpr uint8_t kData0_63[] = {0x14};
constexpr uint8_t kData0_64[] = {0xFF};
constexpr uint8_t kData0_65[] = {0x00};
constexpr uint8_t kData0_66[] = {0xFF};
constexpr uint8_t kData0_67[] = {0x00};
constexpr uint8_t kData0_68[] = {0x00};
constexpr uint8_t kData0_69[] = {0x30};
constexpr uint8_t kData0_70[] = {0x00};
constexpr uint8_t kData0_71[] = {0x00};
constexpr uint8_t kData0_72[] = {0x00};
constexpr uint8_t kData0_73[] = {0x00};
constexpr uint8_t kData0_74[] = {0x42};
constexpr uint8_t kData0_75[] = {0xE0};
constexpr uint8_t kData0_76[] = {0x40};
constexpr uint8_t kData0_77[] = {0x40};
constexpr uint8_t kData0_78[] = {0x02};
constexpr uint8_t kData0_79[] = {0x00};
constexpr uint8_t kData0_80[] = {0x40};
constexpr uint8_t kData0_81[] = {0x03};
constexpr uint8_t kData0_82[] = {0x00};
constexpr uint8_t kData0_83[] = {0x00};
constexpr uint8_t kData0_84[] = {0x00};
constexpr uint8_t kData0_85[] = {0x00};
constexpr uint8_t kData0_86[] = {0x42};
constexpr uint8_t kData0_87[] = {0xE0};
constexpr uint8_t kData0_88[] = {0x40};
constexpr uint8_t kData0_89[] = {0x40};
constexpr uint8_t kData0_90[] = {0x02};
constexpr uint8_t kData0_91[] = {0x00};
constexpr uint8_t kData0_92[] = {0x40};
constexpr uint8_t kData0_93[] = {0x03};
constexpr uint8_t kData0_94[] = {0x00};
constexpr uint8_t kData0_95[] = {0x00};
constexpr uint8_t kData0_96[] = {0x00};
constexpr uint8_t kData0_97[] = {0x00};
constexpr uint8_t kData0_98[] = {0x38};
constexpr uint8_t kData0_99[] = {0x38};
constexpr uint8_t kData0_100[] = {0x00};
constexpr uint8_t kData0_101[] = {0x04};
constexpr uint8_t kData0_102[] = {0x04};
constexpr uint8_t kData0_103[] = {0x02};
constexpr uint8_t kData0_104[] = {0xDC};
constexpr uint8_t kData0_105[] = {0xDC};
constexpr uint8_t kData0_106[] = {0x00};
constexpr uint8_t kData0_107[] = {0x00};
constexpr uint8_t kData0_108[] = {0x00};
constexpr uint8_t kData0_109[] = {0x38};
constexpr uint8_t kData0_110[] = {0x38};
constexpr uint8_t kData0_111[] = {0x00};
constexpr uint8_t kData0_112[] = {0x06};
constexpr uint8_t kData0_113[] = {0x06};
constexpr uint8_t kData0_114[] = {0x02};
constexpr uint8_t kData0_115[] = {0xDE};
constexpr uint8_t kData0_116[] = {0xDE};
constexpr uint8_t kData0_117[] = {0x00};
constexpr uint8_t kData0_118[] = {0x00};
constexpr uint8_t kData0_119[] = {0x00};
constexpr uint8_t kData0_120[] = {0x38};
constexpr uint8_t kData0_121[] = {0x38};
constexpr uint8_t kData0_122[] = {0x00};
constexpr uint8_t kData0_123[] = {0x08};
constexpr uint8_t kData0_124[] = {0x08};
constexpr uint8_t kData0_125[] = {0x02};
constexpr uint8_t kData0_126[] = {0xE0};
constexpr uint8_t kData0_127[] = {0xE0};
constexpr uint8_t kData0_128[] = {0x00};
constexpr uint8_t kData0_129[] = {0x00};
constexpr uint8_t kData0_130[] = {0x00};
constexpr uint8_t kData0_131[] = {0x38};
constexpr uint8_t kData0_132[] = {0x38};
constexpr uint8_t kData0_133[] = {0x00};
constexpr uint8_t kData0_134[] = {0x0A};
constexpr uint8_t kData0_135[] = {0x0A};
constexpr uint8_t kData0_136[] = {0x02};
constexpr uint8_t kData0_137[] = {0xE2};
constexpr uint8_t kData0_138[] = {0xE2};
constexpr uint8_t kData0_139[] = {0x00};
constexpr uint8_t kData0_140[] = {0x00};
constexpr uint8_t kData0_141[] = {0x00};
constexpr uint8_t kData0_142[] = {0x38};
constexpr uint8_t kData0_143[] = {0x38};
constexpr uint8_t kData0_144[] = {0x00};
constexpr uint8_t kData0_145[] = {0x03};
constexpr uint8_t kData0_146[] = {0x03};
constexpr uint8_t kData0_147[] = {0x02};
constexpr uint8_t kData0_148[] = {0xDB};
constexpr uint8_t kData0_149[] = {0xDB};
constexpr uint8_t kData0_150[] = {0x00};
constexpr uint8_t kData0_151[] = {0x00};
constexpr uint8_t kData0_152[] = {0x00};
constexpr uint8_t kData0_153[] = {0x38};
constexpr uint8_t kData0_154[] = {0x38};
constexpr uint8_t kData0_155[] = {0x00};
constexpr uint8_t kData0_156[] = {0x05};
constexpr uint8_t kData0_157[] = {0x05};
constexpr uint8_t kData0_158[] = {0x02};
constexpr uint8_t kData0_159[] = {0xDD};
constexpr uint8_t kData0_160[] = {0xDD};
constexpr uint8_t kData0_161[] = {0x00};
constexpr uint8_t kData0_162[] = {0x00};
constexpr uint8_t kData0_163[] = {0x00};
constexpr uint8_t kData0_164[] = {0x38};
constexpr uint8_t kData0_165[] = {0x38};
constexpr uint8_t kData0_166[] = {0x00};
constexpr uint8_t kData0_167[] = {0x07};
constexpr uint8_t kData0_168[] = {0x07};
constexpr uint8_t kData0_169[] = {0x02};
constexpr uint8_t kData0_170[] = {0xDF};
constexpr uint8_t kData0_171[] = {0xDF};
constexpr uint8_t kData0_172[] = {0x00};
constexpr uint8_t kData0_173[] = {0x00};
constexpr uint8_t kData0_174[] = {0x00};
constexpr uint8_t kData0_175[] = {0x38};
constexpr uint8_t kData0_176[] = {0x38};
constexpr uint8_t kData0_177[] = {0x00};
constexpr uint8_t kData0_178[] = {0x09};
constexpr uint8_t kData0_179[] = {0x09};
constexpr uint8_t kData0_180[] = {0x02};
constexpr uint8_t kData0_181[] = {0xE1};
constexpr uint8_t kData0_182[] = {0xE1};
constexpr uint8_t kData0_183[] = {0x00};
constexpr uint8_t kData0_184[] = {0x00};
constexpr uint8_t kData0_185[] = {0x00};
constexpr uint8_t kData0_186[] = {0x22};
constexpr uint8_t kData0_187[] = {0x22};
constexpr uint8_t kData0_188[] = {0xAA};
constexpr uint8_t kData0_189[] = {0x65};
constexpr uint8_t kData0_190[] = {0x74};
constexpr uint8_t kData0_191[] = {0x47};
constexpr uint8_t kData0_192[] = {0x56};
constexpr uint8_t kData0_193[] = {0x00};
constexpr uint8_t kData0_194[] = {0x88};
constexpr uint8_t kData0_195[] = {0x99};
constexpr uint8_t kData0_196[] = {0x33};
constexpr uint8_t kData0_197[] = {0x11};
constexpr uint8_t kData0_198[] = {0x11};
constexpr uint8_t kData0_199[] = {0xAA};
constexpr uint8_t kData0_200[] = {0x65};
constexpr uint8_t kData0_201[] = {0x74};
constexpr uint8_t kData0_202[] = {0x47};
constexpr uint8_t kData0_203[] = {0x56};
constexpr uint8_t kData0_204[] = {0x00};
constexpr uint8_t kData0_205[] = {0x88};
constexpr uint8_t kData0_206[] = {0x99};
constexpr uint8_t kData0_207[] = {0x33};
constexpr uint8_t kData0_208[] = {0x01};
constexpr uint8_t kData0_209[] = {0x00};
constexpr uint8_t kData0_210[] = {0x55};
constexpr uint8_t kData0_211[] = {0x00};
constexpr uint8_t kData0_212[] = {0x00};
constexpr uint8_t kData0_213[] = {0x00};
const st77916_lcd_init_cmd_t kInit0[] = {
    {0xF0, kData0_0, 1, 0},
    {0xF2, kData0_1, 1, 0},
    {0x7C, kData0_2, 1, 0},
    {0x83, kData0_3, 1, 0},
    {0x84, kData0_4, 1, 0},
    {0xF2, kData0_5, 1, 0},
    {0xF0, kData0_6, 1, 0},
    {0xF0, kData0_7, 1, 0},
    {0xF1, kData0_8, 1, 0},
    {0xB0, kData0_9, 1, 0},
    {0xB1, kData0_10, 1, 0},
    {0xB2, kData0_11, 1, 0},
    {0xB4, kData0_12, 1, 0},
    {0xB5, kData0_13, 1, 0},
    {0xB6, kData0_14, 1, 0},
    {0xB7, kData0_15, 1, 0},
    {0xB8, kData0_16, 1, 0},
    {0xBA, kData0_17, 1, 0},
    {0xBB, kData0_18, 1, 0},
    {0xBC, kData0_19, 1, 0},
    {0xBD, kData0_20, 1, 0},
    {0xC0, kData0_21, 1, 0},
    {0xC1, kData0_22, 1, 0},
    {0xC2, kData0_23, 1, 0},
    {0xC3, kData0_24, 1, 0},
    {0xC4, kData0_25, 1, 0},
    {0xC5, kData0_26, 1, 0},
    {0xC6, kData0_27, 1, 0},
    {0xC7, kData0_28, 1, 0},
    {0xC8, kData0_29, 1, 0},
    {0xC9, kData0_30, 1, 0},
    {0xCA, kData0_31, 1, 0},
    {0xCB, kData0_32, 1, 0},
    {0xD0, kData0_33, 1, 0},
    {0xD1, kData0_34, 1, 0},
    {0xD2, kData0_35, 1, 0},
    {0xF5, kData0_36, 2, 0},
    // {0xDD, kData0_37, 1, 0},
    // {0xDE, kData0_38, 1, 0},
    // {0xDD, kData0_39, 1, 0},
    // {0xDE, kData0_40, 1, 0},
    {0xF1, kData0_41, 1, 0},
    {0xF0, kData0_42, 1, 0},
    {0xF0, kData0_43, 1, 0},
    {0xE0, kData0_44, 14, 0},
    {0xE1, kData0_45, 14, 0},
    // {0xE0, kData0_46, 14, 0},
    // {0xE1, kData0_47, 14, 0},
    {0xF0, kData0_48, 1, 0},
    {0xF3, kData0_49, 1, 0},
    {0xE0, kData0_50, 1, 0},
    {0xE1, kData0_51, 1, 0},
    {0xE2, kData0_52, 1, 0},
    {0xE3, kData0_53, 1, 0},
    {0xE4, kData0_54, 1, 0},
    {0xE5, kData0_55, 1, 0},
    {0xE6, kData0_56, 1, 0},
    {0xE7, kData0_57, 1, 0},
    {0xE8, kData0_58, 1, 0},
    {0xE9, kData0_59, 1, 0},
    {0xEA, kData0_60, 1, 0},
    {0xEB, kData0_61, 1, 0},
    {0xEC, kData0_62, 1, 0},
    {0xED, kData0_63, 1, 0},
    {0xEE, kData0_64, 1, 0},
    {0xEF, kData0_65, 1, 0},
    {0xF8, kData0_66, 1, 0},
    {0xF9, kData0_67, 1, 0},
    {0xFA, kData0_68, 1, 0},
    {0xFB, kData0_69, 1, 0},
    {0xFC, kData0_70, 1, 0},
    {0xFD, kData0_71, 1, 0},
    {0xFE, kData0_72, 1, 0},
    {0xFF, kData0_73, 1, 0},
    {0x60, kData0_74, 1, 0},
    {0x61, kData0_75, 1, 0},
    {0x62, kData0_76, 1, 0},
    {0x63, kData0_77, 1, 0},
    {0x64, kData0_78, 1, 0},
    {0x65, kData0_79, 1, 0},
    {0x66, kData0_80, 1, 0},
    {0x67, kData0_81, 1, 0},
    {0x68, kData0_82, 1, 0},
    {0x69, kData0_83, 1, 0},
    {0x6A, kData0_84, 1, 0},
    {0x6B, kData0_85, 1, 0},
    {0x70, kData0_86, 1, 0},
    {0x71, kData0_87, 1, 0},
    {0x72, kData0_88, 1, 0},
    {0x73, kData0_89, 1, 0},
    {0x74, kData0_90, 1, 0},
    {0x75, kData0_91, 1, 0},
    {0x76, kData0_92, 1, 0},
    {0x77, kData0_93, 1, 0},
    {0x78, kData0_94, 1, 0},
    {0x79, kData0_95, 1, 0},
    {0x7A, kData0_96, 1, 0},
    {0x7B, kData0_97, 1, 0},
    // {0x80, kData0_98, 1, 0},
    {0x80, kData0_99, 1, 0},
    {0x81, kData0_100, 1, 0},
    // {0x82, kData0_101, 1, 0},
    {0x82, kData0_102, 1, 0},
    {0x83, kData0_103, 1, 0},
    // {0x84, kData0_104, 1, 0},
    {0x84, kData0_105, 1, 0},
    {0x85, kData0_106, 1, 0},
    {0x86, kData0_107, 1, 0},
    {0x87, kData0_108, 1, 0},
    // {0x88, kData0_109, 1, 0},
    {0x88, kData0_110, 1, 0},
    {0x89, kData0_111, 1, 0},
    // {0x8A, kData0_112, 1, 0},
    {0x8A, kData0_113, 1, 0},
    {0x8B, kData0_114, 1, 0},
    // {0x8C, kData0_115, 1, 0},
    {0x8C, kData0_116, 1, 0},
    {0x8D, kData0_117, 1, 0},
    {0x8E, kData0_118, 1, 0},
    {0x8F, kData0_119, 1, 0},
    // {0x90, kData0_120, 1, 0},
    {0x90, kData0_121, 1, 0},
    {0x91, kData0_122, 1, 0},
    // {0x92, kData0_123, 1, 0},
    {0x92, kData0_124, 1, 0},
    {0x93, kData0_125, 1, 0},
    // {0x94, kData0_126, 1, 0},
    {0x94, kData0_127, 1, 0},
    {0x95, kData0_128, 1, 0},
    {0x96, kData0_129, 1, 0},
    {0x97, kData0_130, 1, 0},
    // {0x98, kData0_131, 1, 0},
    {0x98, kData0_132, 1, 0},
    {0x99, kData0_133, 1, 0},
    // {0x9A, kData0_134, 1, 0},
    {0x9A, kData0_135, 1, 0},
    {0x9B, kData0_136, 1, 0},
    // {0x9C, kData0_137, 1, 0},
    {0x9C, kData0_138, 1, 0},
    {0x9D, kData0_139, 1, 0},
    {0x9E, kData0_140, 1, 0},
    {0x9F, kData0_141, 1, 0},
    // {0xA0, kData0_142, 1, 0},
    {0xA0, kData0_143, 1, 0},
    {0xA1, kData0_144, 1, 0},
    // {0xA2, kData0_145, 1, 0},
    {0xA2, kData0_146, 1, 0},
    {0xA3, kData0_147, 1, 0},
    // {0xA4, kData0_148, 1, 0},
    {0xA4, kData0_149, 1, 0},
    {0xA5, kData0_150, 1, 0},
    {0xA6, kData0_151, 1, 0},
    {0xA7, kData0_152, 1, 0},
    // {0xA8, kData0_153, 1, 0},
    {0xA8, kData0_154, 1, 0},
    {0xA9, kData0_155, 1, 0},
    // {0xAA, kData0_156, 1, 0},
    {0xAA, kData0_157, 1, 0},
    {0xAB, kData0_158, 1, 0},
    // {0xAC, kData0_159, 1, 0},
    {0xAC, kData0_160, 1, 0},
    {0xAD, kData0_161, 1, 0},
    {0xAE, kData0_162, 1, 0},
    {0xAF, kData0_163, 1, 0},
    // {0xB0, kData0_164, 1, 0},
    {0xB0, kData0_165, 1, 0},
    {0xB1, kData0_166, 1, 0},
    // {0xB2, kData0_167, 1, 0},
    {0xB2, kData0_168, 1, 0},
    {0xB3, kData0_169, 1, 0},
    // {0xB4, kData0_170, 1, 0},
    {0xB4, kData0_171, 1, 0},
    {0xB5, kData0_172, 1, 0},
    {0xB6, kData0_173, 1, 0},
    {0xB7, kData0_174, 1, 0},
    // {0xB8, kData0_175, 1, 0},
    {0xB8, kData0_176, 1, 0},
    {0xB9, kData0_177, 1, 0},
    // {0xBA, kData0_178, 1, 0},
    {0xBA, kData0_179, 1, 0},
    {0xBB, kData0_180, 1, 0},
    // {0xBC, kData0_181, 1, 0},
    {0xBC, kData0_182, 1, 0},
    {0xBD, kData0_183, 1, 0},
    {0xBE, kData0_184, 1, 0},
    {0xBF, kData0_185, 1, 0},
    // {0xC0, kData0_186, 1, 0},
    {0xC0, kData0_187, 1, 0},
    {0xC1, kData0_188, 1, 0},
    {0xC2, kData0_189, 1, 0},
    {0xC3, kData0_190, 1, 0},
    {0xC4, kData0_191, 1, 0},
    {0xC5, kData0_192, 1, 0},
    {0xC6, kData0_193, 1, 0},
    {0xC7, kData0_194, 1, 0},
    {0xC8, kData0_195, 1, 0},
    {0xC9, kData0_196, 1, 0},
    // {0xD0, kData0_197, 1, 0},
    {0xD0, kData0_198, 1, 0},
    {0xD1, kData0_199, 1, 0},
    {0xD2, kData0_200, 1, 0},
    {0xD3, kData0_201, 1, 0},
    {0xD4, kData0_202, 1, 0},
    {0xD5, kData0_203, 1, 0},
    {0xD6, kData0_204, 1, 0},
    {0xD7, kData0_205, 1, 0},
    {0xD8, kData0_206, 1, 0},
    {0xD9, kData0_207, 1, 0},
    {0xF3, kData0_208, 1, 0},
    {0xF0, kData0_209, 1, 0},
    // {0x3A, kData0_210, 1, 0},
    {0x21, kData0_211, 0, 0},
    {0x11, kData0_212, 0, 120},
    {0x29, kData0_213, 0, 0},
};
constexpr uint8_t kData1_0[] = {0x28};
constexpr uint8_t kData1_1[] = {0x28};
constexpr uint8_t kData1_2[] = {0xF0};
constexpr uint8_t kData1_3[] = {0xD1};
constexpr uint8_t kData1_4[] = {0xE0};
constexpr uint8_t kData1_5[] = {0x61};
constexpr uint8_t kData1_6[] = {0x82};
constexpr uint8_t kData1_7[] = {0x00};
constexpr uint8_t kData1_8[] = {0x01};
constexpr uint8_t kData1_9[] = {0x01};
constexpr uint8_t kData1_10[] = {0x56};
constexpr uint8_t kData1_11[] = {0x4D};
constexpr uint8_t kData1_12[] = {0x24};
constexpr uint8_t kData1_13[] = {0x87};
constexpr uint8_t kData1_14[] = {0x44};
constexpr uint8_t kData1_15[] = {0x8B};
constexpr uint8_t kData1_16[] = {0x40};
constexpr uint8_t kData1_17[] = {0x86};
constexpr uint8_t kData1_18[] = {0x00};
constexpr uint8_t kData1_19[] = {0x08};
constexpr uint8_t kData1_20[] = {0x08};
constexpr uint8_t kData1_21[] = {0x00};
constexpr uint8_t kData1_22[] = {0x80};
constexpr uint8_t kData1_23[] = {0x10};
constexpr uint8_t kData1_24[] = {0x37};
constexpr uint8_t kData1_25[] = {0x80};
constexpr uint8_t kData1_26[] = {0x10};
constexpr uint8_t kData1_27[] = {0x37};
constexpr uint8_t kData1_28[] = {0xA9};
constexpr uint8_t kData1_29[] = {0x41};
constexpr uint8_t kData1_30[] = {0x01};
constexpr uint8_t kData1_31[] = {0xA9};
constexpr uint8_t kData1_32[] = {0x41};
constexpr uint8_t kData1_33[] = {0x01};
constexpr uint8_t kData1_34[] = {0x91};
constexpr uint8_t kData1_35[] = {0x68};
constexpr uint8_t kData1_36[] = {0x68};
constexpr uint8_t kData1_37[] = {0x00, 0xA5};
constexpr uint8_t kData1_38[] = {0x4F};
constexpr uint8_t kData1_39[] = {0x4F};
constexpr uint8_t kData1_40[] = {0x10};
constexpr uint8_t kData1_41[] = {0x00};
constexpr uint8_t kData1_42[] = {0x02};
constexpr uint8_t kData1_43[] = {0xF0, 0x0A, 0x10, 0x09, 0x09, 0x36, 0x35, 0x33, 0x4A, 0x29, 0x15, 0x15, 0x2E, 0x34};
constexpr uint8_t kData1_44[] = {0xF0, 0x0A, 0x0F, 0x08, 0x08, 0x05, 0x34, 0x33, 0x4A, 0x39, 0x15, 0x15, 0x2D, 0x33};
constexpr uint8_t kData1_45[] = {0x10};
constexpr uint8_t kData1_46[] = {0x10};
constexpr uint8_t kData1_47[] = {0x07};
constexpr uint8_t kData1_48[] = {0x00};
constexpr uint8_t kData1_49[] = {0x00};
constexpr uint8_t kData1_50[] = {0x00};
constexpr uint8_t kData1_51[] = {0xE0};
constexpr uint8_t kData1_52[] = {0x06};
constexpr uint8_t kData1_53[] = {0x21};
constexpr uint8_t kData1_54[] = {0x01};
constexpr uint8_t kData1_55[] = {0x05};
constexpr uint8_t kData1_56[] = {0x02};
constexpr uint8_t kData1_57[] = {0xDA};
constexpr uint8_t kData1_58[] = {0x00};
constexpr uint8_t kData1_59[] = {0x00};
constexpr uint8_t kData1_60[] = {0x0F};
constexpr uint8_t kData1_61[] = {0x00};
constexpr uint8_t kData1_62[] = {0x00};
constexpr uint8_t kData1_63[] = {0x00};
constexpr uint8_t kData1_64[] = {0x00};
constexpr uint8_t kData1_65[] = {0x00};
constexpr uint8_t kData1_66[] = {0x00};
constexpr uint8_t kData1_67[] = {0x00};
constexpr uint8_t kData1_68[] = {0x00};
constexpr uint8_t kData1_69[] = {0x00};
constexpr uint8_t kData1_70[] = {0x00};
constexpr uint8_t kData1_71[] = {0x40};
constexpr uint8_t kData1_72[] = {0x04};
constexpr uint8_t kData1_73[] = {0x00};
constexpr uint8_t kData1_74[] = {0x42};
constexpr uint8_t kData1_75[] = {0xD9};
constexpr uint8_t kData1_76[] = {0x00};
constexpr uint8_t kData1_77[] = {0x00};
constexpr uint8_t kData1_78[] = {0x00};
constexpr uint8_t kData1_79[] = {0x00};
constexpr uint8_t kData1_80[] = {0x00};
constexpr uint8_t kData1_81[] = {0x00};
constexpr uint8_t kData1_82[] = {0x00};
constexpr uint8_t kData1_83[] = {0x40};
constexpr uint8_t kData1_84[] = {0x03};
constexpr uint8_t kData1_85[] = {0x00};
constexpr uint8_t kData1_86[] = {0x42};
constexpr uint8_t kData1_87[] = {0xD8};
constexpr uint8_t kData1_88[] = {0x00};
constexpr uint8_t kData1_89[] = {0x00};
constexpr uint8_t kData1_90[] = {0x00};
constexpr uint8_t kData1_91[] = {0x00};
constexpr uint8_t kData1_92[] = {0x00};
constexpr uint8_t kData1_93[] = {0x00};
constexpr uint8_t kData1_94[] = {0x00};
constexpr uint8_t kData1_95[] = {0x48};
constexpr uint8_t kData1_96[] = {0x00};
constexpr uint8_t kData1_97[] = {0x06};
constexpr uint8_t kData1_98[] = {0x02};
constexpr uint8_t kData1_99[] = {0xD6};
constexpr uint8_t kData1_100[] = {0x04};
constexpr uint8_t kData1_101[] = {0x00};
constexpr uint8_t kData1_102[] = {0x00};
constexpr uint8_t kData1_103[] = {0x48};
constexpr uint8_t kData1_104[] = {0x00};
constexpr uint8_t kData1_105[] = {0x08};
constexpr uint8_t kData1_106[] = {0x02};
constexpr uint8_t kData1_107[] = {0xD8};
constexpr uint8_t kData1_108[] = {0x04};
constexpr uint8_t kData1_109[] = {0x00};
constexpr uint8_t kData1_110[] = {0x00};
constexpr uint8_t kData1_111[] = {0x48};
constexpr uint8_t kData1_112[] = {0x00};
constexpr uint8_t kData1_113[] = {0x0A};
constexpr uint8_t kData1_114[] = {0x02};
constexpr uint8_t kData1_115[] = {0xDA};
constexpr uint8_t kData1_116[] = {0x04};
constexpr uint8_t kData1_117[] = {0x00};
constexpr uint8_t kData1_118[] = {0x00};
constexpr uint8_t kData1_119[] = {0x48};
constexpr uint8_t kData1_120[] = {0x00};
constexpr uint8_t kData1_121[] = {0x0C};
constexpr uint8_t kData1_122[] = {0x02};
constexpr uint8_t kData1_123[] = {0xDC};
constexpr uint8_t kData1_124[] = {0x04};
constexpr uint8_t kData1_125[] = {0x00};
constexpr uint8_t kData1_126[] = {0x00};
constexpr uint8_t kData1_127[] = {0x48};
constexpr uint8_t kData1_128[] = {0x00};
constexpr uint8_t kData1_129[] = {0x05};
constexpr uint8_t kData1_130[] = {0x02};
constexpr uint8_t kData1_131[] = {0xD5};
constexpr uint8_t kData1_132[] = {0x04};
constexpr uint8_t kData1_133[] = {0x00};
constexpr uint8_t kData1_134[] = {0x00};
constexpr uint8_t kData1_135[] = {0x48};
constexpr uint8_t kData1_136[] = {0x00};
constexpr uint8_t kData1_137[] = {0x07};
constexpr uint8_t kData1_138[] = {0x02};
constexpr uint8_t kData1_139[] = {0xD7};
constexpr uint8_t kData1_140[] = {0x04};
constexpr uint8_t kData1_141[] = {0x00};
constexpr uint8_t kData1_142[] = {0x00};
constexpr uint8_t kData1_143[] = {0x48};
constexpr uint8_t kData1_144[] = {0x00};
constexpr uint8_t kData1_145[] = {0x09};
constexpr uint8_t kData1_146[] = {0x02};
constexpr uint8_t kData1_147[] = {0xD9};
constexpr uint8_t kData1_148[] = {0x04};
constexpr uint8_t kData1_149[] = {0x00};
constexpr uint8_t kData1_150[] = {0x00};
constexpr uint8_t kData1_151[] = {0x48};
constexpr uint8_t kData1_152[] = {0x00};
constexpr uint8_t kData1_153[] = {0x0B};
constexpr uint8_t kData1_154[] = {0x02};
constexpr uint8_t kData1_155[] = {0xDB};
constexpr uint8_t kData1_156[] = {0x04};
constexpr uint8_t kData1_157[] = {0x00};
constexpr uint8_t kData1_158[] = {0x00};
constexpr uint8_t kData1_159[] = {0x10};
constexpr uint8_t kData1_160[] = {0x47};
constexpr uint8_t kData1_161[] = {0x56};
constexpr uint8_t kData1_162[] = {0x65};
constexpr uint8_t kData1_163[] = {0x74};
constexpr uint8_t kData1_164[] = {0x88};
constexpr uint8_t kData1_165[] = {0x99};
constexpr uint8_t kData1_166[] = {0x01};
constexpr uint8_t kData1_167[] = {0xBB};
constexpr uint8_t kData1_168[] = {0xAA};
constexpr uint8_t kData1_169[] = {0x10};
constexpr uint8_t kData1_170[] = {0x47};
constexpr uint8_t kData1_171[] = {0x56};
constexpr uint8_t kData1_172[] = {0x65};
constexpr uint8_t kData1_173[] = {0x74};
constexpr uint8_t kData1_174[] = {0x88};
constexpr uint8_t kData1_175[] = {0x99};
constexpr uint8_t kData1_176[] = {0x01};
constexpr uint8_t kData1_177[] = {0xBB};
constexpr uint8_t kData1_178[] = {0xAA};
constexpr uint8_t kData1_179[] = {0x01};
constexpr uint8_t kData1_180[] = {0x00};
constexpr uint8_t kData1_181[] = {0x00};
constexpr uint8_t kData1_182[] = {0x00};
constexpr uint8_t kData1_183[] = {0x00};
const st77916_lcd_init_cmd_t kInit1[] = {
  {0xF0, kData1_0, 1, 0},
  {0xF2, kData1_1, 1, 0},
  {0x73, kData1_2, 1, 0},
  {0x7C, kData1_3, 1, 0},
  {0x83, kData1_4, 1, 0},
  {0x84, kData1_5, 1, 0},
  {0xF2, kData1_6, 1, 0},
  {0xF0, kData1_7, 1, 0},
  {0xF0, kData1_8, 1, 0},
  {0xF1, kData1_9, 1, 0},
  {0xB0, kData1_10, 1, 0},
  {0xB1, kData1_11, 1, 0},
  {0xB2, kData1_12, 1, 0},
  {0xB4, kData1_13, 1, 0},
  {0xB5, kData1_14, 1, 0},
  {0xB6, kData1_15, 1, 0},
  {0xB7, kData1_16, 1, 0},
  {0xB8, kData1_17, 1, 0},
  {0xBA, kData1_18, 1, 0},
  {0xBB, kData1_19, 1, 0},
  {0xBC, kData1_20, 1, 0},
  {0xBD, kData1_21, 1, 0},
  {0xC0, kData1_22, 1, 0},
  {0xC1, kData1_23, 1, 0},
  {0xC2, kData1_24, 1, 0},
  {0xC3, kData1_25, 1, 0},
  {0xC4, kData1_26, 1, 0},
  {0xC5, kData1_27, 1, 0},
  {0xC6, kData1_28, 1, 0},
  {0xC7, kData1_29, 1, 0},
  {0xC8, kData1_30, 1, 0},
  {0xC9, kData1_31, 1, 0},
  {0xCA, kData1_32, 1, 0},
  {0xCB, kData1_33, 1, 0},
  {0xD0, kData1_34, 1, 0},
  {0xD1, kData1_35, 1, 0},
  {0xD2, kData1_36, 1, 0},
  {0xF5, kData1_37, 2, 0},
  {0xDD, kData1_38, 1, 0},
  {0xDE, kData1_39, 1, 0},
  {0xF1, kData1_40, 1, 0},
  {0xF0, kData1_41, 1, 0},
  {0xF0, kData1_42, 1, 0},
  {0xE0, kData1_43, 14, 0},
  {0xE1, kData1_44, 14, 0},
  {0xF0, kData1_45, 1, 0},
  {0xF3, kData1_46, 1, 0},
  {0xE0, kData1_47, 1, 0},
  {0xE1, kData1_48, 1, 0},
  {0xE2, kData1_49, 1, 0},
  {0xE3, kData1_50, 1, 0},
  {0xE4, kData1_51, 1, 0},
  {0xE5, kData1_52, 1, 0},
  {0xE6, kData1_53, 1, 0},
  {0xE7, kData1_54, 1, 0},
  {0xE8, kData1_55, 1, 0},
  {0xE9, kData1_56, 1, 0},
  {0xEA, kData1_57, 1, 0},
  {0xEB, kData1_58, 1, 0},
  {0xEC, kData1_59, 1, 0},
  {0xED, kData1_60, 1, 0},
  {0xEE, kData1_61, 1, 0},
  {0xEF, kData1_62, 1, 0},
  {0xF8, kData1_63, 1, 0},
  {0xF9, kData1_64, 1, 0},
  {0xFA, kData1_65, 1, 0},
  {0xFB, kData1_66, 1, 0},
  {0xFC, kData1_67, 1, 0},
  {0xFD, kData1_68, 1, 0},
  {0xFE, kData1_69, 1, 0},
  {0xFF, kData1_70, 1, 0},
  {0x60, kData1_71, 1, 0},
  {0x61, kData1_72, 1, 0},
  {0x62, kData1_73, 1, 0},
  {0x63, kData1_74, 1, 0},
  {0x64, kData1_75, 1, 0},
  {0x65, kData1_76, 1, 0},
  {0x66, kData1_77, 1, 0},
  {0x67, kData1_78, 1, 0},
  {0x68, kData1_79, 1, 0},
  {0x69, kData1_80, 1, 0},
  {0x6A, kData1_81, 1, 0},
  {0x6B, kData1_82, 1, 0},
  {0x70, kData1_83, 1, 0},
  {0x71, kData1_84, 1, 0},
  {0x72, kData1_85, 1, 0},
  {0x73, kData1_86, 1, 0},
  {0x74, kData1_87, 1, 0},
  {0x75, kData1_88, 1, 0},
  {0x76, kData1_89, 1, 0},
  {0x77, kData1_90, 1, 0},
  {0x78, kData1_91, 1, 0},
  {0x79, kData1_92, 1, 0},
  {0x7A, kData1_93, 1, 0},
  {0x7B, kData1_94, 1, 0},
  {0x80, kData1_95, 1, 0},
  {0x81, kData1_96, 1, 0},
  {0x82, kData1_97, 1, 0},
  {0x83, kData1_98, 1, 0},
  {0x84, kData1_99, 1, 0},
  {0x85, kData1_100, 1, 0},
  {0x86, kData1_101, 1, 0},
  {0x87, kData1_102, 1, 0},
  {0x88, kData1_103, 1, 0},
  {0x89, kData1_104, 1, 0},
  {0x8A, kData1_105, 1, 0},
  {0x8B, kData1_106, 1, 0},
  {0x8C, kData1_107, 1, 0},
  {0x8D, kData1_108, 1, 0},
  {0x8E, kData1_109, 1, 0},
  {0x8F, kData1_110, 1, 0},
  {0x90, kData1_111, 1, 0},
  {0x91, kData1_112, 1, 0},
  {0x92, kData1_113, 1, 0},
  {0x93, kData1_114, 1, 0},
  {0x94, kData1_115, 1, 0},
  {0x95, kData1_116, 1, 0},
  {0x96, kData1_117, 1, 0},
  {0x97, kData1_118, 1, 0},
  {0x98, kData1_119, 1, 0},
  {0x99, kData1_120, 1, 0},
  {0x9A, kData1_121, 1, 0},
  {0x9B, kData1_122, 1, 0},
  {0x9C, kData1_123, 1, 0},
  {0x9D, kData1_124, 1, 0},
  {0x9E, kData1_125, 1, 0},
  {0x9F, kData1_126, 1, 0},
  {0xA0, kData1_127, 1, 0},
  {0xA1, kData1_128, 1, 0},
  {0xA2, kData1_129, 1, 0},
  {0xA3, kData1_130, 1, 0},
  {0xA4, kData1_131, 1, 0},
  {0xA5, kData1_132, 1, 0},
  {0xA6, kData1_133, 1, 0},
  {0xA7, kData1_134, 1, 0},
  {0xA8, kData1_135, 1, 0},
  {0xA9, kData1_136, 1, 0},
  {0xAA, kData1_137, 1, 0},
  {0xAB, kData1_138, 1, 0},
  {0xAC, kData1_139, 1, 0},
  {0xAD, kData1_140, 1, 0},
  {0xAE, kData1_141, 1, 0},
  {0xAF, kData1_142, 1, 0},
  {0xB0, kData1_143, 1, 0},
  {0xB1, kData1_144, 1, 0},
  {0xB2, kData1_145, 1, 0},
  {0xB3, kData1_146, 1, 0},
  {0xB4, kData1_147, 1, 0},
  {0xB5, kData1_148, 1, 0},
  {0xB6, kData1_149, 1, 0},
  {0xB7, kData1_150, 1, 0},
  
  {0xB8, kData1_151, 1, 0},
  {0xB9, kData1_152, 1, 0},
  {0xBA, kData1_153, 1, 0},
  {0xBB, kData1_154, 1, 0},
  {0xBC, kData1_155, 1, 0},
  {0xBD, kData1_156, 1, 0},
  {0xBE, kData1_157, 1, 0},
  {0xBF, kData1_158, 1, 0},
  {0xC0, kData1_159, 1, 0},
  {0xC1, kData1_160, 1, 0},
  {0xC2, kData1_161, 1, 0},
  {0xC3, kData1_162, 1, 0},
  {0xC4, kData1_163, 1, 0},
  {0xC5, kData1_164, 1, 0},
  {0xC6, kData1_165, 1, 0},
  {0xC7, kData1_166, 1, 0},
  {0xC8, kData1_167, 1, 0},
  {0xC9, kData1_168, 1, 0},
  {0xD0, kData1_169, 1, 0},
  {0xD1, kData1_170, 1, 0},
  {0xD2, kData1_171, 1, 0},
  {0xD3, kData1_172, 1, 0},
  {0xD4, kData1_173, 1, 0},
  {0xD5, kData1_174, 1, 0},
  {0xD6, kData1_175, 1, 0},
  {0xD7, kData1_176, 1, 0},
  {0xD8, kData1_177, 1, 0},
  {0xD9, kData1_178, 1, 0},
  {0xF3, kData1_179, 1, 0},
  {0xF0, kData1_180, 1, 0},
  {0x21, kData1_181, 1, 0},
  {0x11, kData1_182, 1, 120},
  {0x29, kData1_183, 1, 0},  
};
const TouchConfig kTouch{
 .sda=11, .scl=10, .reset=1, .interrupt=4,
 .x_max=360, .y_max=360, .address=0x15, .command_bits=8, .clock_hz=400000,
 .swap_xy=false, .mirror_x=false, .mirror_y=false,
};
const SpiBoardConfig kConfig{
 .type="esp32-s3-touch-lcd-1.85b",
 .width=360,
 .height=360,
 .mosi=46,
 .sclk=40,
 .cs=21,
 .dc=-1,
 .reset=3,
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
    c.pa = 9;
    c.address = 48;
    c.input_codec = VoiceAudioConfig::InputCodec::Es7210;
    c.input_address = 128;
    c.input_slots = 4;
    c.input_gain = 30;
    return true;
  }

 HardwareBoard() : St77916RevisionBoard(kConfig, kInit0, sizeof(kInit0)/sizeof(kInit0[0]), kInit1, sizeof(kInit1)/sizeof(kInit1[0]),
                                      kTouch, esp_lcd_touch_new_i2c_cst816s) {}
protected:
 void InitializePower() override {
  SetOutput(3, false);
  vTaskDelay(pdMS_TO_TICKS(10));
  SetOutput(3, true);
  vTaskDelay(pdMS_TO_TICKS(10));
 }
};
DECLARE_BOARD(HardwareBoard)
