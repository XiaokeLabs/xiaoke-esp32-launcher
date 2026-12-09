#pragma once

#include <stdint.h>

// Base 软件显示：有 PSRAM 使用 RGB565，无 PSRAM 彩屏使用紧凑色板。
// ASCII 与 UTF-8 中文均为静态字形；独立 App 不依赖这里的显示接口。
void base_display_init(void);
void base_display_clear(uint16_t color);
#if XIAOKE_CARD_ARTWORK
bool base_display_app_thumbnail(int x, int y, int side, const struct CardIcon &art);
#endif
void base_display_pixel(int x, int y, uint16_t color);
void base_display_rect(int x, int y, int w, int h, uint16_t color);
void base_display_rounded_rect(int x, int y, int w, int h, int radius,
                               uint16_t color, uint16_t background);
void base_display_progress_ring(int x, int y, int diameter, int percent,
                                 uint16_t ink, uint16_t track, uint16_t background);
void base_display_text(int x, int y, const char *text, uint16_t color, uint8_t size);
void base_display_heading(int x, int y, const char *text, uint16_t color,
                          uint16_t background, int size, bool app_title = false);
void base_display_flush(void);
void base_display_text_clipped(int x, int y, const char *text, uint16_t color,
                               int left, int right, int top = 0, int bottom = 0x7fffffff);
void base_display_flush_rows(int y, int rows);
int base_display_width(void);
int base_display_height(void);
// Linked only by the USB lab firmware.
void base_display_lab_begin_frame(int header_end, int footer_start);
bool base_display_lab_finish_frame(uint32_t (&hashes)[3]);
