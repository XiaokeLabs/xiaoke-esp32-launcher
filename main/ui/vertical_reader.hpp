#pragma once
#include "board.h"
#include "heading.hpp"
#include "text_metrics.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace base_ui {
// UI-owned paragraph viewport. Only its pixels animate; headers and controls
// remain still. No task, secondary framebuffer, or allocation per animation
// tick.
struct VerticalReader {
  char text[640]{};
  int x = 0, y = 0, width = 0, height = 0, lines = 0, visible = 0, manual = 0,
      anchor = 0, last = -1, font = 12;
  int64_t epoch = 0;
  uint16_t foreground = 0xffff, background = 0;
  bool active = false, used = false;
  static constexpr int kLine = 14;
  static constexpr int64_t kPixelUs = 200000, kStartUs = 1500000,
                           kEndUs = 2500000;

  static int line_height(int size) {
    return size <= 12 ? kLine : std::max(heading_font::height(size), (size * 145 + 50) / 100);
  }
  static const char *line_end(const char *text, int width, int size) {
    return text_metrics::page_end(text, width, 128, [size](uint32_t cp) {
      return size > 12 ? heading_font::advance(cp, size) : text_metrics::advance(cp);
    });
  }
  static int line_count(const char *text, int width, int size) {
    int count = 0;
    for (const char *p = text; p && *p;) {
      const auto *end = line_end(p, width, size);
      if (end == p)
        break;
      ++count;
      p = end;
    }
    return count;
  }
  int scroll_offset(int64_t now) const {
    if (!active)
      return anchor;
    const int step = line_height(font);
    const int span = (lines + 1) * step;
    const int end = std::max(0, (lines - visible) * step - anchor);
    const int64_t cycle = int64_t(span) * kPixelUs + kStartUs + kEndUs;
    int64_t phase = std::max<int64_t>(0, now - epoch) % cycle;
    if (phase < kStartUs)
      return anchor;
    phase -= kStartUs;
    if (phase < int64_t(end) * kPixelUs)
      return anchor + int(phase / kPixelUs);
    phase -= int64_t(end) * kPixelUs;
    if (phase < kEndUs)
      return anchor + end;
    phase -= kEndUs;
    return (anchor + end + int(phase / kPixelUs)) % span;
  }
  int position(int64_t now) const {
    const int offset = scroll_offset(now);
    const int step = line_height(font);
    // Styled glyphs use whole lines so no raster can bleed into the controls.
    return font <= 12 ? offset : offset / step * step;
  }
  void configure(Board &b, int left, int top, int w, int h, const char *value,
                 int offset, uint16_t bg, int64_t now, int size = 12) {
    char next[sizeof(text)]{};
    snprintf(next, sizeof(next), "%s", value ? value : "");
    text_metrics::trim_invalid_tail(next);
    for (char *p = next; *p; ++p)
      if (static_cast<unsigned char>(*p) < 32 || *p == 127)
        *p = ' ';
    const int step = line_height(size);
    const int n = line_count(next, w, size);
    const int capacity = std::max(1, h / step),
              shown = std::min(capacity, std::max(1, n));
    offset = std::clamp(offset, 0, std::max(0, n - shown));
    const int clipped_height = std::min(h, shown * step);
    const bool changed = strcmp(text, next) || x != left || y != top ||
                         width != w || height != clipped_height ||
                         manual != offset || font != size || !active;
    if (changed) {
      memcpy(text, next, sizeof(text));
      epoch = now;
      last = -1;
      anchor = offset * step;
    }
    x = left;
    y = top;
    width = w;
    height = clipped_height;
    lines = n;
    visible = shown;
    manual = offset;
    font = size;
    background = bg;
    active = b.AllowsTextAnimation() && n > shown && w > 0 && h >= 12;
    used = true;
  }
  void draw(Board &b, int64_t now) {
    b.DisplayRect(x, y, width, height, background);
    const int step = line_height(font);
    const int offset = position(now), span = (lines + 1) * step;
    for (int copy = 0; copy < (active ? 2 : 1); ++copy) {
      const int origin = copy * span - offset;
      const char *start = text;
      for (int i = 0; i < lines; ++i) {
        const int row = origin + i * step;
        if (row >= height)
          break;
        const auto *end = line_end(start, width, font);
        if (row + step <= 0) {
          start = end;
          continue;
        }
        char line[128]{};
        memcpy(line, start, size_t(end - start));
        start = end;
        if (font > 12) {
          const int glyph = heading_font::height(font);
          const int top = row + (step - glyph) / 2;
          if (top >= 0 && top + glyph <= height)
            b.DisplayHeading(x, y + top, line, foreground, background, font);
        } else {
          const int glyph = text_metrics::height(line);
          b.DisplayTextClipped(x, y + row + (step - glyph) / 2, line, foreground,
                               x, x + width, y, y + height);
        }
      }
    }
    last = offset;
  }
  bool animate(Board &b, int64_t now) {
    if (!active || !used || position(now) == last)
      return false;
    draw(b, now);
    b.DisplayFlushRows(y, height);
    return true;
  }
};
inline VerticalReader vertical_reader;
} // namespace base_ui
