#pragma once
#include <cstdint>
#include <cstring>

namespace http_range {
// 只接受单区间 Content-Range。总长未知、数字溢出、多区间或多余字符
// 都不能用于 Flash 安装；函数不分配内存，方便在 HTTP Header 回调中使用。
inline bool matches(const char *value, uint32_t offset, uint32_t length, bool whole_file = false)
{
    if (!value || !length || offset > UINT32_MAX - (length - 1) ||
        std::strncmp(value, "bytes ", 6)) return false;
    const char *p = value + 6;
    const auto number = [&p](uint32_t *out) {
        if (*p < '0' || *p > '9') return false;
        uint32_t n = 0;
        while (*p >= '0' && *p <= '9') {
            const uint32_t digit = static_cast<uint32_t>(*p++ - '0');
            if (n > (UINT32_MAX - digit) / 10) return false;
            n = n * 10 + digit;
        }
        *out = n;
        return true;
    };
    uint32_t first = 0, last = 0, total = 0;
    if (!number(&first) || *p++ != '-' || !number(&last) || *p++ != '/' ||
        !number(&total)) return false;
    return !*p && first == offset && last == offset + length - 1 && last < total &&
           (!whole_file || (first == 0 && total == length));
}
} // namespace http_range
