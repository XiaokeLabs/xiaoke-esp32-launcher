#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "../../ui/fonts/language_advances.hpp"
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
#include "../../ui/fonts/device_font_metrics.hpp"
#endif

// 所有板共用同一个 UTF-8 度量，不能用字节数估算中文标题宽度，或在
// 多字节字符中间截断。无效编码只消费一个字节，不越过字符串结尾。
namespace text_metrics {
inline uint32_t next(const char *&text) {
  const auto *bytes = reinterpret_cast<const unsigned char *>(text);
  const uint8_t first = bytes[0];
  if (!first)
    return 0;
  if (first < 0x80) {
    ++text;
    return first;
  }
  const int count = first >= 0xc2 && first <= 0xdf   ? 2
                    : first >= 0xe0 && first <= 0xef ? 3
                    : first >= 0xf0 && first <= 0xf4 ? 4
                                                     : 0;
  if (!count) {
    ++text;
    return 0xfffd;
  }
  uint32_t value = first & (0x7f >> count);
  for (int i = 1; i < count; ++i) {
    if ((bytes[i] & 0xc0) != 0x80) {
      ++text;
      return 0xfffd;
    }
    value = (value << 6) | (bytes[i] & 63);
  }
  if (value < (count == 2   ? 0x80u
               : count == 3 ? 0x800u
                            : 0x10000u) ||
      value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff)) {
    ++text;
    return 0xfffd;
  }
  text += count;
  return value;
}
// snprintf truncates in bytes. Keep only a complete UTF-8 prefix before the
// formatted text is used by a screen renderer or serialized as a JSON string.
inline void trim_invalid_tail(char *text) {
  if (!text)
    return;
  while (*text) {
    const char *end = text;
    const auto codepoint = next(end);
    if (codepoint == 0xfffd && end == text + 1 &&
        static_cast<unsigned char>(*text) >= 0x80) {
      *text = 0;
      return;
    }
    text += end - text;
  }
}
inline int advance(uint32_t codepoint) {
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
  return device_font::advance(codepoint < 32 || codepoint == 127 ? ' ' : codepoint);
#else
  return codepoint < 128 ? 6 : xiaoke_font::language_advance(codepoint, 0);
#endif
}
inline int width(const char *text) {
  int result = 0;
  if (text)
    while (*text)
      result += advance(next(text));
  return result;
}
inline bool wide(const char *text) {
  if (text)
    while (*text)
      if (next(text) >= 128)
        return true;
  return false;
}
inline int height(const char *text) {
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
  (void)text;
  return 12;
#else
  return wide(text) ? 12 : 8;
#endif
}
template <class Advance>
inline void clip(char *out, size_t capacity, const char *text, int limit,
                 Advance glyph_width) {
  if (!out || !capacity)
    return;
  out[0] = 0;
  if (!text || limit <= 0)
    return;
  int full_width = 0;
  for (const char *p = text; *p;)
    full_width += glyph_width(next(p));
  const int ellipsis_width = 3 * glyph_width('.');
  const bool ellipsis = full_width > limit && limit >= ellipsis_width;
  const int available = limit - (ellipsis ? ellipsis_width : 0);
  size_t used = 0;
  int pixels = 0;
  while (*text) {
    const char *start = text;
    const uint32_t codepoint = next(text);
    const size_t bytes = size_t(text - start);
    const int advance = glyph_width(codepoint);
    if (pixels + advance > available ||
        used + bytes + (ellipsis ? 3 : 0) >= capacity)
      break;
    if (codepoint < 32 || codepoint == 127)
      out[used++] = ' ';
    else {
      memcpy(out + used, start, bytes);
      used += bytes;
    }
    pixels += advance;
  }
  if (ellipsis && used + 3 < capacity) {
    memcpy(out + used, "...", 3);
    used += 3;
  }
  out[used] = 0;
}
inline void clip(char *out, size_t capacity, const char *text, int limit) {
  clip(out, capacity, text, limit, advance);
}

template <class Advance>
inline const char *page_end(const char *start, int limit, size_t capacity,
                            Advance glyph_width) {
  const char *end = start;
  int pixels = 0, break_pixels = 0;
  const char *last_break = nullptr;
  while (*end) {
    const char *candidate = end;
    const auto codepoint = next(candidate);
    const int width = glyph_width(codepoint);
    if (pixels + width > limit ||
        size_t(candidate - start) >= capacity)
      break;
    end = candidate;
    pixels += width;
    if (codepoint == ' ' || codepoint == ';' || codepoint == 0xff1b ||
        codepoint == 0x3001) {
      last_break = end;
      break_pixels = pixels;
    }
  }
  // Prefer a complete word or instruction when the rest continues on another
  // page. Long URLs/SSIDs still use character-safe boundaries.
  return *end && last_break && break_pixels >= limit / 2 ? last_break : end;
}
inline const char *page_end(const char *start, int limit, size_t capacity) {
  return page_end(start, limit, capacity, advance);
}

inline size_t page_count(const char *text, int limit, size_t capacity = 128) {
  if (!text || !*text || limit < 12 || capacity < 5)
    return 0;
  size_t count = 0;
  for (const char *p = text; *p; p = page_end(p, limit, capacity))
    ++count;
  return count;
}

// 窄屏按完整字符翻页，而不是永久省略 URL、SSID 或密码的尾部。
// 不分配堆内存；每页由像素宽度和输出容量共同限制。
inline void page(char *out, size_t capacity, const char *text, int limit,
                 uint64_t phase) {
  if (!out || !capacity)
    return;
  out[0] = 0;
  if (!text || !*text || limit < 12 || capacity < 5)
    return;
  size_t count = 0;
  for (const char *p = text; *p; p = page_end(p, limit, capacity))
    ++count;
  size_t selected = size_t(phase % count);
  const char *start = text;
  while (selected--)
    start = page_end(start, limit, capacity);
  const char *end = page_end(start, limit, capacity);
  size_t used = 0;
  while (start < end) {
    const char *previous = start;
    const auto codepoint = next(start);
    if (codepoint < 32 || codepoint == 127)
      out[used++] = ' ';
    else {
      const size_t bytes = size_t(start - previous);
      memcpy(out + used, previous, bytes);
      used += bytes;
    }
  }
  out[used] = 0;
}
} // namespace text_metrics
