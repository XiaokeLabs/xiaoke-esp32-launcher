#pragma once

// 精确对应上游 bread-compact-wifi-lcd/config.json 的 ST7789 240x320
// 构建；引脚来自同一锁定 commit 的 config.h，不能复用到其它屏幕变体。
#define BOARD_TYPE_STR "bread-compact-wifi-lcd"
#define BOARD_NAME_STR XIAOKE_BOARD_NAME
#define BOARD_LCD_WIDTH 240
#define BOARD_LCD_HEIGHT 320
#define BOARD_BTN_UP_GPIO (-1)
#define BOARD_BTN_DOWN_GPIO (-1)
#define BOARD_BTN_LEFT_GPIO (-1)
#define BOARD_BTN_RIGHT_GPIO (-1)
#define BOARD_BTN_OK_GPIO (-1)
#define BOARD_BTN_BACK_GPIO 0
#define BOARD_DISPLAY_MOSI_GPIO 47
#define BOARD_DISPLAY_CLK_GPIO 21
#define BOARD_DISPLAY_DC_GPIO 40
#define BOARD_DISPLAY_RST_GPIO 45
#define BOARD_DISPLAY_CS_GPIO 41
#define BOARD_DISPLAY_BL_GPIO 42
