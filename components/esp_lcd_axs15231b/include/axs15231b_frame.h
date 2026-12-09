#pragma once
#include <stddef.h>
#include <stdint.h>

// 单指 UI 只接收本次请求的一个触点。坐标在 mirror/swap 前验证，
// 避免无效数据通过无符号减法变成屏幕上的另一个按钮。
// 返回 -1=损坏帧，0=释放，1=按下。输出只在有效按下时更新。
static inline int axs15231b_first_contact(const uint8_t *data, size_t size,
                                        uint16_t max_x, uint16_t max_y,
                                        uint16_t *x, uint16_t *y) {
    if (!data || !x || !y || size < 8 || data[1] > 1) return -1;
    if (data[1] == 0) return 0;
    const uint8_t event = data[2] >> 6;
    if (event == 1) return 0; // UP 事件不应执行点击。
    if (event == 3) return -1;
    const uint16_t px = ((data[2] & 0x0f) << 8) | data[3];
    const uint16_t py = ((data[4] & 0x0f) << 8) | data[5];
    if (px > max_x || py > max_y) return -1;
    *x = px;
    *y = py;
    return 1;
}
