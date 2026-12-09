// SPDX-License-Identifier: MIT
// Protocol reference: lewisxhe/SensorLib TouchDrvCST226.cpp; see UPSTREAM.json.
#pragma once
#include <cstddef>
#include <cstdint>

// 只接受单点，主页键/抬起不产生坐标；坏包不复用上次按压。max 是末像素。
inline int Cst226seContact(const uint8_t *data, size_t size, uint16_t xmax,
                         uint16_t ymax, uint16_t &x, uint16_t &y) {
    if (!data || size < 7) return -1;
    if (data[0] == 0x83 && data[1] == 0x17 && data[5] == 0x80) return 0;
    if (data[0] == 0xab || data[0] == 0 || data[5] == 0x80) return 0;
    if (data[6] != 0xab || (data[5] & 0x7f) != 1) return -1;
    const uint16_t px = (uint16_t(data[1]) << 4) | (data[3] >> 4);
    const uint16_t py = (uint16_t(data[2]) << 4) | (data[3] & 0x0f);
    if (px > xmax || py > ymax) return -1;
    x = px; y = py;
    return 1;
}
