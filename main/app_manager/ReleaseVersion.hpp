#pragma once
#include <array>
#include <string_view>

namespace release_version {
inline bool decimal(std::string_view text) {
    if (text.empty()) return false;
    for (char c : text) if (c < '0' || c > '9') return false;
    return true;
}
inline int numeric(std::string_view a, std::string_view b) {
    while (!a.empty() && a.front() == '0') a.remove_prefix(1);
    while (!b.empty() && b.front() == '0') b.remove_prefix(1);
    if (a.size() != b.size()) return a.size() > b.size() ? 1 : -1;
    return a.compare(b);
}
inline bool identifiers(std::string_view text) {
    bool start = true;
    for (char c : text) {
        if (c == '.') {
            if (start) return false;
            start = true;
        } else {
            if (!(c >= '0' && c <= '9') && !(c >= 'A' && c <= 'Z') &&
                !(c >= 'a' && c <= 'z') && c != '-') return false;
            start = false;
        }
    }
    return !start;
}
struct Version { std::array<std::string_view, 3> numbers{}; std::string_view pre; bool valid = false; };
inline Version parse(std::string_view text) {
    Version value;
    if (!text.empty() && text.front() == 'v') text.remove_prefix(1);
    const auto plus = text.find('+');
    if (plus != text.npos && !identifiers(text.substr(plus + 1))) return value;
    text = text.substr(0, plus);
    const auto dash = text.find('-');
    if (dash != text.npos) { value.pre = text.substr(dash + 1); if (!identifiers(value.pre)) return value; text = text.substr(0, dash); }
    for (int i = 0; i < 3; ++i) {
        const auto dot = text.find('.');
        if ((i < 2 && dot == text.npos) || (i == 2 && dot != text.npos)) return value;
        value.numbers[i] = text.substr(0, dot);
        if (!decimal(value.numbers[i])) return value;
        if (i < 2) text.remove_prefix(dot + 1);
    }
    value.valid = true;
    return value;
}
inline bool newer(std::string_view candidate, std::string_view current) {
    auto c = parse(candidate), p = parse(current);
    if (!c.valid || !p.valid) return false;
    for (int i = 0; i < 3; ++i) if (int result = numeric(c.numbers[i], p.numbers[i])) return result > 0;
    if (c.pre == p.pre) return false;
    if (c.pre.empty()) return true;
    if (p.pre.empty()) return false;
    for (;;) {
        const auto cd = c.pre.find('.'), pd = p.pre.find('.');
        const auto ci = c.pre.substr(0, cd), pi = p.pre.substr(0, pd);
        if (ci != pi) {
            const bool cn = decimal(ci), pn = decimal(pi);
            if (cn && pn) {
                if (int result = numeric(ci, pi)) return result > 0;
            } else {
                if (cn != pn) return !cn;
                return ci > pi;
            }
        }
        if (cd == c.pre.npos || pd == p.pre.npos) return cd != c.pre.npos && pd == p.pre.npos;
        c.pre.remove_prefix(cd + 1); p.pre.remove_prefix(pd + 1);
    }
}
}
