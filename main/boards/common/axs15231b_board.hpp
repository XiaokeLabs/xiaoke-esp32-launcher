#pragma once

#include "sequential_spi_board.hpp"
#include "esp_lcd_axs15231b.h"

// AXS15231B 的 QSPI 模式没有任意行寻址：第一条 RAMWR，后续 RAMWRC。
// Base 必须持有完整帧，再通过共用的 8 行 DMA 缓冲顺序发送。
class Axs15231bBoard : public SequentialSpiBoard {
public:
    Axs15231bBoard(const SpiBoardConfig &screen, const TouchConfig &touch,
                  FramebufferTransform transform = {})
        : SequentialSpiBoard(screen, esp_lcd_new_panel_axs15231b, touch,
                             esp_lcd_touch_new_i2c_axs15231b, transform) {}
};
