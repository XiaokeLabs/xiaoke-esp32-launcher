#include "preview_elements.hpp"
#include "i18n_strings.h"
#pragma once
#include "board.h"
#include "button_names.hpp"
#include "esp_timer.h"
#include "footer_marquee.hpp"
#include "heading.hpp"
#include "setup_qr.hpp"
#include "text_metrics.hpp"
#include "theme.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#if XIAOKE_CARD_ARTWORK
#include "../manifest/card_icon.hpp"
#else
struct CardIcon;
#endif


namespace base_ui {
inline Palette display_palette(const Board &board) {
  const bool mono = board.MonochromeDisplay();
  return palette(mono, mono && !board.AllowsTextAnimation());
}
// Input changes the selected content; unchanged visible text keeps its phase.
inline void reset_text_pages() {}
inline uint16_t line_background = palette(false).background;
// UI-label helper: callers must explicitly identify localized interface text.
// Dynamic app names, prose and statuses never use the compact lookup.
template <class Advance>
inline const char *fitting_label(const char *value, int width, Advance advance) {
  if (!value) return "";
  int full = 0;
  for (const char *p = value; *p;) full += advance(text_metrics::next(p));
  if (full <= width) return value;
  const char *shorter = i18n_compact(value);
  int compact = 0;
  for (const char *p = shorter; *p;) compact += advance(text_metrics::next(p));
  return compact < full ? shorter : value;
}
inline const char *fitting_label(const char *value, int width) {
  return fitting_label(value, width, text_metrics::advance);
}
inline void visible_text(char *out, size_t capacity, const Board &,
                         const char *value, int width, int scale = 1,
                         bool localized = false) {
  if (localized)
    value = fitting_label(value, width / scale);
  text_metrics::clip(out, capacity, value, width / scale);
}
inline void text_in(Board &board, int x, int y, int width, int height,
                    const char *value, uint16_t color, int scale = 1,
                    bool localized = false) {
  if (!value || !*value || scale < 1 || width <= 0 || height <= 0)
    return;
  if (scale > 1 && text_metrics::width(value) * scale > width)
    scale = 1;
  if (localized)
    value = fitting_label(value, width / scale);
  const int line_height = text_metrics::height(value);
  if (scale == 1 && line_height <= height &&
      scrolling_line(board, x, y + (height - line_height) / 2, width,
                     line_height, value, color, line_background))
    return;
  char clipped[128]{};
  visible_text(clipped, sizeof(clipped), board, value, width, scale);
  const int glyph_height = text_metrics::height(clipped) * scale;
  if (glyph_height <= height)
    board.DisplayText(x, y + (height - glyph_height) / 2, clipped, color,
                      scale);
}
struct TextLine {
  const char *value;
  uint16_t color;
  int scale = 1;
};
struct InfoField {
  char label[96]{};
  char value[128]{};
  bool fit_value = false;
  const char *supporting = nullptr;
  StatusTone tone = StatusTone::Notice;
};
// N actual lines have N+1 gaps, including both box edges. Divide the remaining
// pixels between those gaps, with at most one pixel of rounding difference.
// The line's own box is exactly its visible glyph height, hence centered too.
template <size_t N>
bool text_group(Board &board, int x, int y, int width, int height,
                const TextLine (&lines)[N], uint16_t background = 0) {
  if (width <= 0 || height <= 0)
    return false;
  char visible[N][128]{};
  int heights[N]{}, count = 0, ink = 0;
  for (size_t i = 0; i < N; ++i) {
    if (!lines[i].value || !*lines[i].value || lines[i].scale < 1)
      continue;
    visible_text(visible[i], sizeof(visible[i]), board, lines[i].value, width,
                 lines[i].scale);
    if (!*visible[i])
      continue;
    heights[i] =
        text_metrics::height(board.AllowsTextAnimation() ? lines[i].value
                                                         : visible[i]) *
        lines[i].scale;
    ink += heights[i];
    ++count;
  }
  if (!count || ink > height)
    return false;
  int before = 0, ordinal = 0;
  for (size_t i = 0; i < N; ++i) {
    if (!heights[i])
      continue;
    const int top = before + (height - ink) * (++ordinal) / (count + 1);
    if (lines[i].scale != 1 ||
        !scrolling_line(board, x, y + top, width, heights[i], lines[i].value,
                        lines[i].color, background))
      board.DisplayText(x, y + top, visible[i], lines[i].color, lines[i].scale);
    before += heights[i];
  }
  return true;
}
inline void footer_in(Board &board, int x, int y, int width, int height,
                      const char *value, uint16_t color, uint16_t background) {
  line_background = background;
  footer_marquee.configure(board, x, y, width, height, value, color, background,
                           esp_timer_get_time());
  if (footer_marquee.active)
    footer_marquee.draw(board, esp_timer_get_time());
  else
    text_in(board, x, y, width, height, value, color);
}
struct Metrics {
  int header, footer, row, count;
};
struct Typography {
  int title, body, caption, gap, control;
};
constexpr Typography class_typography(ScreenClass size) {
  if (size == ScreenClass::Large) return {28, 20, 16, 8, 48};
  if (size == ScreenClass::Medium) return {22, 16, 14, 6, 40};
  return {18, 14, 12, 4, 32};
}
// Class defaults first, then fit the typography to the usable panel geometry.
// Keep the compact and wide formats usable even when the glass has an inset.
[[gnu::noinline]] inline Typography typography(int w, int h) {
  if (h <= 90 || w < 128) return {12, 12, 12, 2, 16};    // Short OLED/LED panels.
  if (w < 180 || h < 180) return {h >= 220 ? 16 : 12, 12, 12, 2, h < 180 ? 24 : 32};
  if (w >= 600 && h >= 700) return {32, 24, 20, 12, 56}; // Tall wide panels.
  if (w >= 600) return class_typography(ScreenClass::Large);
  if (w < 320) return class_typography(ScreenClass::Small);
  return class_typography(std::max(ScreenClass::Medium, screen_class(w, h)));
}
// Fit complete rows into the usable body without creating a partial card.
// The small remainder is moved into the footer so the card stack reaches the
// footer boundary exactly. A second row is admitted only when its compressed
// height remains readable; otherwise the reference row is retained.
inline void fit_rows(Metrics &m, int height, int target,
                     int minimum_row = 0) {
  const int body = std::max(1, height - m.header - m.footer);
  const int minimum = minimum_row > 0
                          ? minimum_row
                          : std::max(1, target);
  const int floor_count = std::max(1, body / std::max(1, target));
  const int candidate = std::max(1, (body + target - 1) / target);
  const int candidate_row = std::max(1, body / candidate);
  m.count = candidate_row >= minimum ? candidate : floor_count;
  m.row = std::max(1, body / m.count);
  m.footer += body - m.count * m.row;
}
struct Layout {
  int x, y, width, height;
  Metrics items;
  bool cards;
  int columns = 1;
  int radius = 0;
  int card_margin = 0;
  int row_gap = 0;
  int minimum_card_height = 0;
  bool reference_list = false;
  bool round_inset = false;
  int round_list_left = 0;
  const char *footer_notice = nullptr;
  bool notice_replaces_navigation = false;
  bool touch_status = false;
  int countdown_seconds = 0;
  bool cleanup = false;
  int native_control_height = 0;
  int list_notice_height = 0;
  StatusTone inline_tone = StatusTone::Notice;
  [[gnu::always_inline]] bool round() const {
#if !defined(XIAOKE_ROUND_LAYOUT) || XIAOKE_ROUND_LAYOUT
    return radius != 0;
#else
    return false;
#endif
  }
#if !defined(XIAOKE_ROUND_LAYOUT) || XIAOKE_ROUND_LAYOUT
  [[gnu::noinline]] Box span(int top, int lines) const {
    if (!round())
      return {x, top, width, lines};
    // Use the narrower chord at either end of the band. Everything in the
    // returned rectangle, including its touch targets, fits inside the glass.
    const int cy = y + height / 2;
    const int dy = std::max(cy - top, top + lines - cy);
    const int square = radius * radius - dy * dy;
    int low = 0, high = radius;
    while (low < high) {
      const int mid = (low + high + 1) / 2;
      if (mid * mid <= square)
        low = mid;
      else
        high = mid - 1;
    }
    return {x + width / 2 - low, top, 2 * low, lines};
  }
#else
  [[gnu::always_inline]] Box span(int top, int lines) const {
    return {x, top, width, lines};
  }
#endif
  int capacity() const { return columns * items.count; }
  Typography type() const {
    const int side = (radius + 3) * 14 / 10;
    // An inset reduces the safe chord, not the screen's typography tier
    // when the remaining width still fits medium controls and labels.
    if (round_inset && width >= 320 && height >= 220 && side < 280)
      return class_typography(ScreenClass::Medium);
    return round() ? typography(side, side) : typography(width, height);
  }
  int spacing() const { return type().gap; }
  int control_height() const { return native_control_height ? native_control_height : type().control; }
  Box row_band(int index) const {
    const int top = y + items.header;
    // Align every row to the safe width shared by the whole list.
    auto band = span(top, items.row * items.count);
    band.y = top + index * items.row;
    band.height = items.row;
    return band;
  }
  [[gnu::noinline]] Box cell(int index) const {
    const auto row = row_band(index / columns);
    const int gap = columns > 1 ? 2 * spacing() : 0;
    const int margin = reference_list ? card_margin : gap;
    const int available = row.width - 2 * margin - gap * (columns - 1);
    const int column = index % columns;
    if (reference_list) {
      const int width = available / columns;
      return {row.x + margin + column * (width + gap), row.y, width, items.row};
    }
    const int left = column * available / columns;
    const int right = (column + 1) * available / columns;
    return {row.x + gap * (column + 1) + left, row.y, right - left, items.row};
  }
  int card_height(int visible) const {
    const int height = items.row - row_gap;
    const bool compact_last_row = width <= 72 && this->height <= 90;
    return reference_list && compact_last_row && visible < capacity()
        ? std::min(height, minimum_card_height) : height;
  }
  Box card_box(int index, int visible) const {
    auto box = cell(index);
    box.height = card_height(visible);
    if (reference_list)
      box.y = y + items.header + (index / columns) * (box.height + row_gap);
    return box;
  }
  bool draws_cards(bool monochrome) const {
    return cards || (!monochrome && height >= 180);
  }
  Box item_box(int index, int visible, bool monochrome, bool pointer) const {
    const auto bounds = cell(index);
    if (reference_list)
      return height <= 40 ? Box{x, bounds.y, width, bounds.height} : card_box(index, visible);
    if (!draws_cards(monochrome))
      return {bounds.x + 1, bounds.y + 1, bounds.width - 4, bounds.height - 2};
    if (round_list_left)
      return {round_list_left, bounds.y + 2, width - 2 * (round_list_left - x), bounds.height - 4};
    const int gap = spacing();
    const int inset = round() ? (columns == 1 ? 5 : 0) : columns == 1 ? 2 * gap : 0;
    const bool bottom_rail = pointer && !round() && width >= 208 && height >= 220;
    return {bounds.x + inset, bounds.y + 2, bounds.width - 2 * inset,
            bounds.height - (bottom_rail ? 2 * gap : 4)};
  }
  int row_at(int px, int py, int scroll, int total, bool monochrome, bool pointer) const {
    if (px < x || px >= x + width || py < y + items.header ||
        py >= y + items.header + items.count * items.row)
      return -1;
    const int visible = total - scroll;
    const int row = (py - y - items.header) / (card_height(visible) + row_gap);
    const int start = row * columns;
    for (int i = start; i < std::min(start + columns, capacity()) && scroll + i < total; ++i) {
      const auto box = item_box(i, visible, monochrome, pointer);
      if (box.contains(px, py))
        return scroll + i;
    }
    return -1;
  }
};

inline constexpr int kNoticeFooterHeight = 24;

inline Metrics metrics(int height, bool touch = false) {
  Metrics m = height <= 40   ? Metrics{14, 0, height - 14, 1}
              : height <= 64 ? Metrics{14, 14, 28, 1}
              : height <= 80 ? Metrics{16, 16, height - 32, 1}
              : height < 120 ? Metrics{22, touch ? 36 : 24, touch ? 40 : 32, 1}
              : height < 180 ? Metrics{28, touch ? 44 : 24, touch ? 44 : 36, 1}
              : height < 220 ? Metrics{32, touch ? 48 : 28, 48, 1}
              : height < 280 ? Metrics{34, touch ? 48 : 28, 54, 1}
              : height < 400 ? Metrics{36, touch ? 52 : 30, 62, 1}
              : height < 600 ? Metrics{42, touch ? 56 : 34, 72, 1}
                             : Metrics{50, touch ? 60 : 36, 84, 1};
  // The row is a visual target, not a fixed pagination slot.  Fit complete
  // rows into the actual body and absorb the integer remainder into the footer
  // so a page with enough cards never leaves a partial card-sized gap.
  const int minimum = m.row >= 60 ? 56
                    : m.row >= 54 ? 48
                                  : std::max(24, m.row * 2 / 3);
  fit_rows(m, height, m.row, minimum);
  return m;
}
inline int heading_size(const Layout &l, bool mono) {
  const auto type = l.type();
  const int title = mono && type.title == 18 ? 16 : type.title;
  return title > 12 ? std::max(0, std::min(title, l.items.header - 8)) : 0;
}
inline int styled_width(const char *value, int size) {
  if (size <= 0 || size == 12) return text_metrics::width(value);
  int width = 0;
  for (const char *p = value; p && *p;)
    width += heading_font::advance(text_metrics::next(p), size);
  return width;
}
inline int styled_height(int size) {
  return size > 0 && size != 12 ? heading_font::height(size) : 12;
}
inline int label_box_width(const char *label, int size, int preferred, int limit) {
  preferred = std::clamp(preferred, 0, std::max(0, limit));
  const int full = styled_width(label, size);
  if (full <= limit)
    return std::max(preferred, full);
  const int compact = styled_width(i18n_compact(label), size);
  return compact <= limit ? std::max(preferred, compact) : preferred;
}
inline int list_heading_height(int height, int title, int gap) {
  return height <= 90 ? 16 : title + std::max(2 * gap, title > 12 ? 6 : 0);
}
struct ControlLabelFit {
  const char *text;
  int pixels;
  bool fits;
};
inline ControlLabelFit control_label_fit(Box box, const char *text, int size, int preferred_inset,
                                         int minimum_inset) {
  const int width = label_box_width(text, size, box.width - 2 * preferred_inset,
                                    box.width - 2 * minimum_inset);
  const auto *label = fitting_label(text, width, [size](uint32_t cp) {
    return size == 12 ? text_metrics::advance(cp) : heading_font::advance(cp, size);
  });
  const int pixels = styled_width(label, size);
  return {label, std::min(pixels, width), pixels > 0 && pixels <= width && styled_height(size) <= box.height};
}
inline int state_ring_size(Typography type) {
  return type.control == 56 ? 104 : 2 * type.control - 16;
}
[[gnu::noinline]] inline void heading_in(Board &board, int x, int y, int width, int height,
                       const char *value, uint16_t color, uint16_t background,
                       int size, bool localized = false, bool app_title = false) {
  if (app_title) {
    const int pixels = size > 12 && heading_font::height(size) <= height ? size : 12;
    const int extent = pixels > 12 ? heading_font::height(pixels) : 12;
    char clipped[128];
    text_metrics::clip(clipped, sizeof(clipped), value, width, [pixels](uint32_t cp) {
      return pixels == 12 ? text_metrics::advance(cp) : heading_font::advance(cp, pixels);
    });
    board.DisplayHeading(x, y + (height - extent) / 2 - (pixels == 12 ? 3 : 0),
                         clipped, color, background, pixels, true);
    return;
  }
  if (!size || heading_font::height(size) > height) {
    text_in(board, x, y, width, height, value, color, 1, localized);
    return;
  }
  int measured = 0;
  for (const char *p = value; p && *p;) measured += heading_font::advance(text_metrics::next(p), size);
  if (measured > width) {
    const char *shorter = localized
        ? fitting_label(value, width, [size](uint32_t cp) { return heading_font::advance(cp, size); })
        : value;
    int short_width = 0;
    for (const char *p = shorter; *p;) short_width += heading_font::advance(text_metrics::next(p), size);
    if (short_width <= width) value = shorter;
    else {
      // Preserve the action's meaning before trading it for an ellipsis.
      text_in(board, x, y, width, height, value, color, 1, localized);
      return;
    }
  }
  board.DisplayHeading(x, y + (height - heading_font::height(size)) / 2,
                       value, color, background, size);
}
[[gnu::noinline]] inline void centered_value(Board &b, Box box, const char *value,
                                             int size, uint16_t ink, bool smooth = false) {
  if (!value || !*value) return;
  if (styled_height(size) > box.height || styled_width(value, size) > box.width)
    size = 12;
  const int width = std::min(box.width, styled_width(value, size));
  heading_in(b, box.x + (box.width - width) / 2, box.y, width, box.height,
             value, ink, smooth ? line_background : ink, size > 12 ? size : 0);
}
inline Layout layout(int w, int h, bool round, bool pointer,
                     int safe_inset = 0) {
  int x = 0, y = 0;
#if !defined(XIAOKE_ROUND_LAYOUT) || XIAOKE_ROUND_LAYOUT
  if (round) {
    const int diameter = std::min(w, h);
    const int radius = std::max(1, diameter / 2 - std::max(3, safe_inset));
    const int vertical = std::max(0, radius - diameter * 9 / 100);
    x = w / 2 - radius;
    y = h / 2 - vertical;
    w = 2 * radius;
    h = 2 * vertical;
    if (h >= 80) {
      auto items = metrics(h, pointer);
      if (diameter <= 240)
        fit_rows(items, h, 44, 32);
      Layout result{x, y, w, h, items, diameter >= 220, 1, radius};
      result.round_inset = safe_inset > 3;
      if (result.round_inset) {
        const auto type = result.type();
        const auto band = result.span(y + items.header, items.row * items.count);
        const int minimum_card = type.control + 4 * type.body + 2 * type.gap;
        if (band.width >= 2 * minimum_card + 6 * type.gap)
          result.columns = 2;
      }
      return result;
    }
    // The fallback below is the rectangular layout for very small displays.
    w = h = diameter;
    x = y = 0;
  }
#endif
  if (round) {
    const int side = std::min(w, h) * 7 / 10;
    x = (w - side) / 2;
    y = (h - side) / 2;
    w = h = side;
  } else {
    const int inset = std::clamp(safe_inset, 0, (std::min(w, h) - 1) / 2);
    x = y = inset;
    w -= 2 * inset;
    h -= 2 * inset;
  }
  Metrics items = metrics(h, pointer);
  if (w < 200 && items.row > 62) {
    items.row = 62;
    fit_rows(items, h, items.row, items.row >= 60 ? 56 : 48);
  }
  const bool cards = h >= 180 && w >= 180;
  const auto type = typography(w, h);
  const int icon = w < 360 ? std::min(32, type.control) : type.control;
  const int gap = 2 * type.gap;
  const int minimum = icon + 5 * type.body + 3 * type.gap;
  const int columns = cards ? std::max(1, (w - gap) / (minimum + gap)) : 1;
  if (!round && cards && pointer && w >= 208 && h >= 220) {
    items.header = type.title + 3 * type.gap - 2;
    items.footer = type.control + 3 * type.gap;
    const int row = icon + 2 * gap;
    items.count = std::max(1, (h - items.header - items.footer + type.gap) / row);
    items.row = row;
    items.footer = h - items.header - items.count * items.row;
  }
  return {x, y, w, h, items, cards, columns};
}
inline Layout native_layout(const Board &board) {
  return layout(board.DisplayWidth(), board.DisplayHeight(), board.RoundDisplay(),
                board.HasPointer(), board.DisplaySafeInset());
}
inline Layout layout(const Board &board) {
  Layout result = native_layout(board);
  result.native_control_height = result.type().control;
  if (!board.AllowsTextAnimation() && !board.HasPointer()) {
    const int lines = int(text_metrics::page_count(
        navigation_hint(board, true, true), result.width - 8));
    const int maximum = result.height - result.items.header - result.items.row;
    result.items.footer = std::min(
        maximum, std::max(result.items.footer, 16 + std::max(1, lines) * 14));
    const int minimum = result.items.row >= 60
                            ? 56
                            : result.items.row >= 54
                                ? 48
                                : std::max(24, result.items.row * 2 / 3);
    fit_rows(result.items, result.height, result.items.row, minimum);
  }
  if (board.MonochromeDisplay())
    result.columns = result.width >= 400 ? std::max(1, result.width / 192) : 1;
  return result;
}
inline bool touch_toolbar(const Layout &l) {
  if (l.round())
    return l.radius >= 128;
  return l.width >= 180 && l.height >= 150;
}
inline bool list_footer(const Layout &l) {
  return !l.round() && l.width >= 208 && l.height >= 220;
}
inline int list_caption(const Layout &l, const Board &board) {
#if CONFIG_ESPTOOLPY_FLASHSIZE_4MB
  (void)l;
  (void)board;
  return 12;
#else
  return board.MonochromeDisplay() && !board.AllowsTextAnimation() && l.width < 320 ? 12 : l.type().caption;
#endif
}
inline int notice_height(const Layout &l, const char *notice, int width) {
  const int size = l.type().body;
  const int line = styled_height(size);
  if (!notice)
    return line;
  const auto advance = [size](uint32_t cp) {
    return size > 12 ? heading_font::advance(cp, size) : text_metrics::advance(cp);
  };
  const auto *label = fitting_label(notice, width, advance);
  const int lines = std::clamp(VerticalReader::line_count(label, width, size), 1, 3);
  return line + (lines - 1) * VerticalReader::line_height(size);
}
[[gnu::noinline]] inline Layout catalog_layout(Layout l, const Board &board,
                                             const char *notice, bool root_view = false,
                                             bool touch_voice = false) {
  const bool touch = board.HasPointer();
  l.touch_status = touch && root_view && (l.height > 90 || has_column_pages(board));
  const bool compact_root_footer = !touch && root_view && !notice && l.height > 90 &&
                                   !show_column_key_hint(board, root_view);
  const int touch_status_height = l.touch_status ? styled_height(l.type().body) : 0;
  if (l.round()) {
    if (l.width < 200)
      fit_rows(l.items, l.height, 30, 24);
    const int heading_height = l.items.header - 2;
    int reserve = l.touch_status
        ? std::max(l.items.footer, l.control_height() + l.type().gap + touch_status_height)
        : compact_root_footer ? std::max(l.items.footer, kNoticeFooterHeight)
        : touch && !touch_voice ? l.spacing() : l.items.footer;
    if (notice && l.height > 90) {
      l.list_notice_height = notice_height(l, notice, l.span(l.y, l.height).width);
      reserve += l.list_notice_height + l.spacing();
    }
    // Notices and controls change the number of complete rows rather than
    // stretching a smaller number of cards to fill the available height.
    const int body = std::max(1, l.height - l.items.header - reserve);
    l.items.row = std::min(l.items.row, body);
    l.items.count = std::max(1, body / l.items.row);
    l.items.footer = l.height - l.items.header - l.items.count * l.items.row;
    if (l.cards && root_view && l.columns == 1) {
      const int ink = std::max(styled_height(heading_size(l, board.MonochromeDisplay())),
                               styled_height(list_caption(l, board)));
      const auto heading = l.span(l.y + (heading_height - ink) / 2, ink);
      const auto card = l.item_box(0, l.capacity(), board.MonochromeDisplay(), touch);
      l.round_list_left = std::max(heading.x + l.spacing(), card.x);
    }
    return l;
  }
  if (l.height <= 40) {
    l.reference_list = true;
    l.card_margin = 2;
    l.items = {16, 0, l.height - 16, 1};
    return l;
  }
  l.x = board.DisplaySafeInset();
  l.width = board.DisplayWidth() - 2 * l.x;
  const auto t = l.type();
  const bool mono = board.MonochromeDisplay();
  const bool short_screen = l.height <= 90;
  const int gap = t.gap * 2;
  const int margin = l.width < 180 || l.height < 180 ? t.gap : gap;
  const int icon = l.height >= 160 && l.width - 2 * margin >= 140
      ? l.width < 360 ? 32 : std::max(32, t.control) : 0;
  const bool static_display = !board.AllowsTextAnimation();
  const bool static_short = static_display && l.height < 160;
  const int minimum_width = static_short ? 160
      : (icon ? icon + t.gap : 0) + t.body * 5 + 2 * t.gap;
  l.columns = std::max(1, (l.width - 2 * margin + gap) / (minimum_width + gap));
  l.card_margin = margin;
  l.reference_list = true;
  l.cards = true;
  l.row_gap = l.height < 180 ? t.gap : gap;
  const int control = touch ? ((touch_voice || l.touch_status ? l.control_height() : 0) + touch_status_height)
                    : show_column_key_hint(board, root_view) ? styled_height(t.caption)
                    : compact_root_footer ? kNoticeFooterHeight : 0;
  const int header = list_heading_height(l.height, mono && t.title == 18 ? 16 : t.title, t.gap);
  const int base_top = header + t.gap;
  l.list_notice_height = notice && !short_screen ? notice_height(l, notice, l.width - 2 * margin) : 0;
  const int top = base_top;
  const int notice_reserve = l.list_notice_height ? l.list_notice_height + t.gap : 0;
  const int bottom = std::max(top + 12, l.height - (control ? control + 3 * t.gap : t.gap) - notice_reserve);
  const int minimum = static_short && root_view ? 28
      : std::max(icon, t.body + (l.height >= 160 ? t.caption + t.gap : 0)) + 2 * t.gap;
  l.minimum_card_height = minimum;
  const int regular_control = touch && l.width >= 208 && l.height >= 220
      ? l.control_height() + touch_status_height : control;
  const int regular_body = l.width < 180 || l.height < 180 ? bottom - top
      : std::max(12, l.height - base_top - (regular_control ? regular_control + 3 * t.gap : t.gap));
  const int regular_count = std::max(1, (regular_body + l.row_gap) / (minimum + l.row_gap));
  // Retain the agreed short-display rows, square e-paper cards, and 240x240
  // touch targets.
  const bool approved_taller_cards = (l.height == 64 && l.width <= 128) || (touch && l.width == 240 && l.height == 240) ||
        (mono && static_display && l.width == 200 && l.height == 200);
  const int card_limit = approved_taller_cards ? minimum + t.gap : minimum;
  const int height = std::min(card_limit, (regular_body + l.row_gap) / regular_count - l.row_gap);
  const int stride = std::max(1, std::min(height + l.row_gap, l.height - top));
  const int count = std::max(1, std::min((bottom - top + l.row_gap) / stride,
                                          (l.height - top) / stride));
  l.items = {top, l.height - top - count * stride, stride, count};
  return l;
}
struct PageHeader {
  Box row;
  int size;
  bool divider;
};
inline PageHeader page_header(const Board &b) {
  const auto native = native_layout(b);
  const auto type = native.type();
  const int size = b.MonochromeDisplay() && type.title == 18 ? 16 : type.title;
  const int height = native.round() ? native.items.header - 2
      : std::min(native.items.header, list_heading_height(native.height, size, type.gap));
  auto row = native.span(native.y, height);
  const int inset = native.height <= 40 ? 2
      : native.round() || native.width < 180 || native.height < 180 ? type.gap : 2 * type.gap;
  row.x += inset;
  row.width -= 2 * inset;
  return {row, styled_height(size) <= height ? size : 12, native.height > 40};
}
inline void draw_page_title(Board &b, const PageHeader &header, int x, int width,
                            const char *title, uint16_t ink, uint16_t background,
                            bool localized, bool app_title = false, const char *role = "title") {
  if (width <= 0 || !title || !*title)
    return;
  const auto row = header.row;
  const int size = header.size;
  preview_element(role, x, row.y, width, row.height, title, size, ink);
  if (size == 12 || app_title) {
    heading_in(b, x, row.y, width, row.height, title, ink, background,
               size > 12 ? size : 0, localized, app_title);
    return;
  }
  const auto advance = [size](uint32_t cp) { return heading_font::advance(cp, size); };
  char clipped[128];
  text_metrics::clip(clipped, sizeof(clipped), localized ? fitting_label(title, width, advance) : title,
                     width, advance);
  heading_in(b, x, row.y, width, row.height, clipped, ink, background, size);
}
inline void draw_page_divider(Board &b, const PageHeader &header, const Palette &colors) {
  if (!header.divider)
    return;
  const auto row = header.row;
  const int y = row.y + row.height - 1;
  preview_element("header-divider", row.x, y, row.width, 1, "", 0, colors.line);
  b.DisplayRect(row.x, y, row.width, 1, colors.line);
}
inline void draw_page_heading(Board &b, const PageHeader &header, const char *title,
                              const Palette &colors) {
  draw_page_title(b, header, header.row.x, header.row.width, title, colors.text, colors.background, true);
  draw_page_divider(b, header, colors);
}
inline Box compact_footer_slot(const Layout &l, int index) {
  const int top = l.y + l.height - l.items.footer + 16;
  const int height = l.items.footer - (l.round() ? 26 : 16);
  const auto band = l.span(top, height);
  if (l.round()) {
    const int center = band.width * 2 / 5;
    const int side = (band.width - center) / 2;
    return {index == 0 ? band.x : index == 1 ? l.x + (l.width - center) / 2
                                            : band.x + band.width - side,
            band.y, index == 1 ? center : side, band.height};
  }
  const int left = band.width * index / 3, right = band.width * (index + 1) / 3;
  return {band.x + left, band.y, right - left, height};
}
inline void wrapped_in(Board &board, int x, int y, int width, int height,
                       const char *value, uint16_t color, bool centered = false) {
  const int count = int(text_metrics::page_count(value, width));
  int ink = 0;
  for (int i = 0; i < count; ++i) {
    char line[128]{};
    text_metrics::page(line, sizeof(line), value, width, i);
    ink += text_metrics::height(line);
  }
  if (!count || ink > height) {
    text_in(board, x, y, width, height, value, color);
    return;
  }
  int before = 0;
  for (int i = 0; i < count; ++i) {
    char line[128]{};
    text_metrics::page(line, sizeof(line), value, width, i);
    const int top = before + (height - ink) * (i + 1) / (count + 1);
    const int offset = centered ? (width - text_metrics::width(line)) / 2 : 0;
    board.DisplayText(x + offset, y + top, line, color, 1);
    before += text_metrics::height(line);
  }
}
inline Box column_key_hint_box(const Board &board, const Layout &l, int caption) {
  const int gap = l.spacing();
  const int inset = l.round() ? std::max(2 * gap, l.items.footer / 2) : 2 * gap;
  const char *label = column_key_hint(board);
  int height = styled_height(caption);
  if (!board.AllowsTextAnimation() && !l.round() && text_metrics::width(label) > l.width - 4 * gap)
    height += gap;
  const auto band = l.span(l.y + l.height - inset - height, height);
  return {band.x + 2 * gap, band.y, band.width - 4 * gap, band.height};
}
struct ColumnKeyPressFeedback {
  Box underline{};
  uint16_t accent = 0, background = 0;
  bool shown = false;

