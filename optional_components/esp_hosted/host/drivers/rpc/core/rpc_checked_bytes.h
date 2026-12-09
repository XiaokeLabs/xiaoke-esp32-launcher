// 小壳本地加固：协处理器消息不被视为可信内存长度。
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

// 先验证再写入：拒绝超长/缺失数据，不能截断后作为成功响应使用。
static inline bool rpc_checked_bytes(void *destination, size_t capacity,
                                     const void *source, size_t length) {
    if (!destination || length > capacity || (length && !source)) return false;
    memset(destination, 0, capacity);
    if (length) memcpy(destination, source, length);
    return true;
}
