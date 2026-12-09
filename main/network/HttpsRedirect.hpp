#pragma once
#include <cstring>

namespace https_redirect {
inline constexpr size_t kSignedUrlLimit = 4096;
// 安装流只跟随绝对 HTTPS 地址。拒绝凭据、片段、控制字符和反斜线，
// 防止降级或不同 URL 解析器产生歧义。账号接口完全不跟随跳转。
inline bool safe(const char *url, size_t limit = 512) {
    if (!url || std::strncmp(url, "https://", 8) || !url[8] || url[8] == '/' ||
        url[8] == '?' || std::strlen(url) >= limit) return false;
    const char *authority_end = url + 8 + std::strcspn(url + 8, "/?");
    for (const char *p = url; *p; ++p) {
        const auto c = static_cast<unsigned char>(*p);
        if (c <= 0x20 || c >= 0x7f || c == '\\' || c == '#' ||
            (c == '@' && p < authority_end)) return false;
    }
    return true;
}
} // namespace https_redirect
