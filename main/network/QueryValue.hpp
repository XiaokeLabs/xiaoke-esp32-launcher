#pragma once
#include <string>

namespace query_value {
// 查询值来自板卡标识、版本或云端分类；按 UTF-8 字节编码，防止
// '&'、'='、'#' 等字符改变请求语义。JSON 转义不能代替 URL 编码。
inline std::string encode(const char *value)
{
    std::string result;
    static constexpr char hex[] = "0123456789ABCDEF";
    if (!value) return result;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(value); *p; ++p) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
            (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.' || *p == '~') result += *p;
        else { result += '%'; result += hex[*p >> 4]; result += hex[*p & 15]; }
    }
    return result;
}
}
