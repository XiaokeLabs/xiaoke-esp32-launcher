#pragma once
#include "board.h"
#include "esp_timer.h"
#include "text_metrics.hpp"
#include "startup_sand.hpp"
#include "vertical_reader.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace base_ui {
// One UI-owned line, no task/timer callback or extra framebuffer. The repeated
// copies move left by one pixel every 100 ms, with a two-character gap.
struct FooterMarquee {
  char text[640]{};
  int x = 0, y = 0, width = 0, height = 0, span = 0, last = -1;
  uint16_t foreground = 0, background = 0;
  int64_t epoch = 0;
  bool active = false, used = false, repeat_pause = false;
  static constexpr int64_t kPixelUs = 100000, kInitialHoldUs = 1000000;
  static constexpr int kGap = 24;

  int position(int64_t now) const {
    if (repeat_pause && span > 0) {
      const auto cycle = int64_t(span + kGap) * kPixelUs + kInitialHoldUs;
      const auto phase = std::max<int64_t>(0, now - epoch) % cycle;
      return phase <= kInitialHoldUs ? 0
                                     : int((phase - kInitialHoldUs) / kPixelUs);
    }
    const int64_t elapsed = std::max<int64_t>(0, now - epoch - kInitialHoldUs);
    return span > 0 ? int((elapsed / kPixelUs) % (span + kGap)) : 0;
  }
  void configure(Board &board, int left, int top, int w, int h,
                 const char *value, uint16_t fg, uint16_t bg, int64_t now,
                 bool keep_append = false) {
    char next[sizeof(text)]{};
    snprintf(next, sizeof(next), "%s", value ? value : "");
    text_metrics::trim_invalid_tail(next);
    for (char *p = next; *p; ++p)
      if (static_cast<unsigned char>(*p) < 32 || *p == 127)
        *p = ' ';
    const bool same_box = x == left && y == top && width == w && height == h;
    if (!same_box || strcmp(text, next)) {
      const bool appended = keep_append && same_box && active &&
                            strncmp(next, text, strlen(text)) == 0;
      memcpy(text, next, sizeof(text));
      if (!appended)
        epoch = now;
      last = -1;
    }
    x = left;
    y = top;
    width = w;
    height = h;
    foreground = fg;
    background = bg;
    span = text_metrics::width(text);
    active = board.AllowsTextAnimation() && span > width && width > 0 &&
             text_metrics::height(text) <= height;
    used = true;
  }
  void draw(Board &board, int64_t now) {
    const int offset = position(now);
    const int baseline = y + (height - text_metrics::height(text)) / 2;
    board.DisplayRect(x, y, width, height, background);
    for (int left : {-offset, span + kGap - offset})
      if (left < width && left + span > 0)
        board.DisplayTextClipped(x + left, baseline, text, foreground, x,
                                 x + width);
    last = offset;
  }
  bool animate(Board &board, int64_t now) {
    if (!active || !used || position(now) == last)
      return false;
    draw(board, now);
    board.DisplayFlushRows(y, height);
    return true;
  }
};
inline FooterMarquee footer_marquee;
// Allocate only for visible overflowing lines, never for the whole catalogue.
// This also covers headers, status messages and unselected rows.
inline std::vector<FooterMarquee> line_marquees;
struct ActivityIndicator {
  int x = 0, y = 0, phase = -1;
  uint16_t foreground = 0, background = 0;
  bool visible = false;
  static constexpr int size = 48;
  uint16_t track = 0;
  int diameter = size;
  uint16_t motion = 0;
  int64_t epoch = 0;

  bool draw(Board &board, int64_t now) {
    if (!visible)
      return false;
    const int next = motion ? sand::phase_at(now - epoch) : (now / 125000) % 8;
    if (next == phase)
      return false;
    phase = next;
    board.DisplayRect(x, y, diameter, diameter, background);
    if (motion)
      sand::draw(board, x, y, diameter, foreground, background, motion, phase);
    else
      board.DisplayProgressRing(x, y, diameter, 25 + next * 9, foreground, track, background);
    return true;
  }
};
inline ActivityIndicator activity;
inline void begin_text_frame() {
  footer_marquee.used = false;
  vertical_reader.used = false;
  activity.visible = false;
  for (auto &line : line_marquees)
    line.used = false;
}
inline void finish_text_frame() {
  if (!vertical_reader.used)
    vertical_reader.active = false;
  line_marquees.erase(
      std::remove_if(line_marquees.begin(), line_marquees.end(),
                     [](const FooterMarquee &line) { return !line.used; }),
      line_marquees.end());
}
inline bool scrolling_line(Board &board, int x, int y, int width, int height,
                           const char *value, uint16_t fg, uint16_t bg,
                           bool keep_append = false) {
  if (!board.AllowsTextAnimation() || text_metrics::width(value) <= width ||
      text_metrics::height(value) > height)
    return false;
  auto it = std::find_if(line_marquees.begin(), line_marquees.end(),
                         [=](const FooterMarquee &line) {
                           return !line.used && line.x == x && line.y == y;
                         });
  if (it == line_marquees.end()) {
    // More than any supported screen can display simultaneously.
    if (line_marquees.size() >= 64)
      return false;
    line_marquees.emplace_back();
    it = line_marquees.end() - 1;
  }
  it->repeat_pause = true;
  it->configure(board, x, y, width, height, value, fg, bg,
                esp_timer_get_time(), keep_append);
  it->draw(board, esp_timer_get_time());
  return true;
}
inline bool animate_footer(Board &board) {
  const auto now = esp_timer_get_time();
  const bool spinner = activity.draw(board, now);
  if (spinner)
    board.DisplayFlushRows(activity.y, activity.diameter);
  const bool footer = footer_marquee.animate(board, now);
  bool lines = false;
  for (auto &line : line_marquees)
    lines = line.animate(board, now) || lines;
  return vertical_reader.animate(board, now) || footer || lines || spinner;
}
} // namespace base_ui