  void Set(Board &board, bool pressed) {
    if (underline.width <= 0 || shown == pressed)
      return;
    shown = pressed;
    board.DisplayRect(underline.x, underline.y, underline.width, underline.height,
                      pressed ? accent : background);
    board.DisplayFlushRows(underline.y, underline.height);
  }
};
inline ColumnKeyPressFeedback column_key_press_feedback;
inline void draw_column_key_hint(Board &board, const Layout &l, const Palette &colors, int caption) {
  if (l.notice_replaces_navigation)
    return;
  const char *label = column_key_hint(board);
  const auto box = column_key_hint_box(board, l, caption);
  const int underline_y = box.y + box.height + 1;
  if (board.SupportsPartialFlush() && board.AllowsTextAnimation() && underline_y + 2 <= l.y + l.height) {
    const auto band = l.span(underline_y, 2);
    const int left = std::max(box.x, band.x);
    const int right = std::min(box.x + std::min(box.width, styled_width(label, caption)), band.x + band.width);
    column_key_press_feedback = {{left, underline_y, right - left, 2}, colors.accent, colors.background};
  }
  preview_element("column-key-hint", box.x, box.y, box.width, box.height, label, caption);
  if (styled_width(label, caption) <= box.width)
    heading_in(board, box.x, box.y, box.width, box.height, label, colors.muted,
               colors.muted, caption > 12 ? caption : 0);
  else if (board.AllowsTextAnimation())
    footer_in(board, box.x, box.y, box.width, box.height, label, colors.muted, colors.background);
  else
    wrapped_in(board, box.x, box.y, box.width, box.height, label, colors.muted);
}
inline void surface(Board &board, Box box, uint16_t color, uint16_t background,
                    int radius) {
  if (board.MonochromeDisplay() || radius == 0) {
    board.DisplayRect(box.x, box.y, box.width, box.height, color);
    return;
  }
  board.DisplayRoundedRect(box.x, box.y, box.width, box.height, radius, color, background);
}
inline int attention_space(Box box) {
  return 2 * std::clamp(box.height / 6, 2, 5) + std::clamp(box.height / 3, 4, 16);
}
inline void draw_attention(Board &board, Box box, uint16_t mono_ink) {
  const int radius = std::clamp(box.height / 6, 2, 5);
  const int x = box.x + box.width - attention_space(box) + radius;
  const int y = box.y + box.height / 2;
  const auto disk = [&](int r, uint16_t ink) {
    for (int dy = -r; dy <= r; ++dy) {
      int dx = r;
      while (dx * dx + dy * dy > r * r + r / 2) --dx;
      board.DisplayRect(x - dx, y + dy, 2 * dx + 1, 1, ink);
    }
  };
  if (board.MonochromeDisplay()) {
    disk(radius, mono_ink);
    return;
  }
#if defined(XIAOKE_UI_DARK) && XIAOKE_UI_DARK
  constexpr auto red = rgb565(0xff4245);
#else
  constexpr auto red = rgb565(0xff383c);
#endif
  disk(radius, rgb565(0xffffff));
  disk(radius - 1, red);
}
[[gnu::noinline]] inline void draw_app_icon(Board &b, Box box, const CardIcon *art) {
  const auto c = palette(false);
  preview_element("icon", box.x, box.y, box.width, box.height);
#if XIAOKE_CARD_ARTWORK
  if (art && art->state == CardIcon::Available &&
      b.DisplayAppThumbnail(box.x, box.y, box.width, *art)) return;
  if (art && art->state != CardIcon::Missing) {
    surface(b, box, c.line, c.background, box.width / 4);
    const int width = std::max(4, box.width / 4);
    b.DisplayRect(box.x + (box.width - width) / 2, box.y + box.height / 2,
                  width, std::max(1, box.width / 32), c.muted);
    return;
  }
#else
  (void)art;
#endif
  // All tiles share the same two edge inks in the 16-color framebuffer.
  surface(b, box, c.primary, c.background, box.width / 4);
  const int unit = box.width / 8;
  const int x = box.x + box.width / 2, y = box.y + box.height / 2;
  const auto rect = [&](int left, int top, int width, int height) {
    b.DisplayRect(x + left * unit / 2, y + top * unit / 2,
                  width * unit / 2, height * unit / 2, c.on_primary);
  };
  rect(-3, -3, 2, 2); rect(1, -3, 2, 2);
  rect(-3, 1, 2, 2); rect(1, 1, 2, 2);
}
inline Box touch_back_box(const Layout &l, bool browse = false) {
  const int width = browse ? std::min(l.items.header, l.height <= 90 ? 16 : l.type().title + 2 * l.spacing())
                           : l.items.header;
  return {l.span(l.y, l.items.header).x, l.y,
          browse || touch_toolbar(l) ? width : 0, l.items.header - 1};
}
inline Box touch_voice_box(const Layout &l) {
  if (!touch_toolbar(l))
    return compact_footer_slot(l, 1);
  const int height = std::min(l.control_height(), l.items.footer - 18);
  const auto band = l.span(l.y + l.height - height - 2, height);
  const int width = std::min(band.width, l.width / 3);
  return {band.x + (band.width - width) / 2, band.y, width, height};
}
inline Box touch_list_voice_box(const Layout &l) {
  const auto type = l.type();
  const int height = l.control_height();
  const int y = l.y + l.height - height - type.gap;
  const auto band = l.span(y, height);
  const int label_width = std::max(styled_width(i18n_text("Voice apps"), type.caption),
                                   styled_width(i18n_text("End voice"), type.caption));
  const int width = std::min(std::max(160, label_width + 2 * type.gap), band.width - 2 * type.gap);
  return {band.x + (band.width - width) / 2, y, width, band.height};
}
inline Box cleanup_control_box(const Layout &l, bool voice = false, bool microphone = false) {
  const auto type = l.type();
  const int gap = l.height <= 40 ? 0 : type.gap;
  const int height = l.control_height();
  const auto band = l.span(l.y + l.height - height - gap, height);
  const int margin = l.height <= 40 ? 2 : 2 * gap;
  const int width = band.width - 2 * margin;
  if (!voice)
    return {band.x + margin, band.y, width, band.height};
  const int split = (width - gap) / 2;
  return microphone ? Box{band.x + margin + split + gap, band.y, width - split - gap, band.height}
                    : Box{band.x + margin, band.y, split, band.height};
}
inline Layout cleanup_layout(Layout l) {
  l.cleanup = true;
  const int bottom = cleanup_control_box(l).y;
  if (l.height <= 40)
    l.items.header = 0;
  const int notice_reserve = l.list_notice_height ? l.list_notice_height + l.spacing() : 0;
  const int body = std::max(1, bottom - l.y - l.items.header - notice_reserve);
  l.items.row = std::min(l.items.row, body);
  l.items.count = std::max(1, body / l.items.row);
  l.items.footer = l.height - l.items.header - l.items.count * l.items.row;
  return l;
}
inline Box touch_notice_box(const Layout &l, int caption, int bottom = -1) {
  const int height = styled_height(caption);
  const int edge = bottom < 0 ? touch_list_voice_box(l).y : bottom;
  return l.span(edge - height, height);
}
inline void draw_back_chevron(Board &board, Box box, int title_center) {
  const auto colors = display_palette(board);
  preview_element("header-back", box.x, box.y, box.width, box.height, i18n_text("BACK"));
  const int x = box.x + box.width / 2;
  for (int dy = -5; dy <= 5; ++dy)
    board.DisplayRect(x - 3 + std::abs(dy), title_center + dy, 2, 1, colors.accent);
}
struct Row {
  char title[96]{};
  char subtitle[128]{};
  const CardIcon *art = nullptr;
  bool app = false;
  bool selected = false;
  // Read-only rows use a quiet information layout instead of a tappable card.
  bool interactive = true;
  bool localized_title = false;
  bool placeholder = false;
  bool attention = false;
#ifdef XIAOKE_PREVIEW_ELEMENTS
  const char *preview_role = nullptr;
#endif
};

struct FieldCopy {
  Box box;
  int label_height;
  int value_height;
};

inline int field_line_height(const char *value, int width, int size) {
  if (styled_width(value, size) <= width)
    return styled_height(size);
  if (width <= 0 || VerticalReader::line_count(value, width, size) != 2)
    return 0;
  return styled_height(size) + VerticalReader::line_height(size);
}

inline FieldCopy info_row_copy(Box cell, int screen_height, const Row &row, Typography type) {
  const int padding = screen_height <= 90 ? 5 : 14;
  const int limit = cell.width - padding - 1;
  Box copy{cell.x + padding, cell.y + 2, cell.width - 2 * padding, cell.height - 4};
  copy.width = std::min(limit, std::max({copy.width, styled_width(row.title, type.body),
                                        styled_width(row.subtitle, type.caption)}));
  return {copy, field_line_height(row.title, copy.width, type.body),
          field_line_height(row.subtitle, copy.width, type.caption)};
}

inline bool field_copy_fits(const FieldCopy &field) {
  return field.label_height && field.value_height &&
         field.label_height + field.value_height <= field.box.height;
}

inline void draw_field_lines(Board &b, Box box, const char *value, int size, uint16_t ink) {
  const int glyph = styled_height(size);
  for (int y = box.y; *value && y + glyph <= box.y + box.height; y += VerticalReader::line_height(size)) {
    const auto *end = VerticalReader::line_end(value, box.width, size);
    if (end == value)
      break;
    char line[128]{};
    memcpy(line, value, size_t(end - value));
    heading_in(b, box.x, y, box.width, glyph, line, ink, ink, size > 12 ? size : 0);
    value = end;
  }
}

inline int card_title_width(Box card, int gap, const char *title, int size) {
  return label_box_width(title, size, card.width - 2 * gap, card.width - gap - 1);
}

// Keep a consistent type size for app names. Long names use an ellipsis.
[[gnu::noinline]] inline bool app_text_group(Board &b, int x, int y, int width, int height,
                           const Row &row, uint16_t title_color,
                           uint16_t description_color, bool compact,
                           int title_size, uint16_t background, int caption = 12) {
#if !CONFIG_ESPTOOLPY_FLASHSIZE_4MB
  const int styled_block = title_size + (*row.subtitle ? 2 * caption - 8 : 0);
  if (caption > 12 && title_size > 12 && styled_block <= height && heading_font::height(title_size) <= height) {
    const int gap = caption - 8;
    const int block = title_size + (*row.subtitle ? caption + gap : 0);
    const int top = y + (height - block) / 2;
    const auto draw = [&](const char *value, int y, int size, uint16_t ink) {
      char clipped[128];
      text_metrics::clip(clipped, sizeof(clipped), value, width,
                         [size](uint32_t cp) { return heading_font::advance(cp, size); });
      b.DisplayHeading(x, y - 3, clipped, ink, background, size, row.app);
    };
    if (row.localized_title)
      heading_in(b, x, top - 3, width, heading_font::height(title_size), row.title,
                 title_color, background, title_size, true, row.app);
    else
      draw(row.title, top, title_size, title_color);
    if (*row.subtitle) {
      // One blend per caption color keeps the same inks over all cards.
      const int baseline = top + title_size + gap;
      char clipped[128];
      text_metrics::clip(clipped, sizeof(clipped), row.subtitle, width,
                         [caption](uint32_t cp) { return heading_font::advance(cp, caption); });
      b.DisplayHeading(x, baseline - 3, clipped, description_color, background, caption);
    }
    return true;
  }
#else
  (void)caption;
#endif
  char description[3][128]{};
  if (row.app && title_size && heading_font::height(title_size) > height)
    title_size = 0;
  const int app_title_height = title_size ? heading_font::height(title_size) : 12;
  int maximum = compact ? 0 : height >= 80 ? 3 : height >= 56 ? 2 : 1;
  if (row.app)
    maximum = std::min(maximum, std::max(0, (height - app_title_height + 2) / 14));
  int count = 0;
  const char *remaining = row.subtitle;
  for (int i = 0; i < maximum && *remaining; ++i) {
    // All card previews are static; the full summary has its own reader.
    const bool last = i + 1 == maximum;
    const char *end =
        last ? remaining + strlen(remaining)
             : text_metrics::page_end(remaining, width, sizeof(description[i]));
    const auto length =
        std::min<size_t>(end - remaining, sizeof(description[i]) - 1);
    memcpy(description[i], remaining, length);
    text_metrics::trim_invalid_tail(description[i]);
    if (last) {
      char clipped[128];
      text_metrics::clip(clipped, sizeof(clipped), description[i], width);
      strcpy(description[i], clipped);
    }
    remaining = end;
    ++count;
  }
  constexpr int description_line = 12;
  const int description_height = count ? count * 14 - 2 : 0;
  char visible_title[128]{};
  const char *body_title = row.localized_title ? fitting_label(row.title, width)
                                              : row.title;
  const int required_title = heading_font::height(title_size);
  if (!row.app && title_size && required_title + description_height + (count ? 4 : 0) > height)
    title_size = height >= 22 + description_height + 4 ? 16 : 0;
  if (row.localized_title && title_size) {
    const auto advance = [title_size](uint32_t cp) { return heading_font::advance(cp, title_size); };
    if (styled_width(fitting_label(row.title, width, advance), title_size) > width)
      title_size = 0;
  }
  if (title_size) {
    const auto advance = [title_size](uint32_t cp) { return heading_font::advance(cp, title_size); };
    text_metrics::clip(visible_title, sizeof(visible_title),
                       row.localized_title ? fitting_label(row.title, width, advance) : row.title,
                       width, advance);
  } else
    text_metrics::clip(visible_title, sizeof(visible_title), body_title, width);
  const int title_height = title_size ? std::min(height, heading_font::height(title_size))
                                     : text_metrics::height(visible_title);
  if (title_height + description_height > height)
    return false;
  const int spare = height - title_height - description_height;
  const int inner = count ? std::min(spare, 3) : 0;
  const int outer = (spare - inner) / 2;
  if (title_size)
    b.DisplayHeading(x, y + outer + (title_height - heading_font::height(title_size)) / 2,
                     visible_title, title_color, background, title_size, row.app);
  else if (row.app)
    b.DisplayHeading(x, y + outer - 3, visible_title, title_color, background, 12, true);
  else if (!row.localized_title ||
           !scrolling_line(b, x, y + outer, width, title_height, body_title, title_color, background))
    b.DisplayText(x, y + outer, visible_title, title_color, 1);
  int top = y + outer + title_height + inner;
  for (int i = 0; i < count; ++i) {
    b.DisplayText(x, top + (description_line - text_metrics::height(description[i])) / 2,
                  description[i], description_color, 1);
    top += description_line + 2;
  }
  return true;
}

// 商店、详情、安装确认、设置和错误恢复使用同一布局和命中区域。
// 横屏显示完整卡片，窄屏增加文字区域，OLED 保持高对比；所有列表都可滚动。
inline int status_header_bottom(const PageHeader &header) {
  return header.row.y + header.row.height;
}

inline int status_group_top(Box area, int group_height, int display_height, int anchor_start) {
  constexpr int golden_section = 382;
  const int anchor = anchor_start + ((display_height - anchor_start) * golden_section + 500) / 1000;
  const int group_anchor = (group_height * golden_section + 500) / 1000;
  const int top = std::clamp(anchor - group_anchor, area.y,
                             area.y + std::max(0, area.height - group_height));
  preview_element("status-placement", area.x, area.y, area.width, area.height,
                  "", group_height, top, anchor_start);
  return top;
}

inline void status_ring(Board &b, Box area, int top, int diameter, const Palette &colors,
                        int percent = -1, bool finishing = false, uint16_t motion = 0) {
  const int x = area.x + (area.width - diameter) / 2;
  if (finishing || percent >= 0) {
    b.DisplayProgressRing(x, top, diameter, finishing ? 100 : percent,
                          finishing ? colors.line : colors.accent, colors.line, colors.background);
  } else {
    const auto now = esp_timer_get_time();
    const auto epoch = motion && activity.motion == motion ? activity.epoch : now;
    activity = {x, top, -1, colors.accent, colors.background, true, colors.line, diameter, motion, epoch};
    activity.draw(b, now);
  }
}

struct StatusCopy {
  const char *text;
  int size;
  int lines;
  int height() const {
    return lines ? styled_height(size) + (lines - 1) * VerticalReader::line_height(size) : 0;
  }
};
inline StatusCopy fit_status_copy(const char *text, Box area, int preferred) {
  if (!text || !*text || area.width <= 0 || area.height < 12)
    return {"", preferred, 0};
  for (int size : {preferred, 12}) {
    const auto advance = [size](uint32_t cp) {
      return size > 12 ? heading_font::advance(cp, size) : text_metrics::advance(cp);
    };
    const auto *label = fitting_label(text, area.width, advance);
    const int count = VerticalReader::line_count(label, area.width, size);
    const StatusCopy copy{label, size, count};
    if (copy.height() <= area.height)
      return copy;
  }
  const int capacity = 1 + (area.height - 12) / VerticalReader::line_height(12);
  return {fitting_label(text, area.width), 12, capacity};
}
inline void draw_status_copy(Board &b, Box area, int top, StatusCopy copy, uint16_t ink,
                             bool centered = true) {
  const auto advance = [size = copy.size](uint32_t cp) {
    return size > 12 ? heading_font::advance(cp, size) : text_metrics::advance(cp);
  };
  for (int row = 0; row < copy.lines && *copy.text; ++row) {
    char line[128]{};
    if (row + 1 == copy.lines) {
      text_metrics::clip(line, sizeof(line), copy.text, area.width, advance);
    } else {
      const auto *end = text_metrics::page_end(copy.text, area.width, sizeof(line), advance);
      if (end == copy.text)
        break;
      memcpy(line, copy.text, end - copy.text);
      copy.text = end;
    }
    const int height = styled_height(copy.size);
    const int y = top + row * VerticalReader::line_height(copy.size);
    if (centered)
      centered_value(b, {area.x, y, area.width, height}, line, copy.size, ink);
    else
      heading_in(b, area.x, y, area.width, height, line, ink, ink, copy.size > 12 ? copy.size : 0);
  }
}

[[gnu::noinline]] inline void content_status(Board &b, Box area, const char *label,
                                           bool loading, const Palette &colors,
                                           Typography type, int anchor_start) {
  const int diameter = state_ring_size(type);
  const auto copy = fit_status_copy(label, area, type.body);
  const int gap = 2 * type.gap;
  const bool spinner = loading && !b.MonochromeDisplay() &&
      b.AllowsTextAnimation() && area.width >= diameter && area.height >= diameter + gap + copy.height();
  line_background = colors.background;
  preview_element("placeholder", area.x, area.y, area.width, area.height, copy.text, copy.size);
  const int group_height = copy.height() + (spinner ? diameter + gap : 0);
  int top = status_group_top(area, group_height, b.DisplayHeight(), anchor_start);
  if (spinner) {
    status_ring(b, area, top, diameter, colors);
    top += diameter + gap;
  }
  draw_status_copy(b, area, top, copy, colors.text);
}
inline void draw_inline_status(Board &b, Box band, const char *label, int size, uint16_t ink,
                               const char *role = "notice") {
  const auto copy = fit_status_copy(label, band, size);
  if (!copy.lines)
    return;
  preview_element(role, band.x, band.y, band.width, band.height, label, copy.size, ink);
  if (copy.lines == 1 && copy.size == 12 &&
      scrolling_line(b, band.x, band.y, band.width, band.height, copy.text, ink,
                     line_background, true))
    return;
  draw_status_copy(b, band, band.y + (band.height - copy.height()) / 2, copy, ink, false);
}
[[gnu::noinline]] inline void draw_footer_notice(Board &board, const Layout &l, const Palette &colors,
                                                  int notice_bottom = -1) {
  if (!l.footer_notice)
    return;
  const auto draw = [&](Box band, int inset) {
    const int width = band.width - 2 * inset;
    int size = native_layout(board).type().body;
#if !CONFIG_ESPTOOLPY_FLASHSIZE_4MB
    if (l.countdown_seconds) {
      const int candidate = l.touch_status ? list_caption(l, board) : 16;
      if (styled_height(candidate) <= band.height && styled_width(l.footer_notice, candidate) <= width)
        size = candidate;
    }
#endif
    draw_inline_status(board, {band.x + inset, band.y, width, band.height}, l.footer_notice, size,
                       status_ink(colors, l.inline_tone), l.countdown_seconds ? "startup-countdown" : "notice");
  };
  if (l.touch_status) {
    draw(touch_notice_box(l, native_layout(board).type().body, notice_bottom), 3);
    return;
  }
  const int y = l.y + l.height - (l.notice_replaces_navigation ? kNoticeFooterHeight : 0);
  // A detail screen reserves the footer by shortening its layout. Use the
  // full panel's chord for the notice, including on round displays.
  auto panel = l;
  if (l.round() && !l.notice_replaces_navigation)
    panel.height += kNoticeFooterHeight;
  draw(panel.span(y + 1, kNoticeFooterHeight - 1), 8);
}

enum class ActionStyle { Secondary, Primary, Destructive, ConfirmRemove, Cancel, Back };
struct ActionLabel {
  char text[96]{};
  ActionStyle style = ActionStyle::Secondary;
  bool attention = false;
};
inline void draw_action(Board &b, Box box, const char *label, ActionStyle style,
                        const Palette &colors, bool selected = false, int caption = 0, bool attention = false);
inline void draw_touch_footer(Board &b, const Layout &l, bool voice) {
  if (voice)
    draw_action(b, touch_voice_box(l), i18n_text("HOLD MIC"), ActionStyle::Secondary, display_palette(b));
}

template <class GetRow>
void render(Board &b, const char *heading, const char *status, int selected,
            int total, int scroll, GetRow get_row, bool voice = false,
            int app_total = -1, bool root_view = false,
            int app_position = -1, bool localized_heading = true,
            bool loading = false,
            const char *header_status = nullptr, const Layout *catalog = nullptr,
            bool voice_active = false) {
  const Layout l = catalog ? *catalog : layout(b);
  const int y0 = l.y, h = l.height;
  const bool mono = b.MonochromeDisplay(), compact = h <= 40,
             touch = b.HasPointer();
  const bool two_line = compact && l.reference_list;
  const auto colors = display_palette(b);
  const uint16_t bg = colors.background, fg = colors.text,
                 muted = colors.muted, accent = colors.accent;
  const uint16_t status_color = status_ink(colors, l.inline_tone);
  const Metrics m = l.items;
  const int back_item = l.cleanup ? total - 1 : -1;
  total -= int(l.cleanup);
  auto type = l.type();
  type.caption = list_caption(l, b);
  Row only_row;
  if (total == 1)
    get_row(0, &only_row);
  const int footer_y = y0 + h - m.footer;
  const auto footer = l.span(footer_y, m.footer);
  const auto mic = touch_list_voice_box(l);
  const auto status_box = [&](int caption, int row_count) {
    const int height = styled_height(caption);
    if (l.touch_status)
      return touch_notice_box(l, caption);
    const int edge = voice ? mic.y : y0 + h;
    const int occupied = std::clamp(row_count - scroll, 0, l.capacity());
    const int last_row = y0 + m.header + (occupied + l.columns - 1) / l.columns * m.row;
    const int top = std::max(std::min(footer_y, edge - height), last_row);
    return l.span(top, std::max(0, std::min(height, edge - top)));
  };
  const bool column_hint = show_column_key_hint(b, root_view);
  const bool key_footer = !touch && !l.reference_list && h > 80 && !column_hint;
  const char *hint = navigation_hint(b, voice, root_view);
  const bool styled_footer = key_footer && (!status || !*status) &&
      styled_height(type.caption) < m.footer && styled_width(hint, type.caption) <= footer.width - 8;
  if ((key_footer && !styled_footer) ||
      (column_hint && styled_width(column_key_hint(b), type.caption) >
                          column_key_hint_box(b, l, type.caption).width) ||
      (header_status && styled_width(header_status, type.caption) >
                            l.span(y0, m.header).width - 4 * type.gap))
    type.caption = 12;
  if (type.caption > 12 && status && *status && !l.touch_status && (touch || (l.reference_list && !column_hint))) {
    const auto band = touch ? status_box(type.caption, total) : footer;
    const int inset = touch ? 6 : 4;
    if (band.height >= 12 && (band.height < styled_height(type.caption) ||
                             styled_width(status, type.caption) > band.width - inset))
      type.caption = 12;
  }
  for (int i = 0; type.caption > 12 &&
                  i < l.capacity() && scroll + i < total; ++i) {
    Row row;
    if (total == 1)
      row = only_row;
    else
      get_row(scroll + i, &row);
    if (!row.interactive && !row.placeholder && *row.subtitle && type.caption > 12) {
      const auto cell = l.reference_list ? l.card_box(i, total - scroll) : l.cell(i);
      if (!field_copy_fits(info_row_copy(cell, h, row, type)))
        type.caption = 12;
    }
    if (row.interactive && row.localized_title && !row.app && !*row.subtitle &&
        l.draws_cards(mono) && type.caption > 12) {
      const auto card = l.item_box(i, total - scroll, mono, touch);
      const int width = card_title_width(card, type.gap, row.title, type.body);
      const auto *label = fitting_label(row.title, width, [size = type.body](uint32_t cp) {
        return heading_font::advance(cp, size);
      });
      const int height = field_line_height(label, width, type.body);
      if (!height || height > card.height)
        type.caption = 12;
    }
  }
  const auto chrome = page_header(b);
  const auto header = chrome.row;
  const int title_size = chrome.size;
  const int header_bottom = m.header ? status_header_bottom(chrome) : 0;
  begin_text_frame();
  line_background = bg;
  b.DisplayClear(bg);
  draw_footer_notice(b, l, colors);
  char page[24]{};
  if (app_total > 0) {
    const int position = app_position < 0 ? selected + 1 : app_position;
    if (position > 0)
      snprintf(page, sizeof(page), "%d/%d", std::min(position, app_total),
               app_total);
  } else if (app_total == 0) {
    snprintf(page, sizeof(page), "0/0");
  } else if (app_total == -2) {
    snprintf(page, sizeof(page), "-/-");
  }
  const bool status_title = l.reference_list && h <= 90 && header_status;
  const bool status_row = (l.reference_list || l.round()) && h > 90 && header_status;
  const bool countdown = status_title && l.countdown_seconds;
  const char *trailing = !l.reference_list && !status_row && header_status ? header_status : page;
  const int counter_size = h <= 90 ? 12 : type.caption;
  const int caption_width = styled_width(trailing, counter_size);
  const bool compact_counter = l.reference_list && h <= 90 && trailing == page;
  const int page_width = std::min(caption_width,
                                 std::max(0, header.width - (compact_counter ? 24 : 32)));
  const auto *label = status_title ? header_status : heading;
  constexpr int launch_symbol_width = 8;
  bool countdown_symbol = countdown && l.width <= 90;
  char short_countdown[32]{};
  if (countdown && *page) {
    const int available = header.width - page_width;
    // Leave room for two digits throughout the countdown so its form stays stable.
    const int extra_digit = l.countdown_seconds < 10 ? styled_width("0", title_size) : 0;
    if (styled_width(label, title_size) + extra_digit +
            (countdown_symbol ? launch_symbol_width : 0) > available) {
      countdown_symbol = true;
      snprintf(short_countdown, sizeof(short_countdown), i18n_text("%ds"), l.countdown_seconds);
      if (styled_width(short_countdown, title_size) + extra_digit + launch_symbol_width > available)
        snprintf(short_countdown, sizeof(short_countdown), "%d", l.countdown_seconds);
      label = short_countdown;
    }
  }
  const int countdown_inset = countdown_symbol ? launch_symbol_width : 0;
  const bool show_position = header.width >= 48 && *trailing &&
      (!status_title || countdown || text_metrics::width(header_status) + text_metrics::width(trailing) + 8 <= header.width);
  const bool touch_back = touch && !root_view && !l.cleanup;
  const auto back = touch_back_box(l, true);
  const int right_width = show_position ? page_width : 0;
  if (m.header) {
    const int title_x = (touch_back ? std::max(header.x, back.x + back.width) : header.x) + countdown_inset;
    const int title_width = header.x + header.width - title_x - (right_width ? right_width + type.gap : 0);
    const int center = header.y + header.height / 2;
    const auto title_ink = countdown ? accent : status_title ? status_color : fg;
    if (countdown_symbol) {
      const int x = title_x - countdown_inset;
      for (int dx = 0; dx < 5; ++dx)
        b.DisplayRect(x + dx, center - 4 + dx, 1, 9 - 2 * dx, title_ink);
    }
    draw_page_title(b, chrome, title_x, title_width, label, title_ink, bg, localized_heading,
                    false, countdown ? "startup-countdown" : "title");
    if (touch_back)
      draw_back_chevron(b, back, center);
    if (show_position) {
      const int x = header.x + header.width - page_width;
      preview_element(trailing == page ? "page" : "notice", x, header.y,
                      page_width, header.height, trailing, counter_size, muted);
      heading_in(b, x, header.y, page_width, header.height, trailing, muted, muted,
                 counter_size > 12 ? counter_size : 0, header_status != nullptr);
    }
    draw_page_divider(b, chrome, colors);
  }
  line_background = bg;
  int row_count = total;
  bool return_only = false;
  if (total == 1) {
    return_only = only_row.placeholder && !touch && !root_view && !l.cleanup;
    const int reserve = return_only ? styled_height(type.caption) + 2 * type.gap : 0;
    const int body_height = l.cleanup ? cleanup_control_box(l).y - y0 - m.header
                                      : std::min(m.count * m.row, h - m.header - reserve);
    if (!only_row.interactive && body_height >= 28) {
      const auto band = l.span(y0 + m.header, body_height);
      const int inset = l.spacing();
      content_status(b, {band.x + inset, band.y, band.width - 2 * inset, band.height},
                     only_row.title, loading, colors, type, header_bottom);
      row_count = 0;
    }
  }
  for (int i = 0; i < l.capacity() && scroll + i < row_count; ++i) {
    const auto cell = l.reference_list ? l.card_box(i, row_count - scroll) : l.cell(i);
    const auto target = l.item_box(i, row_count - scroll, mono, touch);
    const int x = cell.x, y = cell.y, w = cell.width;
    Row row;
    if (total == 1)
      row = only_row;
    else
      get_row(scroll + i, &row);
    const bool focused = row.selected && (row.interactive || (!touch && total > 1));
    const uint16_t ink = focused && mono ? bg : fg;
    line_background = focused ? colors.selected : bg;
    const int notice_width = row.attention ? attention_space(target) : 0;
#ifdef XIAOKE_PREVIEW_ELEMENTS
    if (row.preview_role)
      preview_element(row.preview_role, target.x, target.y, target.width, target.height, row.title);
#endif
    if (two_line && row.interactive) {
      preview_element("card", target.x, target.y, target.width, target.height,
                      row.title, 12, line_background, focused);
      b.DisplayRect(target.x, target.y, target.width, target.height, line_background);
      text_in(b, x, y, w - notice_width, m.row, row.title,
              focused && !mono ? colors.selected_text : ink, 1, row.localized_title);
    } else if (row.placeholder) {
      const int preferred_inset = l.spacing();
      const int text_width = styled_width(row.title, type.body);
      const int inset = l.round_inset && text_width <= cell.width - 2
          ? std::min(preferred_inset, (cell.width - text_width) / 2) : preferred_inset;
      content_status(b, {cell.x + inset, cell.y, cell.width - 2 * inset,
                         cell.height - (l.reference_list ? 0 : l.row_gap)}, row.title, loading, colors, type,
                     header_bottom);
    } else if (!row.interactive) {
      // System values are informational. Keep the text aligned like a list,
      // but remove the rounded fill and action affordance that imply a tap.
      preview_element("list-information", target.x, target.y, target.width, target.height, row.title);
      const int padding = h <= 90 ? 5 : 14;
      if (focused)
        surface(b, {x + 2, y + 1, w - 4, cell.height - 2}, colors.selected, bg,
                h <= 90 ? 0 : 5);
      const FieldCopy field = info_row_copy(cell, h, row, type);
      const auto copy = field.box;
      const int limit = w - padding - 1;
      const uint16_t value_ink = mono ? ink : muted;
      if (*row.subtitle && copy.height < 24) {
        char field[sizeof(row.title) + sizeof(row.subtitle) + 2];
        snprintf(field, sizeof(field), "%s: %s", row.title, row.subtitle);
        text_in(b, copy.x, copy.y, label_box_width(field, 12, copy.width, limit), copy.height, field, ink);
      } else if (*row.subtitle && field_copy_fits(field)) {
        const int spare = copy.height - field.label_height - field.value_height;
        const int gap = std::min(spare, type.gap);
        const int top = copy.y + (spare - gap) / 2;
        draw_field_lines(b, {copy.x, top, copy.width, field.label_height}, row.title,
                         type.body, ink);
        draw_field_lines(b, {copy.x, top + field.label_height + gap, copy.width, field.value_height},
                         row.subtitle, type.caption, value_ink);
      } else if (*row.subtitle) {
        const TextLine fields[] = {{row.title, ink}, {row.subtitle, value_ink}};
        text_group(b, copy.x, copy.y, copy.width, copy.height, fields, line_background);
      } else if (text_metrics::width(row.title) > copy.width ||
                 !app_text_group(b, copy.x, copy.y, copy.width, copy.height, row, ink,
                                 value_ink, compact, title_size, line_background)) {
        text_in(b, copy.x, copy.y, copy.width, copy.height, row.title, ink, 1, row.localized_title);
      }
    } else if (l.draws_cards(mono)) {
      const uint16_t card = focused ? line_background : colors.surface;
      const int gap = type.gap;
      const int card_height = target.height, card_top = target.y;
      preview_element("card", target.x, card_top, target.width, card_height,
                      row.title, type.body, card, focused);
      // Extend the key focus surface into the existing card gaps without moving its content.
      const int focus_edge = focused && !mono && !touch && !l.round() &&
                             l.card_margin >= 2 && l.row_gap >= 3 ? 1 : 0;
      const int above = focus_edge && card_top > header_bottom ? 1 : 0;
      surface(b, {target.x - focus_edge, card_top - above,
                  target.width + 2 * focus_edge, card_height + above + focus_edge},
              card, bg, 2 * gap + focus_edge);
      const int icon = row.app && !mono && h >= 160 && l.width >= 140 && w >= 116
          ? std::min(card_height - 2 * gap, std::max(l.reference_list ? 32 : 24, type.control)) : 0;
      int left = target.x + gap, available = target.width - 2 * gap - notice_width;
      if (icon) {
        draw_app_icon(b, {left, card_top + (card_height - icon) / 2, icon, icon}, row.art);
        left += icon + gap;
        available -= icon + gap;
      }
      const int body_size = type.body;
      if (row.localized_title)
        available = label_box_width(row.title, body_size, available,
                                    target.x + target.width - left - 1 - notice_width);
      const auto color = focused && !mono ? colors.selected_text : ink;
      if (!row.app && row.localized_title && !*row.subtitle && body_size > 12) {
        const auto *label = fitting_label(row.title, available, [body_size](uint32_t cp) {
          return heading_font::advance(cp, body_size);
        });
        const int height = field_line_height(label, available, body_size);
        if (height > styled_height(body_size) && height <= card_height) {
          draw_field_lines(b, {left, card_top + (card_height - height) / 2, available, height},
                           label, body_size, color);
          if (row.attention) draw_attention(b, target, ink);
          continue;
        }
      }
      uint16_t title_background = card;
#if CONFIG_ESPTOOLPY_FLASHSIZE_4MB
      // The compact framebuffer has 16 entries. Use solid fallback title
      // ink when the selected card and touch voice control share a frame.
      if (focused && touch && voice)
        title_background = color;
#endif
      app_text_group(b, left, card_top, available, card_height, row, color, mono ? ink : muted,
                     l.reference_list && h < 160, body_size > 12 ? body_size : 0,
                     title_background, catalog && h >= 160 ? type.caption : 12);
    } else {
      preview_element("row", target.x, target.y, target.width, target.height,
                      row.title, 12, line_background, focused);
      if (row.selected)
        surface(b, target, colors.selected, bg,
                h <= 90 ? 0 : 5);
      if (!app_text_group(
              b, x + 5, y + 1, w - 12 - notice_width,
              m.row - 2, row, ink, row.selected && mono ? bg : muted, compact,
              m.row >= 44 ? title_size : 0, line_background))
        text_in(b, x + 5, y + 1, w - 12 - notice_width, m.row - 2, row.title, ink, 1,
                row.localized_title);
    }
    if (row.attention) draw_attention(b, target, ink);
  }
  line_background = bg;
  if (!l.reference_list && !l.round() && l.cards && total > l.capacity()) {
    const int track = m.count * m.row - 4;
    const int thumb =
        std::max(8, track * l.capacity() / total);
    b.DisplayRect(l.x + l.width - 4, y0 + m.header + 2, 2, track, colors.line);
    b.DisplayRect(l.x + l.width - 4,
                  y0 + m.header + 2 +
                      (track - thumb) * selected / std::max(1, total - 1),
                  2, thumb, accent);
  }
  hint = navigation_hint(b, voice, root_view);
  if (status_row && l.list_notice_height && !l.footer_notice) {
    const int edge = l.cleanup ? cleanup_control_box(l).y : touch && (voice || l.touch_status) ? mic.y
        : column_hint ? column_key_hint_box(b, l, type.caption).y : y0 + h;
    const int padding = l.reference_list ? l.card_margin : l.spacing();
    const auto band = l.span(edge - l.list_notice_height - type.gap, l.list_notice_height);
    draw_inline_status(b, {band.x + padding, band.y, band.width - 2 * padding, band.height},
                       header_status, type.body, status_ink(colors, l.inline_tone));
  }
  if (l.cleanup) {
    Row back_row;
    get_row(back_item, &back_row);
    const bool touch_voice = touch && voice;
    const auto box = cleanup_control_box(l, touch_voice);
    preview_element("list-back", box.x, box.y, box.width, box.height, back_row.title);
    draw_action(b, box, back_row.title, ActionStyle::Back, colors, back_row.selected);
    if (touch_voice) {
      const auto mic = cleanup_control_box(l, true, true);
      draw_action(b, mic, i18n_text(voice_active ? "End voice" : "Voice apps"), ActionStyle::Secondary, colors);
    }
  } else if (touch) {
    if (!status_row && !l.footer_notice) {
      const auto band = status_box(type.body, row_count);
      draw_inline_status(b, {band.x + 3, band.y, band.width - 6, band.height},
                         status, type.body, status_ink(colors, l.inline_tone));
    }
    if (voice)
      draw_action(b, mic, i18n_text(voice_active ? "End voice" : "Voice apps"), ActionStyle::Secondary, colors);
  } else if (l.notice_replaces_navigation) {
  } else if (column_hint) {
    draw_column_key_hint(b, l, colors, type.caption);
  } else if (return_only) {
    char label[160]{};
    back_key_hint(b, label, sizeof(label));
    const int height = styled_height(type.caption);
    const auto band = l.span(y0 + h - height - type.gap, height);
    const int inset = 2 * type.gap;
    preview_element("back-key-hint", band.x + inset, band.y, band.width - 2 * inset,
                    height, label, type.caption);
    heading_in(b, band.x + inset, band.y, band.width - 2 * inset, height, label,
               muted, muted, type.caption > 12 ? type.caption : 0);
  } else if (l.reference_list && (!status || !*status)) {
  } else if (h > 80 && !l.reference_list) {
    b.DisplayRect(footer.x + 4, footer_y, footer.width - 8, 1, colors.line);
    const bool has_status = status && *status;
    if (styled_footer) {
      preview_element("navigation-hint", footer.x + 4, footer_y + 1, footer.width - 8, m.footer - 1, hint);
      heading_in(b, footer.x + 4, footer_y + 1, footer.width - 8, m.footer - 1,
                 hint, muted, muted, type.caption > 12 ? type.caption : 0);
    } else if (!b.AllowsTextAnimation()) {
      if (has_status)
        draw_inline_status(b, {footer.x + 4, footer_y + 1, footer.width - 8, 14}, status, type.body, status_color);
      preview_element("navigation-hint", footer.x + 4, footer_y + 16, footer.width - 8, m.footer - 16, hint);
      wrapped_in(b, footer.x + 4, footer_y + 16, footer.width - 8, m.footer - 16, hint, muted);
      finish_text_frame();
      b.DisplayFlush();
      return;
    } else {
      if (has_status)
        draw_inline_status(b, {footer.x + 4, footer_y + 1, footer.width - 8, m.footer / 2 - 1},
                           status, type.body, status_color);
      const int start = has_status ? m.footer / 2 : 1;
      preview_element("navigation-hint", footer.x + 4, footer_y + start, footer.width - 8, m.footer - start, hint);
      footer_in(b, footer.x + 4, footer_y + start, footer.width - 8, m.footer - start, hint, muted, bg);
    }
  } else {
    // A small footer shows one useful sentence, without board IDs or
    // abbreviations.
    if (status && *status)
      draw_inline_status(b, {footer.x + 2, footer_y, footer.width - 4, m.footer}, status, type.body, status_color);
    else if (type.caption > 12 && m.footer >= styled_height(type.caption) &&
        styled_width(hint, type.caption) <= footer.width - 4)
      heading_in(b, footer.x + 2, footer_y, footer.width - 4, m.footer,
                 hint, muted, muted, type.caption);
    else
      footer_in(b, footer.x + 2, footer_y, footer.width - 4, m.footer, hint, muted, bg);
  }
  finish_text_frame();
  b.DisplayFlush();
}

inline Box message_back_box(const Layout &l) {
  const int gap = l.spacing();
  const int height = std::min(l.control_height(), l.height - l.items.header - 2 * gap);
  const auto band = l.span(l.y + l.height - height - gap, height);
  const int width = std::min(160, band.width - 2 * gap);
  return {band.x + (band.width - width) / 2, band.y, width, height};
}
inline bool guidance_lines(Board &b, Box area, int header_bottom, Typography type, const Palette &colors,
                           const char *primary, const char *secondary, const char *note,
                           bool loading, bool centered, StatusTone tone, uint16_t motion = 0) {
  const char *values[] = {primary, secondary, note};
  const int sizes[] = {type.body, type.caption, type.caption};
  StatusCopy copy[3]{};
  int height = 0;
  for (int i = 0; i < 3; ++i) {
    copy[i] = fit_status_copy(values[i], area, sizes[i]);
    height += (height && copy[i].lines ? type.gap : 0) + copy[i].height();
  }
  if (!height || height > area.height)
    return false;
  const int diameter = motion ? std::min({state_ring_size(type) * 5 / 2, area.width, area.height - height - 2 * type.gap})
                              : state_ring_size(type);
  const bool ring = loading && (motion ? diameter >= 24 : !b.MonochromeDisplay()) && b.AllowsTextAnimation() &&
                    diameter <= area.width && height + diameter + 2 * type.gap <= area.height;
  const int group_height = height + (ring ? diameter + 2 * type.gap : 0);
  int top = status_group_top(area, group_height, b.DisplayHeight(), header_bottom);
  if (ring) {
    status_ring(b, area, top, diameter, colors, -1, false, motion);
    top += diameter + 2 * type.gap;
  }
  for (int i = 0; i < 3; ++i) {
    if (!copy[i].lines)
      continue;
    const auto ink = i == 0 ? status_ink(colors, tone) : colors.muted;
    draw_status_copy(b, area, top, copy[i], ink, centered);
    top += copy[i].height() + type.gap;
  }
  return true;
}
inline void message(Board &b, const char *heading, const char *first,
                    const char *second, const char *third, const char *status,
                    bool touch_back = false, bool loading = false, bool centered = true,
                    StatusTone tone = StatusTone::Notice, uint16_t motion = 0) {
  const Layout l = layout(b);
  const auto colors = display_palette(b);
  begin_text_frame();
  line_background = colors.background;
  const int header = l.items.header;
  const auto chrome = page_header(b);
  b.DisplayClear(colors.background);
  draw_page_heading(b, chrome, heading, colors);
  const bool has_status = status && *status;
  const auto back = message_back_box(l);
  const int footer = touch_back ? l.y + l.height - back.y + l.spacing()
                    : has_status && l.height > 40 ? 14 : 0;
  const int body_height = l.height - header - footer;
  const auto area = l.span(l.y + header, body_height);
  const int inset = l.spacing();
  const Box copy{area.x + inset, area.y, area.width - 2 * inset, body_height};
  if ((has_status && !footer) ||
      !guidance_lines(b, copy, status_header_bottom(chrome), l.type(), colors,
                      first, second, third, loading, centered, tone, motion)) {
    char details[640]{};
    snprintf(details, sizeof(details), "%s%s%s%s%s%s%s", first ? first : "",
             second && *second ? " / " : "", second ? second : "",
             third && *third ? " / " : "", third ? third : "",
             has_status ? " / " : "", has_status ? status : "");
    text_metrics::trim_invalid_tail(details);
    const auto text = touch_back ? area : l.span(l.y + header, l.height - header);
    text_in(b, text.x + 2, text.y, text.width - 4, text.height, details,
            status_ink(colors, tone));
  } else {
    if (has_status && !touch_back) {
      const auto band = l.span(l.y + l.height - footer, footer);
      footer_in(b, band.x + 2, band.y, band.width - 4, footer,
                status, colors.accent, colors.background);
    }
  }
  if (touch_back)
    draw_action(b, back, has_status ? status : i18n_text("BACK"), ActionStyle::Back, colors);
  finish_text_frame();
  b.DisplayFlush();
}
inline constexpr char wifi_setup_address[] = "192.168.4.1";
// Use one uninterrupted QR and complete manual instructions in the available
// body. Keep the original text/paging flow when neither arrangement fits.
[[gnu::noinline]] inline bool setup_qr_guide(Board &b, const Layout &layout, int bottom, int anchor, Typography type,
                                            const Palette &colors, const char *value,
                                            const char *origin, const char *hint,
                                            const char *error, StatusTone tone, bool paint, uint32_t expires_at = 0) {
  const int gap = type.gap;
  const int margin = gap / 2;
  // The list header can reserve more rows than the actual page heading.
  // On short displays this difference can be an entire row of QR modules.
  const int start = std::max(layout.y, anchor) + margin;
  const Box area = layout.span(start, bottom - start - margin);
  if (area.height < SetupQR::min_side || area.width < SetupQR::min_side) return false;
  SetupQR qr;
  if (!(origin ? qr.registration(origin, value, expires_at) : qr.wifi(value))) return false;
  const int modules = qr.modules();
  const char *prompt = error ? error : i18n_text(origin ? "Scan to register" : "Scan to join");
  const int main_size = origin ? type.title : type.body;
  const int fixed = std::max(styled_width(value, main_size),
                             origin ? 0 : styled_width(wifi_setup_address, type.body));
  if (fixed > area.width) return false;
  const char *labels[] = {prompt, value, origin ? nullptr : wifi_setup_address,
                          origin ? i18n_text("My devices > Register device") : hint};
  const int sizes[] = {type.body, main_size, type.body, type.caption};
  const uint16_t inks[] = {status_ink(colors, tone), colors.text, colors.muted, colors.muted};
  int preferred = 10 * type.body;
  for (int i = 0; i < 4; ++i)
    if (labels[i]) preferred = std::max(preferred, styled_width(labels[i], sizes[i]));
  for (int pitch = std::min(9, std::min(area.width, area.height) / modules);
       pitch >= SetupQR::min_pitch; --pitch) {
    const int side = modules * pitch;
    for (bool across : {false, true}) {
      const int available = area.width - 2 * gap - (across ? side + 2 * gap : 0);
      const int width = across ? std::min(available, preferred) : available;
      if (width < fixed || width < 6 * type.body) continue;
      StatusCopy copy[4]{};
      int height = 0;
      for (int i = 0; i < 4; ++i) {
        if (!labels[i] || !*labels[i]) continue;
        copy[i] = {labels[i], sizes[i], VerticalReader::line_count(labels[i], width, sizes[i])};
        height += (height ? gap : 0) + copy[i].height();
      }
      // A tight display may omit the scan prompt, never a code, address,
      // hardware key hint or error. A larger pitch must not force this trade.
      const int room = across ? area.height : area.height - side - gap;
      if (pitch == SetupQR::min_pitch && !error && height > room) {
        if (origin && copy[3].lines > 1) {
          const char *short_path = i18n_compact(labels[3]);
          height -= copy[3].height();
          copy[3] = {short_path, type.caption, VerticalReader::line_count(short_path, width, type.caption)};
          height += copy[3].height();
        }
        if (height > room) {
          height -= copy[0].height() + gap;
          copy[0].lines = 0;
        }
      }
      const int group = across ? std::max(height, side) : side + gap + height;
      if (group > area.height) continue;
      if (!paint) return true;
      const int top = status_group_top(area, group, b.DisplayHeight(), anchor);
      const int left = area.x + gap + (available - width) / 2;
      qr.draw(b, across ? left : area.x + (area.width - side) / 2,
              top + (across ? (group - side) / 2 : 0), pitch);
      const Box text{left + (across ? side + 2 * gap : 0), top, width, height};
      int y = top + (across ? (group - height) / 2 : side + gap);
      for (int i = 0; i < 4; ++i) {
        if (!copy[i].lines) continue;
        draw_status_copy(b, text, y, copy[i], inks[i]);
        y += copy[i].height() + gap;
      }
      return true;
    }
  }
  return false;
}

inline int wifi_setup(Board &b, const char *ssid, const char *note,
                      const char *hint, bool back_action, unsigned phase = 0,
                      bool paint = true, bool connecting = false, StatusTone tone = StatusTone::Notice,
                      bool offer_scan = false) {
  const auto l = layout(b);
  const auto c = display_palette(b);
  const auto back = message_back_box(l);
  const bool compact = l.height <= 80;
  const int header = back_action && l.height <= 40 ? 0 : l.items.header;
  const int body_y = l.y + header;
  const int bottom = back_action ? back.y : l.y + l.height;
  const auto area = l.span(body_y, bottom - body_y);
  const int inset = compact ? 2 : 2 * l.spacing();
  const int width = area.width - 2 * inset;
  const auto type = l.type();
  const auto chrome = page_header(b);
  if (paint) {
    begin_text_frame();
    line_background = c.background;
    b.DisplayClear(c.background);
    if (header) draw_page_heading(b, chrome, i18n_text("WIFI SETUP"), c);
  }
  const auto finish = [&]() {
    if (back_action) draw_action(b, back, i18n_text("BACK"), ActionStyle::Back, c);
    finish_text_frame();
    b.DisplayFlush();
  };
  if (offer_scan && !connecting && header && tone != StatusTone::Success &&
      setup_qr_guide(b, l, bottom, status_header_bottom(chrome), type, c, ssid, nullptr, hint,
                     tone == StatusTone::Notice ? nullptr : note, tone, paint)) {
    if (paint) finish();
    return 1;
  }
  const bool animated = connecting && !b.MonochromeDisplay() && b.AllowsTextAnimation();
  const int indicator_gap = 2 * type.gap;
  const auto indicator_for = [&](int height) {
    const int size = state_ring_size(type);
    return animated && area.height >= 3 * height + size + indicator_gap ? size : 0;
  };
  const char *values[] = {note, ssid, wifi_setup_address, hint};
  const int native_height = styled_height(type.body) + type.gap;
  int value_count = 0;
  bool use_native = !compact && type.body > 12;
  for (int i = 0; i < 4; ++i) {
    const auto *value = values[i];
    if (!value || !*value) continue;
    ++value_count;
    use_native &= styled_width(value, i < 3 ? type.body : type.caption) <= width;
  }
  const int native_indicator = indicator_for(native_height);
  use_native &= value_count * native_height + (native_indicator ? native_indicator + indicator_gap : 0) <= area.height;
  const int line_height = use_native ? native_height : compact ? 12 : type.body + type.gap;
  const int indicator = indicator_for(line_height);
  const int reserved = indicator ? indicator + indicator_gap : 0;
  const int capacity = std::max(1, (area.height - reserved) / line_height);
  int lines = use_native ? value_count : 0;
  if (!use_native)
    for (const auto *value : values)
      lines += text_metrics::page_count(value, width);
  const int pages = std::max(1, (lines + capacity - 1) / capacity);
  if (!paint)
    return pages;
  const int start = int(phase % pages) * capacity;
  int top = status_group_top(area, reserved + std::min(capacity, lines - start) * line_height,
                             b.DisplayHeight(), header ? status_header_bottom(chrome) : 0);
  if (indicator) {
    status_ring(b, area, top, indicator, c);
    top += reserved;
  }
  int row = 0;
  for (int i = 0; i < 4; ++i) {
    if (!values[i] || !*values[i]) continue;
    const auto ink = i == 0 ? status_ink(c, tone) : c.muted;
    if (use_native) {
      centered_value(b, {area.x + inset, top + line_height * row++, width, line_height},
                     values[i], i < 3 ? type.body : type.caption, ink);
      continue;
    }
    const int count = text_metrics::page_count(values[i], width);
    for (int part = std::max(0, start - row);
         part < count && row + part < start + capacity; ++part) {
      char line[128]{};
      text_metrics::page(line, sizeof(line), values[i], width, part);
      const int y = top + line_height * (row + part - start);
      const int length = text_metrics::width(line);
      const int x = area.x + (area.width - length) / 2;
      text_in(b, x, y, length, line_height, line, ink);
    }
    row += count;
  }
  finish();
  return pages;
}
inline int reading_limit() {
  return std::max(0, vertical_reader.lines - vertical_reader.visible);
}
inline int reading_page_step() {
  return std::max(1, vertical_reader.visible - 1);
}
inline int action_row_gap(const Layout &l, Typography type, int width) {
  if (l.height <= 40) return 1;
  // Medium circular displays use the compact gap even when the chord is wide.
  return width >= 320 && (!l.round() || type.gap >= 8) ? 2 * type.gap : type.gap;
}
[[gnu::noinline]] inline Box action_box(const Layout &l, int index, int count,
                                        bool bottom_rail = false, bool detail = false, bool column_hint = false) {
  const auto type = l.type();
  const int target_height = l.control_height();
#if !CONFIG_ESPTOOLPY_FLASHSIZE_4MB
  if (detail && !l.round() && l.width >= 680 && l.height >= 300 && l.width * 100 >= l.height * 135) {
    const int inner = l.width - 4 * type.gap;
    const int left = (3 * (inner - 3 * type.gap) + 2) / 5;
    const int width = inner - left - 3 * type.gap;
    const int gap = width < 320 ? type.gap : 2 * type.gap;
    const int space = width - gap * (count - 1);
    const int start = index * (space / count) + std::min(index, space % count);
    const int y = l.y + type.title + 3 * type.gap + (112 - target_height) / 2;
    return {l.x + 5 * type.gap + left + index * gap + start, y,
            space / count + (index < space % count), target_height};
  }
#else
  (void)detail;
#endif
  const bool bottom_aligned = !l.round() && (l.height <= 90 || !bottom_rail || list_footer(l));
  int footer = bottom_aligned ? (l.height <= 40 ? 0 : type.gap) +
                                   (column_hint ? styled_height(type.caption) + 2 * type.gap : 0)
                              : l.items.footer;
  int round_width = 0;
#if !defined(XIAOKE_ROUND_LAYOUT) || XIAOKE_ROUND_LAYOUT
  if (l.round() && !bottom_rail) {
    round_width = (l.radius + 3) * 14 / 10;
    footer = (l.height - round_width) / 2 + type.gap;
    if (column_hint)
      footer = std::max(footer, std::max(2 * type.gap, l.items.footer / 2) +
                                styled_height(type.caption) + type.gap);
  }
#endif
  const int body = l.height - l.items.header - footer;
  const int height = std::min(target_height, body);
  const bool two_rows = l.width <= 72 && count >= 3 && body >= 2 * height + type.gap + 12;
  int top = l.y + l.height - footer - height;
  if (two_rows) {
    const int first_row = (count + 1) / 2;
    if (index < first_row) {
      top -= height + type.gap;
      count = first_row;
    } else {
      index -= first_row;
      count -= first_row;
    }
  }
  // The painted band is half-open. Its last visible row is top+height-1.
  auto band = l.span(top, l.round() ? std::max(1, height - 1) : height);
  if (round_width && band.width > round_width) {
    band.x += (band.width - round_width) / 2;
    band.width = round_width;
  }
  const int margin = (round_width ? round_width >= 180 : l.width >= 180 && l.height >= 180)
                         ? 2 * type.gap : type.gap;
  const int gap = action_row_gap(l, type, band.width - 2 * margin);
  const int available = band.width - 2 * margin - gap * (count - 1);
  const int base = available / count;
  const int extra = available % count;
  const int left = index * base + std::min(index, extra);
  return {band.x + margin + gap * index + left, band.y,
          base + (index < extra), height};
}
inline bool detail_reader_link(const Layout &l) {
  return l.width >= 208 && l.height >= 185;
}
inline int detail_cover(const Layout &l, Box body) {
  if (body.width < 196 || body.height < 106)
    return 0;
  const auto type = l.type();
  return type.control >= 56 ? 112 : type.control >= 48 ? 88
                           : body.width >= 320 ? 64 : 48;
}
inline int detail_left(const Layout &l, Box body, bool mono, int back_width) {
  const int gap = l.spacing();
  const int left = body.x + 2 * gap;
  if (!l.round() || mono || !detail_cover(l, body)) return left;
  return std::max(left, l.span(l.y, l.items.header).x + back_width + gap);
}
inline bool wide_detail(const Layout &l) {
#if CONFIG_ESPTOOLPY_FLASHSIZE_4MB
  (void)l;
  return false;
#else
  return !l.round() && l.width >= 680 && l.height >= 300 && l.width * 100 >= l.height * 135;
#endif
}
struct DetailReaderLayout {
  Box link;
  Box target;
};
[[gnu::noinline]] inline DetailReaderLayout detail_reader_layout(
    const Layout &l, int count, const char *version, bool mono, bool bottom_rail,
    const char *label, bool show_back = false) {
  const int top = l.y + l.items.header;
  const int gap = l.spacing();
  const bool wide = wide_detail(l);
  const int bottom = wide ? l.y + l.height - l.items.footer
                          : action_box(l, 0, count, bottom_rail).y;
  const auto body = l.span(top, bottom - top);
  const int cover = mono ? 0 : wide ? 112 : detail_cover(l, body);
  const int cover_left = detail_left(l, body, mono, show_back ? touch_back_box(l, true).width : 0);
  const int left = cover_left + (cover ? cover + (wide ? 2 : 1) * gap : 0);
  const int end = wide ? action_box(l, 0, count, bottom_rail, true).x - 3 * gap
                       : body.x + body.width - 2 * gap;
  const auto type = l.type();
  const int caption = type.caption;
  const int label_width = std::min(end - left, styled_width(label, caption) + 4);
  const int x = std::min(end - label_width, left + styled_width(version, caption) + gap);
  const int cover_top = wide ? l.y + type.title + 3 * gap : top + gap;
  const int y = wide ? cover_top + type.title + gap : cover_top;
  const Box link{x, y, label_width, std::max(16, styled_height(caption))};
  const int padding = gap / 2;
  const int target_x = left - padding;
  const int target_y = y - padding;
  const int target_bottom = std::min(bottom, y + link.height + padding);
  return {link, {target_x, target_y, end - target_x, target_bottom - target_y}};
}
inline Box remove_dialog(const Layout &l) {
  const auto t = l.type();
  const int height = styled_height(t.title) + 2 * styled_height(t.body) +
                     l.control_height() + 5 * t.gap;
  const int y = l.y + (l.height - height) / 2;
  const auto band = l.span(y, height + 2);
  const int width = std::min(320 + 4 * t.gap, band.width - 2 * t.gap);
  return {band.x + (band.width - width) / 2, y, width, height};
}
inline Box remove_action_box(const Layout &l, int index) {
  const auto card = remove_dialog(l);
  const auto t = l.type();
  const int gap = action_row_gap(l, t, l.width - 4 * t.gap);
  const int available = card.width - 2 * t.gap - gap;
  const int first = (available + 1) / 2;
  const int height = l.control_height();
  return {card.x + t.gap + (index ? first + gap : 0),
          card.y + card.height - t.gap - height, index ? available - first : first, height};
}
inline Box info_area(const Layout &l, int bottom) {
  const auto type = l.type();
  const int margin = 2 * type.gap;
  const int reference_width = l.round() ? (l.width + 6) * 7 / 10 : l.width;
  const int reference_top = l.round() ? l.y + (l.height - reference_width) / 2 : l.y;
  const int top = reference_top + type.title + 3 * type.gap;
  const auto span = l.span(top, std::max(0, bottom - top));
  const int width = std::min(span.width, reference_width) - 2 * margin;
  const int x = l.round() ? l.x + (l.width - reference_width) / 2 + margin
                          : l.x + (l.width - width) / 2;
  return {std::max(x, span.x + margin), top, width, std::max(0, bottom - top)};
}
inline int info_columns(const Layout &l) {
  return info_area(l, action_box(l, 0, 1).y).width >= 420 ? 2 : 1;
}
inline bool action_screen_info(const Layout &l) {
  const int body = action_box(l, 0, 1).y - (l.y + l.items.header);
  return body >= 56 / info_columns(l) + 14;
}
inline Box action_favorite_box(const Layout &l, bool visible) {
  const auto band = l.span(l.y, l.items.header);
  const auto type = l.type();
  const int label = std::max(styled_width(i18n_text("Save"), type.caption),
                             styled_width(i18n_text("Unsave"), type.caption));
  const int width = visible ? std::min(band.width / 3, std::max(82, label + type.gap)) : 0;
  return {band.x + band.width - width, l.y, width, l.items.header - 3};
}
inline ControlLabelFit action_label_fit(Box box, const char *label, int size) {
  const int inset = box.width <= 36 ? 0 : std::min(size > 12 ? 3 : 2, box.width / 16);
  return control_label_fit(box, label, size, inset, std::min(inset, 1));
}
template <typename Fits>
inline int action_caption(int caption, Fits fits) {
  if (caption > 12 && fits(caption))
    return caption;
  for (int size = 12; size >= 8; --size) {
    if (fits(size))
      return size;
  }
  return 12;
}
template <typename BoxFor>
inline int action_row_caption(const ActionLabel *actions, int count, int caption, BoxFor box_for) {
  return action_caption(caption, [&](int size) {
    for (int i = 0; i < count; ++i)
      if (!action_label_fit(box_for(i), actions[i].text, size).fits)
        return false;
    return true;
  });
}
inline void draw_action(Board &b, Box box, const char *label, ActionStyle style,
                        const Palette &colors, bool selected, int caption, bool attention) {
  const int inset = attention ? attention_space(box) : 0;
  const int leading = box.width >= 96 ? inset : 0;
  const Box label_box{box.x + leading, box.y, box.width - leading - inset, box.height};
  if (!caption)
    caption = action_caption(native_layout(b).type().caption,
                             [&](int size) { return action_label_fit(label_box, label, size).fits; });
  const bool mono = b.MonochromeDisplay();
  const bool flat = b.DisplayHeight() <= 90;
  const bool destructive = style == ActionStyle::Destructive || style == ActionStyle::ConfirmRemove;
  const bool rounded = !mono && !flat;
  const uint16_t background = mono ? (selected ? colors.selected : colors.background)
      : selected ? (destructive ? colors.danger_fill : colors.primary)
      : flat ? colors.background
      : style == ActionStyle::ConfirmRemove ? colors.confirmation_surface
      : destructive ? colors.destructive_surface
      : style == ActionStyle::Back || style == ActionStyle::Cancel ? colors.secondary : colors.action_surface;
  const uint16_t ink = mono ? (selected ? colors.on_primary : colors.text)
      : selected ? colors.on_primary
      : destructive ? (flat ? colors.danger : colors.destructive_text) : colors.text;
  auto fit = action_label_fit(label_box, label, caption);
  if (!fit.fits && !b.AllowsTextAnimation())
    fit = control_label_fit(label_box, label, caption, 0, 0);
  preview_element("control", box.x, box.y, box.width, box.height, label,
                  caption, background, selected);
  surface(b, box, background, colors.background, rounded ? box.height / 2 : 0);
  line_background = background;
  heading_in(b, label_box.x + (label_box.width - fit.pixels) / 2, box.y, fit.pixels,
             box.height, fit.text, ink, ink, caption == 12 ? 0 : caption);
  if (attention) draw_attention(b, box, ink);
}
inline void render_remove_dialog(Board &b, const char *title, const char *app, const char *status,
                                 const ActionLabel *actions, int selected, StatusTone tone = StatusTone::Neutral) {
  const auto l = layout(b);
  auto colors = display_palette(b);
  auto t = l.type();
  const auto card = remove_dialog(l);
  const int inset = 2 * t.gap;
  const int width = card.width - 2 * inset;
  if (styled_width(app, t.body) > width || styled_width(status, t.caption) > width)
    t.caption = 12;
  const auto control_box = [&](int i) { return remove_action_box(l, i); };
  const int caption = action_row_caption(actions, 2, native_layout(b).type().caption, control_box);
  t.caption = std::min(t.caption, std::max(12, caption));
  if (caption < 12)
    t.body = 12;
  begin_text_frame();
  b.DisplayClear(colors.background);
  surface(b, card, colors.surface, colors.background, 18);
  preview_element("confirm-dialog", card.x, card.y, card.width, card.height, title);
  colors.background = colors.surface;
  line_background = colors.background;
  const int x = card.x + inset;
  auto header = page_header(b);
  const int title_height = styled_height(header.size);
  const int title_width = std::min(width, styled_width(title, header.size));
  header.row = {x + (width - title_width) / 2, card.y + t.gap, title_width, title_height};
  header.divider = false;
  draw_page_heading(b, header, title, colors);
  const bool has_status = status && *status;
  const int body_height = styled_height(t.body);
  const int status_size = tone == StatusTone::Neutral ? t.caption : native_layout(b).type().body;
  const int controls_top = remove_action_box(l, 0).y;
  const int content_top = header.row.y + title_height + t.gap;
  const Box content{x, content_top, width, controls_top - t.gap - content_top};
  const Box status_band{x, content_top, width, std::max(0, content.height - body_height)};
  const auto copy = fit_status_copy(status, status_band, status_size);
  const int first = status_group_top(content, body_height + copy.height(), b.DisplayHeight(),
                                     status_header_bottom(header));
  centered_value(b, {x, first, width, body_height}, app, t.body, colors.muted, true);
  if (has_status) {
    draw_status_copy(b, status_band, first + body_height, copy, status_ink(colors, tone));
  }
  b.DisplayRect(x, controls_top - t.gap, width, 1, colors.line);
  for (int i = 0; i < 2; ++i) {
    const bool active = i == selected || (selected < 0 && i == 0 && actions[i].style == ActionStyle::Primary);
    draw_action(b, control_box(i), actions[i].text, actions[i].style, colors, active, caption);
  }
  finish_text_frame();
  b.DisplayFlush();
}
enum class TaskView { None, Running, Result, Confirmation };

[[gnu::noinline]] inline void render_action_status(Board &b, Box body, int header_bottom, Typography type,
                                                  const Palette &colors, const char *title,
                                                  const char *name, const char *status, const char *note,
                                                  TaskView mode, int progress, bool handoff, StatusTone tone) {
  const int gap = type.gap;
  const Box area{body.x + gap, body.y, body.width - 2 * gap, body.height};
  const int title_height = styled_height(type.body);
  const int caption_height = styled_height(type.caption);
  const bool has_name = name && *name;
  const bool has_note = note && *note;
  const int reserved = title_height + (has_name ? caption_height + gap : 0) +
                       (has_note ? caption_height + gap : 0);
  const int diameter = state_ring_size(type);
  const bool animated = mode == TaskView::Running && b.AllowsTextAnimation();
  const bool ring = b.DisplayHeight() > 90 && !b.MonochromeDisplay() &&
      (progress >= 0 || handoff || animated) &&
      area.width >= diameter && area.height >= diameter + reserved + 2 * gap;
  char phase[160]{};
  snprintf(phase, sizeof(phase), "%s", status ? status : "");
  char percentage[8]{};
  bool percentage_line = false;
  if (progress >= 0) {
    snprintf(percentage, sizeof(percentage), "%d%%", std::clamp(progress, 0, 100));
    size_t length = strlen(phase);
    const size_t digits = strlen(percentage);
    if (length >= digits && !strcmp(phase + length - digits, percentage)) {
      length -= digits;
      if (length && phase[length - 1] == ' ') --length;
      phase[length] = 0;
    }
    if (!ring) {
      const int percent_width = styled_width(percentage, type.body);
      const int phase_width = area.width - percent_width - styled_width(" ", type.body);
      const auto advance = [size = type.body](uint32_t cp) {
        return size > 12 ? heading_font::advance(cp, size) : text_metrics::advance(cp);
      };
      const auto *label = fitting_label(phase, phase_width, advance);
      percentage_line = length && styled_width(label, type.body) > phase_width &&
                        area.height >= 2 * title_height + gap;
      if (!percentage_line) {
        char clipped[sizeof(phase) - sizeof(percentage) - 1]{};
        if (phase_width > 0)
          text_metrics::clip(clipped, sizeof(clipped), label, phase_width, advance);
        snprintf(phase, sizeof(phase), "%s%s%s", clipped, *clipped ? " " : "", percentage);
      }
    }
  }
  const bool confirmation = mode == TaskView::Confirmation;
  const bool show_phase = *phase && (!(confirmation || ring) || strcmp(phase, title));
  const char *primary = confirmation && has_name ? name : show_phase ? phase : has_name ? name : "";
  const char *supporting = show_phase && has_name ? confirmation ? phase : name : nullptr;
  const int extra_line = caption_height + gap;
  const int copy_space = area.height - (ring ? diameter + 2 * gap : 0);
  const int percentage_height = title_height + gap;
  const bool show_percentage = percentage_line && copy_space >= title_height + percentage_height;
  const int text_space = copy_space - (show_percentage ? percentage_height : 0);
  const bool prioritize_note = mode == TaskView::Running && has_note;
  const bool show_support = supporting &&
      text_space >= title_height + (prioritize_note ? 2 : 1) * extra_line;
  const bool show_note = has_note && text_space >= title_height + (show_support ? 2 : 1) * extra_line;
  struct DetailLine {
    const char *label;
    int size;
    uint16_t ink;
  };
  const DetailLine details[] = {
      {show_support ? supporting : nullptr, type.caption, confirmation ? status_ink(colors, tone) : colors.muted},
      {show_note ? note : nullptr, type.caption, colors.muted},
      {show_percentage ? percentage : nullptr, type.body, status_ink(colors, tone)},
  };
  int extras = 0;
  for (const auto &line : details)
    if (line.label)
      extras += gap + styled_height(line.size);
  const auto copy = fit_status_copy(primary, {area.x, area.y, area.width, copy_space - extras}, type.body);
  const int content_height = copy.height() + extras;
  const int group_height = content_height + (ring ? diameter + (content_height ? 2 * gap : 0) : 0);
  if (!group_height) return;
  int top = status_group_top(area, group_height, b.DisplayHeight(), header_bottom);
  if (!confirmation)
    preview_element("task-status", area.x, top, area.width, group_height, title);
  if (ring) {
    status_ring(b, area, top, diameter, colors, progress, handoff);
    if (progress >= 0)
      centered_value(b, {area.x, top, area.width, diameter}, percentage, type.body, status_ink(colors, tone));
    top += diameter + (content_height ? 2 * gap : 0);
  }
  draw_status_copy(b, area, top, copy, confirmation ? colors.text : status_ink(colors, tone));
  top += copy.height();
  for (const auto &line : details) {
    if (!line.label)
      continue;
    top += gap;
    const int height = styled_height(line.size);
    centered_value(b, {area.x, top, area.width, height}, line.label, line.size, line.ink);
    top += height;
  }
}

inline void render_actions(Board &b, const char *title, const char *first,
                           const char *second, const char *status,
                           const ActionLabel *actions, int count, int selected,
                           bool voice, bool detail = false,
                           const char *favorite = nullptr, int progress = -1,
                           const InfoField *information = nullptr, int info_count = 0,
                           TaskView task = TaskView::None,
                           bool loading = false, const CardIcon *art = nullptr,
                           const char *reader = nullptr, bool reader_focused = false,
                           bool registration = false, bool root_view = false,
                           const Layout *provided_layout = nullptr,
                           bool install_handoff = false, int reading_offset = -1,
                           StatusTone tone = StatusTone::Notice, const char *registration_origin = nullptr,
                           uint32_t registration_expires_at = 0) {
  const auto l = provided_layout ? *provided_layout : layout(b);
  const bool mono = b.MonochromeDisplay(), touch = b.HasPointer();
  const bool reading = reading_offset >= 0;
  const auto colors = display_palette(b);
  begin_text_frame();
  line_background = colors.background;
  b.DisplayClear(colors.background);
  const auto chrome = page_header(b);
  const auto header = chrome.row;
  const int right = header.x + header.width;
  const auto save = action_favorite_box(l, favorite != nullptr);
  auto type = l.type();
  const int padding = l.spacing();
  const int title_right = favorite ? std::min(right, save.x - padding) : right;
  char compact_header[256]{};
  const char *head = title;
  const int footer = l.y + l.height - l.items.footer;
  const bool column_hint = show_column_key_hint(b, root_view);
  const int body_top = l.y + l.items.header;
  const bool wide = detail && wide_detail(l);
  if (wide)
    head = i18n_text("App details");
  const bool bottom_rail = touch && (l.round() || voice);
  const bool locked_progress = task == TaskView::Running && count == 0;
  const bool footer_mic = touch && (!list_footer(l) || reading) && !locked_progress && voice;
  const int content_bottom = locked_progress ? l.y + l.height
      : count && !wide ? action_box(l, 0, count, bottom_rail, false, column_hint).y : footer;
  int notice_bottom = footer_mic ? touch_voice_box(l).y : -1;
  if (l.touch_status && information && count)
    notice_bottom = notice_bottom < 0 ? content_bottom : std::min(notice_bottom, content_bottom);
  draw_footer_notice(b, l, colors, notice_bottom);
  const int bottom = l.touch_status
      ? std::min(content_bottom, touch_notice_box(l, l.type().body, notice_bottom).y) : content_bottom;
  const int body_height = bottom - body_top;
  const int footer_top = l.round() && count && !touch
                             ? std::max(footer, bottom + l.control_height() + padding) : footer;
  const int footer_height = l.y + l.height - footer_top;
  const bool key_footer = !locked_progress && !touch && !column_hint && footer_height >= 12 && l.height > 90 &&
                          (l.round() || count == 0);
  if (key_footer && !detail) {
    const auto band = l.span(footer_top, footer_height);
    if (styled_height(type.caption) > band.height ||
        styled_width(navigation_hint(b, voice), type.caption) > band.width - 4)
      type.caption = 12;
  }
  const auto body = l.span(body_top, body_height);
  const bool show_back = touch && !root_view && !locked_progress &&
      (count == 0 || actions[count - 1].style != ActionStyle::Back);
  const auto back = touch_back_box(l, true);
  const int leading = show_back ? back.width : 0;
  const int copy_left_inset = detail ? detail_left(l, body, mono, leading) - body.x
                                     : information ? 2 * padding : padding;
  const int copy_width = wide ? (3 * (l.width - 7 * padding) + 2) / 5
                              : body.width - 2 * padding - copy_left_inset;
  const int wide_cover = wide ? 112 : 0;
  const int wide_name_left = body.x + wide_cover + 4 * padding;
  const int wide_name_width = copy_width - wide_cover - 2 * padding;
  if ((status && *status && styled_width(status, type.caption) > copy_width) ||
      (favorite && styled_width(fitting_label(favorite, save.width - padding,
                                [size = type.caption](uint32_t cp) { return heading_font::advance(cp, size); }),
                               type.caption) > save.width - padding) ||
      (column_hint && styled_width(column_key_hint(b), type.caption) >
                          column_key_hint_box(b, l, type.caption).width))
    type.caption = 12;
  auto field_layout = l;
  if (information) {
    if (!l.round()) {
      field_layout.x = b.DisplaySafeInset();
      field_layout.width = b.DisplayWidth() - 2 * field_layout.x;
    }
    const int columns = info_columns(field_layout);
    const auto fields = info_area(field_layout, bottom);
    const int cell_width = (fields.width - (columns - 1) * 3 * padding) / columns;
    const int rows = (info_count + columns - 1) / columns;
    const bool stacked = columns > 1 && fields.height - (rows - 1) * 2 * padding >= rows * 28;
    for (int i = 0; i < info_count; ++i) {
      const auto &field = information[i];
      const int value_size = field.fit_value ? type.caption : type.body;
      const int value_limit = stacked ? cell_width : field.fit_value ? std::max(cell_width / 2,
          cell_width - styled_width(field.label, type.caption) - padding) : cell_width / 2;
      if (styled_width(field.value, value_size) > value_limit)
        type.caption = 12;
    }
  }
  const auto control_box = [&](int i) { return action_box(l, i, count, bottom_rail, detail, column_hint); };
  const int action_caption = action_row_caption(actions, count, native_layout(b).type().caption, control_box);
  // A narrow row can require a smaller label. Share the established 12 px
  // tier for the other copy so the action does not create a fourth tier.
  type.caption = std::min(type.caption, std::max(12, action_caption));
  if (action_caption < 12)
    type.body = 12;
  const int registration_size = mono && type.title == 18 ? 16 : type.title;
  const int path_lines = registration && second && *second
      ? VerticalReader::line_count(second, body.width - 3 * padding, type.body) : 0;
  const int path_line_height = std::max(styled_height(type.body), (type.body * 145 + 50) / 100);
  const int path_height = path_lines ? styled_height(type.body) + (path_lines - 1) * path_line_height : 0;
  const int required_registration_height = std::max(16, styled_height(registration_size)) + path_height +
      padding + (status && *status ? std::max(14, styled_height(type.caption)) : 0);
  const bool compact_registration = registration && first && *first &&
      (l.height <= 90 || body_height < required_registration_height);
  const bool pin_micro_code = compact_registration && body_height < 26;
  const bool pin_code = compact_registration && !pin_micro_code;
  char registration_note[320]{};
  if (compact_registration) {
    const char *separator = status && *status && second && *second ? " · " : "";
    size_t used = 0;
    for (const char *part : {status ? status : "", separator, second ? second : ""}) {
      const size_t bytes = std::min(strlen(part), sizeof(registration_note) - 1 - used);
      memcpy(registration_note + used, part, bytes);
      used += bytes;
    }
    text_metrics::trim_invalid_tail(registration_note);
  }
  const bool tight_body = body_height < 14 ||
      (body_height < 28 && status && *status && first && *first && l.items.footer < 28);
  if (l.width <= 72 && count >= 3 && body_height < 28 && status && *status) {
    head = status;
  } else if (!compact_registration && tight_body &&
      ((first && *first) || (status && *status) || (second && *second))) {
    size_t used = 0;
    const char *target = first && *first ? first : title;
    const bool prioritize_phase = task != TaskView::None && status && *status;
    for (const char *part : {prioritize_phase ? status : target,
                             prioritize_phase ? target : status, second}) {
      if (!part || !*part)
        continue;
      const size_t space = sizeof(compact_header) - 1 - used;
      if (space <= 3)
        break;
      if (used) {
        memcpy(compact_header + used, " / ", 3);
        used += 3;
      }
      const size_t bytes = std::min(strlen(part), sizeof(compact_header) - 1 - used);
      memcpy(compact_header + used, part, bytes);
      used += bytes;
    }
    text_metrics::trim_invalid_tail(compact_header);
    head = compact_header;
  }
  const int title_left = show_back ? std::max(header.x, back.x + back.width) : header.x;
  const int title_width = title_right - title_left;
  const int code_width = pin_micro_code ? std::min(title_width, text_metrics::width(first)) : title_width;
  const char *label = pin_micro_code ? first : head;
  draw_page_title(b, chrome, title_left, code_width, label, colors.text, colors.background,
                  !detail && (head == title || head == status), detail && head == title);
  if (pin_micro_code && *registration_note) {
    const int note_width = title_width - code_width - 2 * padding;
    if (note_width >= 12)
      text_in(b, title_left + code_width + 2 * padding, header.y, note_width, header.height,
              registration_note, colors.muted);
  }
  if (touch) {
    if (show_back)
      draw_back_chevron(b, back, header.y + header.height / 2);
    if (favorite) {
      const int size = mono ? 12 : type.caption;
      const int edge = std::min(right, save.x + save.width - padding);
      const int width = std::min(edge - save.x, styled_width(favorite, size));
      preview_element("favorite", save.x, save.y, save.width, save.height, favorite);
      heading_in(b, edge - width, header.y, width, header.height,
                 favorite, colors.accent, colors.accent, size > 12 ? size : 0, true);
    }
  }
  draw_page_divider(b, chrome, colors);
  const int cover = detail && !mono ? wide ? wide_cover : detail_cover(l, body) : 0;
  const int cover_top = wide ? l.y + type.title + 3 * type.gap : body_top + padding;
  const auto description = reader ? detail_reader_layout(l, std::max(1, count), first, mono,
                                    bottom_rail, reader, show_back) : DetailReaderLayout{};
  const uint16_t metadata_background = reader_focused ? colors.selected : colors.background;
  const uint16_t metadata_ink = reader_focused ? (mono ? colors.background : colors.selected_text) : colors.muted;
  if (reader_focused)
    surface(b, description.target, metadata_background, colors.background, 2 * padding);
  if (cover)
    draw_app_icon(b, {body.x + copy_left_inset, cover_top, cover, cover}, art);
  line_background = colors.background;
  if (wide && !mono)
    heading_in(b, wide_name_left, cover_top, wide_name_width,
               type.title + 6, title, colors.text, colors.background, type.title, false, true);
  if (wide && mono)
    text_in(b, body.x + 2 * padding, cover_top, body.width / 2,
            type.title, title, colors.text);
  if (task != TaskView::None) {
    if (head == title && body_height >= 12)
      render_action_status(b, body, status_header_bottom(chrome), native_layout(b).type(), colors, title, first, status, second,
                           task, progress, install_handoff, tone);
  } else if (registration && registration_origin && first && *first && (!status || !*status) &&
             !pin_micro_code && setup_qr_guide(b, l, bottom, status_header_bottom(chrome),
                 type, colors, first, registration_origin, nullptr, nullptr, StatusTone::Notice, true, registration_expires_at)) {
    // Keep the normal action rail and back gesture below the scan guide.
  } else if (pin_code) {
    const int width = text_metrics::width(first);
    const int code_height = std::min(14, body_height);
    text_in(b, body.x + (body.width - width) / 2, body_top, width, code_height,
            first, colors.text);
    text_in(b, body.x + padding, body_top + code_height,
            body.width - 2 * padding, body_height - code_height,
            registration_note, colors.muted);
  } else if (body_height >= 28 && status && *status && !detail && !information &&
             (!first || !*first) && (!second || !*second)) {
    content_status(b, {body.x + padding, body_top, body.width - 2 * padding, body_height},
                   status, loading, colors, type, status_header_bottom(chrome));
  } else if (body_height >= 12) {
    const int left = body.x + copy_left_inset;
    const int width = copy_width;
    const bool has_status = head == title && status && *status;
    const int body_size = type.body;
    const int caption = type.caption;
    const int status_size = registration ? body_size : native_layout(b).type().body;
    int status_height = has_status && (body_height >= 28 || !first || !*first)
        ? std::min(body_height, std::max(14, styled_height(status_size))) : 0;
    if (status_height && styled_width(status, status_size) > width) {
      const int lines = VerticalReader::line_count(status, width, status_size);
      const int reserve = first && *first ? styled_height(body_size) : 0;
      const int height = styled_height(status_size) + std::max(0, lines - 1) * VerticalReader::line_height(status_size);
      status_height = std::max(status_height, std::min(height, body_height - reserve));
    }
    const int copy_height = std::max(0, body_height - status_height);
    const int first_size = detail ? caption : registration ? registration_size : body_size;
    const bool inline_version = reading && copy_height < 2 * VerticalReader::line_height(12) + 2 * padding;
    const int first_height = first && *first && !inline_version ?
        std::min(std::max(16, styled_height(first_size)), copy_height) : 0;
    const int copy_top = wide ? cover_top + type.title + padding : body_top + (detail ? padding : 0);
    const int path_space = path_height ? path_height + padding : 0;
    const int registration_height = first_height + path_space + (status_height ? status_height + padding : 0);
    const int registration_top = registration && first_height
        ? status_group_top(body, registration_height, b.DisplayHeight(), status_header_bottom(chrome)) : body_top;
    int metadata_height = first_height;
    if (information) {
      const int columns = info_columns(field_layout);
      const int rows = (info_count + columns - 1) / columns;
      const auto fields = info_area(field_layout, bottom - status_height);
      const char *supporting = info_count ? information[info_count - 1].supporting : nullptr;
      const int gap_floor = columns == 1 && info_count > 4 ? padding : 2 * padding;
      const int minimum_rows = rows * 12 + (rows - 1) * gap_floor;
      const int support_height = styled_height(caption) + padding;
      const int note_height = supporting && *supporting && fields.height >= minimum_rows + support_height
          ? support_height : 0;
      const int row_gap = columns == 1 && info_count > 4
          ? std::clamp((fields.height - note_height - rows * styled_height(body_size)) / (rows - 1),
                       padding, 2 * padding)
          : 2 * padding;
      const int column_gap = 3 * padding;
      const int natural_height = columns > 1 ? body_size + caption + 2 * padding
                                             : styled_height(body_size);
      const int row_height = std::min(natural_height,
          (fields.height - note_height - (rows - 1) * row_gap) / std::max(1, rows));
      const int cell_width = (fields.width - (columns - 1) * column_gap) / columns;
      for (int i = 0; i < info_count; ++i) {
        const auto &field = information[i];
        const int x = fields.x + i % columns * (cell_width + column_gap);
        const int y = fields.y + i / columns * (row_height + row_gap);
        if (row_height < 12 || y + row_height > fields.y + fields.height - note_height)
          break;
        const int value_size = field.fit_value ? caption : body_size;
        const int value_limit = field.fit_value
            ? std::max(cell_width / 2, cell_width - styled_width(field.label, caption) - padding)
            : cell_width / 2;
        char compact_value[256]{};
        const char *value = field.value;
        if (field.supporting && !note_height) {
          snprintf(compact_value, sizeof(compact_value), "%s · %s", value, field.supporting);
          value = compact_value;
        }
        const int value_width = std::min(value_limit, styled_width(value, value_size));
        preview_element("information", x, y, cell_width, row_height, field.label);
        const bool stacked = columns > 1 && row_height >= 28;
        const int label_height = stacked ? std::clamp(row_height - styled_height(body_size),
                                                      12, styled_height(caption))
            : row_height;
        heading_in(b, x, y, stacked ? cell_width : cell_width - value_width - padding, label_height,
                   field.label, colors.muted, colors.muted, caption > 12 ? caption : 0);
        heading_in(b, stacked ? x : x + cell_width - value_width, stacked ? y + label_height : y,
                   stacked ? cell_width : value_width, stacked ? row_height - label_height : label_height,
                   value, field.supporting ? status_ink(colors, field.tone) : colors.text,
                   colors.background, value_size > 12 ? value_size : 0);
      }
      if (note_height && row_height >= 12) {
        const int note_width = std::min(fields.width, styled_width(supporting, caption));
        const int note_top = fields.y + rows * row_height + (rows - 1) * row_gap + padding;
        heading_in(b, fields.x + fields.width - note_width, note_top, note_width, note_height - padding,
                   supporting, colors.muted, colors.muted, caption > 12 ? caption : 0);
      }
    } else {
      const int meta_left = left + (cover ? cover + (wide ? 2 : 1) * padding : 0);
      const auto link = description.link;
      if (first_height) {
        if (registration)
          centered_value(b, {body.x + padding, registration_top, body.width - 2 * padding, first_height},
                         first, first_size, colors.accent, true);
        else {
          line_background = metadata_background;
          heading_in(b, meta_left, copy_top, reader ? link.x - meta_left : width - (meta_left - left),
                     first_height, first, metadata_ink, metadata_ink, first_size > 12 ? first_size : 0);
          line_background = colors.background;
        }
      }
      if (reader) {
        const auto control = link;
        const auto target = description.target;
        metadata_height = std::max(metadata_height, control.height);
        preview_element("description-reader-target", target.x, target.y, target.width, target.height,
                        reader, type.caption, metadata_background, reader_focused);
        const uint16_t ink = reader_focused ? metadata_ink : colors.accent;
        preview_element("description-reader", control.x, control.y, control.width, control.height,
                        reader, type.caption, ink, reader_focused);
        line_background = metadata_background;
        heading_in(b, control.x + 2, control.y, control.width - 4, control.height,
                   reader, ink, ink, caption > 12 ? caption : 0, true);
        line_background = colors.background;
      }
    }
    const int size = detail || registration ? body_size : caption;
    const int line_height = std::max(styled_height(size), (size * 145 + 50) / 100);
    const int summary_top = inline_version ? body_top
        : registration && first_height ? registration_top + first_height + padding
        : wide ? cover_top + cover + 3 * padding
                                 : copy_top + std::max(cover, metadata_height) +
                                     (detail ? padding : 0);
    const int summary_height = copy_height - (summary_top - body_top);
    const auto advance = [size](uint32_t cp) {
      return size > 12 ? heading_font::advance(cp, size) : text_metrics::advance(cp);
    };
    if (reading) {
      char full[384];
      const char *paragraph = second;
      if (inline_version && first && *first) {
        snprintf(full, sizeof(full), "%s %s", first, second ? second : "");
        paragraph = full;
      }
      const int font = VerticalReader::line_height(size) <= summary_height ? size : 12;
      const int64_t now = esp_timer_get_time();
      vertical_reader.configure(b, left, summary_top, width, summary_height, paragraph,
                                reading_offset, colors.background, now, font);
      vertical_reader.foreground = colors.text;
      vertical_reader.draw(b, now);
    }
    for (int i = 0; !reading && second && *second && i * line_height + styled_height(size) <= summary_height; ++i) {
      char line[128]{};
      const auto *end = text_metrics::page_end(second, width, sizeof(line), advance);
      if (end == second) break;
      memcpy(line, second, end - second);
      second = end;
      const int y = summary_top + i * line_height;
      if (detail)
        heading_in(b, left, y, width, styled_height(size), line, colors.text, colors.text,
                   size > 12 ? size : 0);
      else
        centered_value(b, {left, y, width, styled_height(size)}, line, size, colors.muted, registration);
    }
    if (status_height) {
      const int top = registration && first_height
          ? registration_top + first_height + path_space + padding
          : bottom - status_height;
      if (registration && first_height)
        centered_value(b, {left, top, width, status_height}, status, status_size, status_ink(colors, tone));
      else
        draw_inline_status(b, {left, top, width, status_height}, status, status_size, status_ink(colors, tone));
    }
  }
  bool prominent_used = false;
  for (int i = 0; i < count; ++i) {
    const bool prominent = selected < 0 && !reader_focused && !prominent_used &&
        (actions[i].style == ActionStyle::Primary || actions[i].style == ActionStyle::Cancel);
    const bool active = i == selected || (prominent && actions[i].style == ActionStyle::Primary);
    draw_action(b, control_box(i), actions[i].text, actions[i].style, colors, active,
                action_caption, actions[i].attention);
    prominent_used |= prominent;
  }
  const bool footer_status = task == TaskView::None && (count == 0 || l.round()) && footer_height >= 14 &&
                             l.height > 90 && !pin_code &&
                             head == title && status && *status && body_height < 28 &&
                             first && *first;
  if (footer_status) {
    const auto band = l.span(footer_top, 14);
    line_background = colors.background;
    draw_inline_status(b, {band.x + padding, footer_top, band.width - 2 * padding, 14},
                       status, type.body, status_ink(colors, tone));
  }
  if (reading && !touch) {
    const char *hint = reading_hint(b, voice);
    const auto band = l.span(footer, l.items.footer);
    preview_element("back-key-hint", band.x + padding, footer, band.width - 2 * padding, band.height, hint, 12);
    if (b.AllowsTextAnimation())
      footer_in(b, band.x + padding, footer, band.width - 2 * padding, band.height, hint,
                colors.muted, colors.background);
    else
      wrapped_in(b, band.x + padding, footer, band.width - 2 * padding, band.height, hint, colors.muted);
  } else if (footer_mic)
    draw_touch_footer(b, l, true);
  else if (column_hint) {
    draw_column_key_hint(b, l, colors, type.caption);
  } else if (key_footer && footer_height >= (footer_status ? 26 : 12)) {
    const auto *hint = navigation_hint(b, voice);
    line_background = colors.background;
    const int inset = footer_status ? 14 : 0;
    const auto band = l.span(footer_top + inset, footer_height - inset);
    preview_element("navigation-hint", band.x + 2, band.y, band.width - 4, band.height, hint);
    if (type.caption > 12 && styled_height(type.caption) <= band.height &&
        styled_width(hint, type.caption) <= band.width - 4)
      heading_in(b, band.x + 2, band.y, band.width - 4, band.height,
                 hint, colors.muted, colors.muted, type.caption);
    else if (b.AllowsTextAnimation())
      text_in(b, band.x + 2, band.y, band.width - 4, band.height,
              hint, colors.muted);
    else
      wrapped_in(b, band.x + 4, band.y, band.width - 8, band.height,
                 hint, colors.muted);
  }
  finish_text_frame();
  b.DisplayFlush();
}
inline void read_text(Board &b, const char *title, const char *value,
                      int offset, bool can_speak = true, const Layout *layout = nullptr,
                      const char *version = nullptr, const CardIcon *art = nullptr) {
  render_actions(b, title, version, value, nullptr, nullptr, 0, -1, can_speak, true,
                 nullptr, -1, nullptr, 0, TaskView::None, false, art, nullptr, false,
                 false, false, layout, false, offset);
}
} // namespace base_ui
