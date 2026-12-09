/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* USB 是不可信输入。先验证整个包，再做分配/指针运算；用减法防溢出。 */
#define XIAOKE_RNDIS_MAX_MESSAGE 2048u
static inline uint32_t rndis_read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline bool rndis_packet_bounds(const uint8_t *header, size_t length,
                                       size_t *total, size_t *offset, size_t *payload)
{
    if (!header || length < 44 || !total || !offset || !payload) return false;
    const uint32_t type = rndis_read_le32(header);
    const uint32_t message = rndis_read_le32(header + 4);
    const uint32_t data_offset = rndis_read_le32(header + 8);
    const uint32_t data_length = rndis_read_le32(header + 12);
    if (type != 1 || message < 44 || message > XIAOKE_RNDIS_MAX_MESSAGE ||
        data_offset < 36 || data_offset > message - 8 ||
        data_length < 14 || data_length > 1522 ||
        data_length > message - 8 - data_offset) return false;
    /* 暂不支持带 OOB/每包信息的帧；明确拒绝，避免将元数据当网络载荷。 */
    for (size_t i = 16; i < 44; i += 4)
        if (rndis_read_le32(header + i) != 0) return false;
    *total = message;
    *offset = 8u + data_offset;
    *payload = data_length;
    return true;
}
