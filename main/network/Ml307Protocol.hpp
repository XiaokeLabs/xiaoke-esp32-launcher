#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

// ML307 原生 AT 协议的有界解析器；不执行远端字符串，不拼接未经验证的 AT 参数。
namespace ml307 {
inline bool Unsigned(std::string_view text, uint32_t &out) {
  if (text.empty() || text.size() > 10)
    return false;
  uint32_t value = 0;
  for (char c : text) {
    if (c < '0' || c > '9' || value > (UINT32_MAX - uint32_t(c - '0')) / 10)
      return false;
    value = value * 10 + uint32_t(c - '0');
  }
  out = value;
  return true;
}
inline std::string_view Trim(std::string_view text) {
  while (!text.empty() && (text.front() == ' ' || text.front() == '\r'))
    text.remove_prefix(1);
  while (!text.empty() && (text.back() == ' ' || text.back() == '\r'))
    text.remove_suffix(1);
  return text;
}
struct Fields {
  std::array<std::string_view, 8> values{};
  std::array<bool, 8> quoted{};
  size_t count = 0;
  bool Parse(std::string_view text) {
    count = 0;
    while (true) {
      if (count == values.size())
        return false;
      text = Trim(text);
      std::string_view value;
      quoted[count] = !text.empty() && text.front() == '"';
      if (!text.empty() && text.front() == '"') {
        text.remove_prefix(1);
        const auto end = text.find('"');
        if (end == text.npos)
          return false;
        value = text.substr(0, end);
        text = Trim(text.substr(end + 1));
        if (!text.empty() && text.front() != ',')
          return false;
      } else {
        const auto end = text.find(',');
        value = Trim(text.substr(0, end));
        if (value.find('"') != value.npos)
          return false;
        text = end == text.npos ? std::string_view{} : text.substr(end);
      }
      values[count++] = value;
      if (text.empty())
        return true;
      text.remove_prefix(1);
    }
  }
};
inline int Hex(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}
inline bool TcpPayload(const Fields &fields, uint8_t *out, size_t capacity,
                       size_t &length) {
  uint32_t id = 0, count = 0;
  if (fields.count != 4 || fields.values[0] != "rtcp" ||
      !Unsigned(fields.values[1], id) || id != 0 ||
      !Unsigned(fields.values[2], count) || count == 0 || count > capacity ||
      fields.values[3].size() != size_t(count) * 2 || !out)
    return false;
  // 验证整块后再修改输出，避免半包数据被调用方消费。
  for (char c : fields.values[3])
    if (Hex(c) < 0)
      return false;
  for (size_t i = 0; i < count; ++i)
    out[i] = uint8_t(Hex(fields.values[3][2 * i]) * 16 +
                     Hex(fields.values[3][2 * i + 1]));
  length = count;
  return true;
}
inline bool Hostname(std::string_view host) {
  if (host.empty() || host.size() > 253 || host.front() == '.' ||
      host.back() == '.')
    return false;
  size_t label = 0;
  char previous = '.';
  for (char c : host) {
    if (c == '.') {
      if (label == 0 || previous == '-')
        return false;
      label = 0;
    } else {
      if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-') ||
          (label == 0 && c == '-') || ++label > 63)
        return false;
    }
    previous = c;
  }
  return label != 0 && previous != '-';
}
} // namespace ml307
