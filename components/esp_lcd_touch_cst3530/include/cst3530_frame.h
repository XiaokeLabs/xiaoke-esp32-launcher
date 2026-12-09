/* Local bounds/checksum validation for the upstream CST3530 packet format. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static inline bool cst3530_frame_valid(const uint8_t *bytes, size_t size)
{
    if (!bytes || size < 4 || bytes[2] != 0xff) return false;
    const unsigned points = bytes[3] & 15, keys = bytes[3] >> 4;
    const size_t payload = (points + keys) * 5;
    if (points == 0 || points > 5 || keys > 4 || payload > size - 4) return false;
    uint16_t checksum = 0x55;
    for (size_t i = 0; i < payload; ++i) checksum += bytes[4 + i];
    return checksum == (uint16_t)(bytes[0] | ((uint16_t)bytes[1] << 8));
}
