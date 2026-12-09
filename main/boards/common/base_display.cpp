#include "base_display.h"
#include "board.h"
#include "text_metrics.hpp"
#include "heading.hpp"
#include "preview_elements.hpp"
#if XIAOKE_CARD_ARTWORK
#include "card_icon.hpp"
#endif
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
#include "ui_language_font.hpp"
#include "ui_language_heading.hpp"
#include "title_glyphs.hpp"
#else
// Multi-language host previews retain their original complete font sources.
#include "fonts/ui_supplement.hpp"
#include "fonts/common_symbols.hpp"
#if defined(CONFIG_ESPTOOLPY_FLASHSIZE_4MB) && CONFIG_ESPTOOLPY_FLASHSIZE_4MB
#include "fonts/compact_font.hpp"
#else
#include "fonts/cjk12.hpp"
#endif
#endif

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "esp_heap_caps.h"
#include "esp_log.h"

static const char *TAG = "base_display";

static uint16_t *s_fb = nullptr;
// Keep the compact nibble buffer. Color panels may allocate one more bit
// per pixel so text edges do not have to compete with the 16 base colors.
static uint8_t *s_indexed = nullptr;
static uint8_t *s_palette_bank = nullptr;
static uint16_t *s_rows = nullptr;
static uint16_t s_palette[32]{};
static unsigned s_palette_size = 1;
static bool s_palette_warned = false;
static constexpr int kExpandRows = 4;
static int s_w = 0;
static int s_h = 0;
// UI rendering is owned by the main task. A marquee clips pixels at its row
// edges, including partial UTF-8 glyphs, without allocating another framebuffer.
static int s_text_left = 0, s_text_right = 0x7fffffff;
static int s_text_top = 0, s_text_bottom = 0x7fffffff;

#if XIAOKE_CARD_ARTWORK
struct Thumbnail {
  int x, y, side;
  const CardIcon *art;
};
// Indexed panels compose thumbnails as they expand each stripe. Their art
// colors do not consume the UI's shared sixteen-color palette.
static Thumbnail s_thumbnails[16];
static size_t s_thumbnail_count = 0;

static uint16_t thumbnail_pixel(const CardIcon &art, int side, int x, int y) {
  const int source = int(art.side);
  if (source == side) return art.pixel(x, y);
  // Integrate the source area covered by this destination pixel in RGB565.
  unsigned red = 0, green = 0, blue = 0;
  for (int sy = y * source / side; sy * side < (y + 1) * source; ++sy) {
    const int height = std::min((sy + 1) * side, (y + 1) * source) - std::max(sy * side, y * source);
    for (int sx = x * source / side; sx * side < (x + 1) * source; ++sx) {
      const int width = std::min((sx + 1) * side, (x + 1) * source) - std::max(sx * side, x * source);
      const unsigned weight = width * height;
      const auto pixel = art.pixel(sx, sy);
      red += (pixel >> 11) * weight;
      green += (pixel >> 5 & 63) * weight;
      blue += (pixel & 31) * weight;
    }
  }
  const unsigned area = source * source, half = area / 2;
  return ((red + half) / area << 11) | ((green + half) / area << 5) | ((blue + half) / area);
}

static unsigned thumbnail_coverage(int x, int y, int side, int radius) {
  const int dx = radius - std::min(x, side - 1 - x);
  const int dy = radius - std::min(y, side - 1 - y);
  if (dx <= 0 || dy <= 0 || dx * dx + dy * dy <= radius * radius) return 16;
  if ((dx - 1) * (dx - 1) + (dy - 1) * (dy - 1) >= radius * radius) return 0;
  unsigned covered = 0;
  for (int sy = 1; sy < 8; sy += 2)
    for (int sx = 1; sx < 8; sx += 2) {
      const int px = dx * 8 - sx, py = dy * 8 - sy;
      covered += px * px + py * py <= 64 * radius * radius;
    }
  return covered;
}

static void draw_thumbnail(uint16_t *pixels, int first, int rows, const Thumbnail &thumb) {
  const int radius = thumb.side / 5;
  for (int y = std::max(first, thumb.y); y < std::min(first + rows, thumb.y + thumb.side); ++y) {
    const int row = y - thumb.y;
    for (int col = 0; col < thumb.side; ++col) {
      const unsigned coverage = thumbnail_coverage(col, row, thumb.side, radius);
      if (!coverage) continue;
      auto &pixel = pixels[(y - first) * s_w + thumb.x + col];
      const uint16_t ink = thumbnail_pixel(*thumb.art, thumb.side, col, row);
      if (coverage == 16) {
        pixel = ink;
      } else {
        const unsigned back = 16 - coverage;
        const unsigned r = ((ink >> 11) * coverage + (pixel >> 11) * back + 8) >> 4;
        const unsigned g = (((ink >> 5) & 63) * coverage + ((pixel >> 5) & 63) * back + 8) >> 4;
        const unsigned b = ((ink & 31) * coverage + (pixel & 31) * back + 8) >> 4;
        pixel = (r << 11) | (g << 5) | b;
      }
    }
  }
}

bool base_display_app_thumbnail(int x, int y, int side, const CardIcon &art) {
  if (!art.data || side <= 0 || unsigned(side) > art.side || x < 0 || y < 0 || side > s_w - x || side > s_h - y)
    return false;
  const Thumbnail thumb{x, y, side, &art};
  if (s_fb) {
    draw_thumbnail(s_fb, 0, s_h, thumb);
    return true;
  }
  if (!s_indexed || s_thumbnail_count == sizeof(s_thumbnails) / sizeof(s_thumbnails[0]))
    return false;
  s_thumbnails[s_thumbnail_count++] = thumb;
  return true;
}
#endif

#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
static uint32_t s_lab_hashes[3]{};
static int s_lab_next_row = -1, s_lab_header_end = 0, s_lab_footer_start = 0;

void base_display_lab_begin_frame(int header_end, int footer_start) {
  std::fill_n(s_lab_hashes, 3, 2166136261u);
  s_lab_header_end = header_end;
  s_lab_footer_start = footer_start;
  s_lab_next_row = 0;
}

bool base_display_lab_finish_frame(uint32_t (&hashes)[3]) {
  const bool complete = s_lab_next_row == s_h;
  s_lab_next_row = -1;
  std::copy_n(s_lab_hashes, 3, hashes);
  return complete;
}

static void lab_hash_flushed_rows(const uint16_t *pixels, int y, int rows) {
  if (s_lab_next_row != y)
    return;
  for (int row = y; row < y + rows; ++row) {
    auto &hash = s_lab_hashes[row < s_lab_header_end ? 0 : row < s_lab_footer_start ? 1 : 2];
    for (int x = 0; x < s_w; ++x)
      hash = (hash ^ pixels[(row - y) * s_w + x]) * 16777619u;
  }
  s_lab_next_row += rows;
}
#endif

static uint8_t color_index(uint16_t color) {
  for (unsigned i = 0; i < s_palette_size; ++i) {
    if (s_palette[i] == color)
      return static_cast<uint8_t>(i);
  }
  const unsigned capacity = s_palette_bank ? 32 : 16;
  if (s_palette_size < capacity) {
    s_palette[s_palette_size] = color;
    return static_cast<uint8_t>(s_palette_size++);
  }
  // 当前正式 UI 不会耗尽色板。未来新增颜色时有界退化为最近颜色，
  // 既不越界，也不改变已有像素的色板；每帧至多记录一次诊断。
  if (!s_palette_warned) {
    ESP_LOGW(TAG, "UI palette exhausted; using nearest color");
    s_palette_warned = true;
  }
  int distance = 0x7fffffff;
  uint8_t nearest = 0;
  for (unsigned i = 0; i < capacity; ++i) {
    const int dr = int(color >> 11) - int(s_palette[i] >> 11);
    const int dg = int((color >> 5) & 63) - int((s_palette[i] >> 5) & 63);
    const int db = int(color & 31) - int(s_palette[i] & 31);
    const int d = dr * dr + dg * dg + db * db;
    if (d < distance) {
      distance = d;
      nearest = static_cast<uint8_t>(i);
    }
  }
  return nearest;
}

static void write_bank_bit(size_t pixel, bool high) {
  uint8_t &byte = s_palette_bank[pixel / 8];
  const uint8_t mask = uint8_t(1) << (pixel & 7);
  byte = high ? byte | mask : byte & ~mask;
}

static void fill_palette_bank(size_t first, size_t end, bool high) {
  if (!s_palette_bank)
    return;
  while (first < end && (first & 7))
    write_bank_bit(first++, high);
  const size_t bytes = (end - first) / 8;
  memset(s_palette_bank + first / 8, high ? 0xff : 0, bytes);
  first += bytes * 8;
  while (first < end)
    write_bank_bit(first++, high);
}

static void set_index(size_t pixel, uint8_t index) {
  uint8_t &pair = s_indexed[pixel / 2];
  const uint8_t low = index & 15;
  pair = pixel & 1 ? (pair & 0x0f) | (low << 4) : (pair & 0xf0) | low;
  if (s_palette_bank)
    write_bank_bit(pixel, index >= 16);
}

static uint16_t indexed_color(size_t pixel) {
  unsigned idx = (s_indexed[pixel / 2] >> ((pixel & 1) * 4)) & 15;
  if (s_palette_bank && (s_palette_bank[pixel / 8] >> (pixel & 7) & 1))
    idx += 16;
  return s_palette[idx];
}

#ifndef XIAOKE_LANGUAGE_FONT_SELECTED
// BEGIN LICENSED ASCII FONT
// Generated by scripts/generate_ascii_font.py. ASCII-SOURCE.json records the pinned source.
// Copyright (c) 2012 Adafruit Industries. All rights reserved.
// BSD-2-Clause; see licenses/Adafruit-GFX-BSD.txt and Adafruit-GFX-README.md.
static const uint8_t FONT5X7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // U+0020
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // U+0021
    {0x00, 0x07, 0x00, 0x07, 0x00}, // U+0022
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // U+0023
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // U+0024
    {0x23, 0x13, 0x08, 0x64, 0x62}, // U+0025
    {0x36, 0x49, 0x56, 0x20, 0x50}, // U+0026
    {0x00, 0x08, 0x07, 0x03, 0x00}, // U+0027
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // U+0028
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // U+0029
    {0x2A, 0x1C, 0x7F, 0x1C, 0x2A}, // U+002A
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // U+002B
    {0x00, 0x40, 0x38, 0x18, 0x00}, // U+002C
    {0x08, 0x08, 0x08, 0x08, 0x08}, // U+002D
    {0x00, 0x00, 0x60, 0x60, 0x00}, // U+002E
    {0x20, 0x10, 0x08, 0x04, 0x02}, // U+002F
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // U+0030
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // U+0031
    {0x72, 0x49, 0x49, 0x49, 0x46}, // U+0032
    {0x21, 0x41, 0x49, 0x4D, 0x33}, // U+0033
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // U+0034
    {0x27, 0x45, 0x45, 0x45, 0x39}, // U+0035
    {0x3C, 0x4A, 0x49, 0x49, 0x31}, // U+0036
    {0x41, 0x21, 0x11, 0x09, 0x07}, // U+0037
    {0x36, 0x49, 0x49, 0x49, 0x36}, // U+0038
    {0x46, 0x49, 0x49, 0x29, 0x1E}, // U+0039
    {0x00, 0x00, 0x14, 0x00, 0x00}, // U+003A
    {0x00, 0x40, 0x34, 0x00, 0x00}, // U+003B
    {0x00, 0x08, 0x14, 0x22, 0x41}, // U+003C
    {0x14, 0x14, 0x14, 0x14, 0x14}, // U+003D
    {0x00, 0x41, 0x22, 0x14, 0x08}, // U+003E
    {0x02, 0x01, 0x59, 0x09, 0x06}, // U+003F
    {0x3E, 0x41, 0x5D, 0x59, 0x4E}, // U+0040
    {0x7C, 0x12, 0x11, 0x12, 0x7C}, // U+0041
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // U+0042
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // U+0043
    {0x7F, 0x41, 0x41, 0x41, 0x3E}, // U+0044
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // U+0045
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // U+0046
    {0x3E, 0x41, 0x41, 0x51, 0x73}, // U+0047
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // U+0048
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // U+0049
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // U+004A
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // U+004B
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // U+004C
    {0x7F, 0x02, 0x1C, 0x02, 0x7F}, // U+004D
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // U+004E
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // U+004F
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // U+0050
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // U+0051
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // U+0052
    {0x26, 0x49, 0x49, 0x49, 0x32}, // U+0053
    {0x03, 0x01, 0x7F, 0x01, 0x03}, // U+0054
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // U+0055
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // U+0056
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // U+0057
    {0x63, 0x14, 0x08, 0x14, 0x63}, // U+0058
    {0x03, 0x04, 0x78, 0x04, 0x03}, // U+0059
    {0x61, 0x59, 0x49, 0x4D, 0x43}, // U+005A
    {0x00, 0x7F, 0x41, 0x41, 0x41}, // U+005B
    {0x02, 0x04, 0x08, 0x10, 0x20}, // U+005C
    {0x00, 0x41, 0x41, 0x41, 0x7F}, // U+005D
    {0x04, 0x02, 0x01, 0x02, 0x04}, // U+005E
    {0x40, 0x40, 0x40, 0x40, 0x40}, // U+005F
    {0x00, 0x03, 0x07, 0x08, 0x00}, // U+0060
    {0x20, 0x54, 0x54, 0x78, 0x40}, // U+0061
    {0x7F, 0x28, 0x44, 0x44, 0x38}, // U+0062
    {0x38, 0x44, 0x44, 0x44, 0x28}, // U+0063
    {0x38, 0x44, 0x44, 0x28, 0x7F}, // U+0064
    {0x38, 0x54, 0x54, 0x54, 0x18}, // U+0065
    {0x00, 0x08, 0x7E, 0x09, 0x02}, // U+0066
    {0x0C, 0x52, 0x52, 0x4E, 0x3C}, // U+0067
    {0x7F, 0x08, 0x04, 0x04, 0x78}, // U+0068
    {0x00, 0x44, 0x7D, 0x40, 0x00}, // U+0069
    {0x20, 0x40, 0x40, 0x3D, 0x00}, // U+006A
    {0x7F, 0x10, 0x28, 0x44, 0x00}, // U+006B
    {0x00, 0x41, 0x7F, 0x40, 0x00}, // U+006C
    {0x7C, 0x04, 0x78, 0x04, 0x78}, // U+006D
    {0x7C, 0x08, 0x04, 0x04, 0x78}, // U+006E
    {0x38, 0x44, 0x44, 0x44, 0x38}, // U+006F
    {0x7E, 0x0C, 0x12, 0x12, 0x0C}, // U+0070
    {0x0C, 0x12, 0x12, 0x0C, 0x7E}, // U+0071
    {0x7C, 0x08, 0x04, 0x04, 0x08}, // U+0072
    {0x48, 0x54, 0x54, 0x54, 0x24}, // U+0073
    {0x04, 0x04, 0x3F, 0x44, 0x24}, // U+0074
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, // U+0075
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, // U+0076
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, // U+0077
    {0x44, 0x28, 0x10, 0x28, 0x44}, // U+0078
    {0x26, 0x48, 0x48, 0x48, 0x3E}, // U+0079
    {0x44, 0x64, 0x54, 0x4C, 0x44}, // U+007A
    {0x00, 0x08, 0x36, 0x41, 0x00}, // U+007B
    {0x00, 0x00, 0x77, 0x00, 0x00}, // U+007C
    {0x00, 0x41, 0x36, 0x08, 0x00}, // U+007D
    {0x02, 0x01, 0x02, 0x04, 0x02}, // U+007E
};
// END LICENSED ASCII FONT
#endif

void base_display_init(void) {
  if (s_fb || s_indexed) {
    return;
  }
  s_w = Board::GetInstance().DisplayWidth();
  s_h = Board::GetInstance().DisplayHeight();
  if (s_w <= 0 || s_h <= 0 || s_w > 2048 || s_h > 2048) {
    ESP_LOGE(TAG, "invalid board display dimensions");
    return;
  }
  size_t bytes = (size_t)s_w * (size_t)s_h * sizeof(uint16_t);
  s_fb =
      (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!s_fb && Board::GetInstance().SupportsPartialFlush()) {
    const size_t packed_bytes = (size_t(s_w) * s_h + 1) / 2;
    s_indexed = static_cast<uint8_t *>(
        heap_caps_malloc(packed_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    s_rows = static_cast<uint16_t *>(
        heap_caps_malloc(size_t(s_w) * kExpandRows * sizeof(uint16_t),
                         MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (!s_indexed || !s_rows) {
      heap_caps_free(s_indexed);
      heap_caps_free(s_rows);
      s_indexed = nullptr;
      s_rows = nullptr;
      ESP_LOGE(TAG, "compact framebuffer alloc failed");
      return;
    }
    memset(s_indexed, 0, packed_bytes);
#if defined(XIAOKE_LANGUAGE_FONT_SELECTED) && !CONFIG_ESPTOOLPY_FLASHSIZE_4MB
    if (!Board::GetInstance().MonochromeDisplay()) {
      const size_t bank_bytes = (size_t(s_w) * s_h + 7) / 8;
      s_palette_bank = static_cast<uint8_t *>(
          heap_caps_malloc(bank_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
      if (s_palette_bank)
        memset(s_palette_bank, 0, bank_bytes);
    }
#endif
    ESP_LOGI(TAG, "indexed framebuffer %dx%d (%u bytes + row buffer)", s_w, s_h,
             unsigned(packed_bytes + (s_palette_bank ? (size_t(s_w) * s_h + 7) / 8 : 0)));
    return;
  }
  if (!s_fb) {
    // OLED 只有 8/16KiB，不要求其驱动具备局部刷新能力。
    s_fb = static_cast<uint16_t *>(
        heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  }
  if (!s_fb) {
    ESP_LOGE(TAG, "framebuffer alloc failed (%u bytes)", (unsigned)bytes);
    return;
  }
  memset(s_fb, 0, bytes);
  ESP_LOGI(TAG, "software framebuffer %dx%d ready", s_w, s_h);
}

void base_display_clear(uint16_t color) {
#if XIAOKE_CARD_ARTWORK
  s_thumbnail_count = 0;
#endif
  if (s_indexed) {
    s_palette[0] = color;
    s_palette_size = 1;
    s_palette_warned = false;
    memset(s_indexed, 0, (size_t(s_w) * s_h + 1) / 2);
    if (s_palette_bank)
      memset(s_palette_bank, 0, (size_t(s_w) * s_h + 7) / 8);
    return;
  }
  if (!s_fb) {
    return;
  }
  for (int i = 0; i < s_w * s_h; ++i) {
    s_fb[i] = color;
  }
}

#ifdef XIAOKE_PREVIEW_ELEMENTS
struct GlyphAudit {
  unsigned cp;
  int size, x, y;
  PreviewGlyphSource source;
  bool screen_clipped = false, window_clipped = false;
  unsigned painted = 0, contrasting = 0;
  static GlyphAudit *active;

  GlyphAudit(unsigned cp, int size, int x, int y, PreviewGlyphSource source)
      : cp(cp), size(size), x(x), y(y), source(source) {
    if (preview_glyph_audit_enabled)
      active = this;
  }
  ~GlyphAudit() {
    if (active == this) {
      active = nullptr;
      preview_glyph(cp, size, source, x, y, screen_clipped, window_clipped,
                    painted, contrasting);
    }
  }
};
GlyphAudit *GlyphAudit::active = nullptr;
static bool s_audit_text_window;

static void audit_ink_bounds(int x, int y, int right, int bottom) {
  if (auto *audit = GlyphAudit::active) {
    // A marquee or reader may intentionally extend ink beyond its viewport.
    // Test the intersection against panel bounds independently of that crop.
    audit->window_clipped |= s_audit_text_window &&
        (x < s_text_left || y < s_text_top || right > s_text_right || bottom > s_text_bottom);
    audit->screen_clipped |=
        ((!s_audit_text_window || s_text_left < 0) && x < 0) ||
        ((!s_audit_text_window || s_text_top < 0) && y < 0) ||
        ((!s_audit_text_window || s_text_right > s_w) && right > s_w) ||
        ((!s_audit_text_window || s_text_bottom > s_h) && bottom > s_h);
  }
}

static void audit_ink_pixel(size_t pixel, uint16_t actual) {
  if (auto *audit = GlyphAudit::active) {
    const uint16_t background = s_fb ? s_fb[pixel] : indexed_color(pixel);
    const int delta = 2 * std::abs(int(actual >> 11) - int(background >> 11)) +
        std::abs(int((actual >> 5) & 63) - int((background >> 5) & 63)) +
        2 * std::abs(int(actual & 31) - int(background & 31));
    ++audit->painted;
    audit->contrasting += delta >= 12;
  }
}
#endif

void base_display_pixel(int x, int y, uint16_t color) {
#ifdef XIAOKE_PREVIEW_ELEMENTS
  audit_ink_bounds(x, y, x + 1, y + 1);
#endif
  if ((!s_fb && !s_indexed) || x < std::max(0, s_text_left) || y < std::max(0, s_text_top) ||
      x >= std::min(s_w, s_text_right) || y >= std::min(s_h, s_text_bottom)) {
    return;
  }
  const size_t pixel = size_t(y) * s_w + x;
  if (s_indexed) {
    const uint8_t index = color_index(color);
#ifdef XIAOKE_PREVIEW_ELEMENTS
    audit_ink_pixel(pixel, s_palette[index]);
#endif
    set_index(pixel, index);
  } else {
#ifdef XIAOKE_PREVIEW_ELEMENTS
    audit_ink_pixel(pixel, color);
#endif
    s_fb[pixel] = color;
  }
}

void base_display_rect(int x, int y, int w, int h, uint16_t color) {
  if ((!s_fb && !s_indexed) || w <= 0 || h <= 0) {
    return;
  }
#ifdef XIAOKE_PREVIEW_ELEMENTS
  if (GlyphAudit::active)
    audit_ink_bounds(x, y, x + w, y + h);
#endif
  const int left = std::max({0, x, s_text_left}), top = std::max({0, y, s_text_top});
  const int right = static_cast<int>(
      std::min<int64_t>(std::min(s_w, s_text_right), int64_t(x) + w));
  const int bottom = static_cast<int>(std::min<int64_t>(std::min(s_h, s_text_bottom), int64_t(y) + h));
  if (left >= right || top >= bottom)
    return;
  const uint8_t index = s_indexed ? color_index(color) : 0;
  for (int yy = top; yy < bottom; ++yy) {
    size_t first = size_t(yy) * s_w + left, end = size_t(yy) * s_w + right;
#ifdef XIAOKE_PREVIEW_ELEMENTS
    if (GlyphAudit::active)
      for (size_t pixel = first; pixel < end; ++pixel)
        audit_ink_pixel(pixel, s_indexed ? s_palette[index] : color);
#endif
    if (s_indexed) {
      fill_palette_bank(first, end, index >= 16);
      if (first & 1)
        set_index(first++, index);
      const size_t pairs = (end - first) / 2;
      const uint8_t low = index & 15;
      memset(s_indexed + first / 2, low | (low << 4), pairs);
      first += pairs * 2;
      if (first < end)
        set_index(first, index);
    } else {
      std::fill(s_fb + first, s_fb + end, color);
    }
  }
}

static uint16_t blend(uint16_t ink, uint16_t background, unsigned weight) {
  const unsigned back = 4 - weight;
  const unsigned r = ((ink >> 11) * weight + (background >> 11) * back + 2) >> 2;
  const unsigned g = (((ink >> 5) & 63) * weight + ((background >> 5) & 63) * back + 2) >> 2;
  const unsigned b = ((ink & 31) * weight + (background & 31) * back + 2) >> 2;
  return (r << 11) | (g << 5) | b;
}

void base_display_rounded_rect(int x, int y, int w, int h, int radius,
                               uint16_t color, uint16_t background) {
  radius = std::clamp(radius, 0, std::clamp(std::min(w, h) / 2, 0, 32));
  const uint16_t soft = blend(color, background, 1);
  const uint16_t edge = blend(color, background, 3);
  const bool neutral = std::abs(int(color >> 11) - int(color & 31)) <= 8;
  const uint16_t middle = blend(color, background, 2);
  const int limit = radius * 8;
  const bool capsule = w > h && radius == h / 2;
  base_display_rect(x, y + radius, w, h - 2 * radius, color);
  for (int row = 0; row < radius; ++row) {
    int col = 0;
    for (; col < radius; ++col) {
      int coverage = 0;
      // Sample only the curved corners. A cubic contour eases into the
      // straight sides. Saturated controls use two edge inks and nearby
      // neutral surfaces share a midpoint to fit the indexed palette.
      for (int sy = 1; sy < 8; sy += 2)
        for (int sx = 1; sx < 8; sx += 2) {
          const int dx = 8 * (radius - col) - sx;
          const int dy = 8 * (radius - row) - sy;
          coverage += capsule ? dx * dx + dy * dy <= limit * limit
                              : dx * dx * dx + dy * dy * dy <= limit * limit * limit;
        }
      if (coverage >= 14)
        break;
      if (coverage >= 2) {
        const uint16_t pixel = neutral ? middle : coverage >= 8 ? edge : soft;
        base_display_pixel(x + col, y + row, pixel);
        base_display_pixel(x + w - 1 - col, y + row, pixel);
        base_display_pixel(x + col, y + h - 1 - row, pixel);
        base_display_pixel(x + w - 1 - col, y + h - 1 - row, pixel);
      }
    }
    base_display_rect(x + col, y + row, w - 2 * col, 1, color);
    base_display_rect(x + col, y + h - 1 - row, w - 2 * col, 1, color);
  }
}

void base_display_progress_ring(int x, int y, int diameter, int percent,
                                uint16_t ink, uint16_t track, uint16_t background) {
  const int outer = diameter * 4, cap = std::max(8, diameter / 3);
  const int inner = outer - 2 * cap, centerline = outer - cap;
  // sin(0..90 degrees) in Q8 at one-percent steps of a full turn.
  constexpr int16_t quarter[] = {0, 16, 32, 48, 64, 79, 94, 109, 123,
      137, 150, 163, 175, 187, 197, 207, 216, 224, 232, 238, 243, 248,
      251, 254, 255, 256};
  const auto sine = [&](int step) {
    step %= 100;
    const int half = step % 50;
    const int value = quarter[half <= 25 ? half : 50 - half];
    return step < 50 ? value : -value;
  };
  percent = std::clamp(percent, 0, 100);
  const int end_x = sine(percent) * centerline / 256;
  const int end_y = -sine(percent + 25) * centerline / 256;
  const auto near_cap = [cap](int dx, int dy) {
    return dx * dx + dy * dy <= cap * cap;
  };
  const uint16_t ink_edge = blend(ink, background, 2);
  const uint16_t track_edge = blend(track, background, 2);
  const uint16_t cap_edge = blend(ink, track, 2);
  for (int row = 0; row < diameter; ++row) {
    for (int col = 0; col < diameter; ++col) {
      int ring = 0, filled = 0;
      for (int sy = 1; sy < 8; sy += 2) {
        for (int sx = 1; sx < 8; sx += 2) {
          const int dx = col * 8 + sx - outer, dy = row * 8 + sy - outer;
          const int distance = dx * dx + dy * dy;
          if (distance < inner * inner || distance > outer * outer)
            continue;
          ++ring;
          const int cross = dx * end_y - dy * end_x;
          const bool clockwise = percent <= 50 ? dx >= 0 && cross >= 0
                                               : dx >= 0 || cross >= 0;
          filled += percent >= 100 || (percent > 0 &&
              (clockwise || near_cap(dx, dy + centerline) || near_cap(dx - end_x, dy - end_y)));
        }
      }
      if (ring >= 3) {
        const uint16_t color = ring >= 12 && filled >= 4 && ring - filled >= 4
            ? cap_edge : filled * 2 >= ring
            ? (ring >= 12 ? ink : ink_edge) : (ring >= 12 ? track : track_edge);
        base_display_pixel(x + col, y + row, color);
      }
    }
  }
}

#ifndef XIAOKE_LANGUAGE_FONT_SELECTED
static void draw_char(int x, int y, char c, uint16_t color) {
  if (c < 32 || c > 126) {
    c = '?';
  }
  if (static_cast<size_t>(c - 32) >= sizeof(FONT5X7) / sizeof(FONT5X7[0]))
    c = '?';
  const uint8_t *g = FONT5X7[c - 32];
  for (int col = 0; col < 5; ++col) {
    uint8_t bits = g[col];
    for (int row = 0; row < 7; ++row) {
      if (bits & (1 << row)) {
        base_display_pixel(x + col, y + row, color);
      }
    }
  }
}

#endif

static const uint8_t *wide_glyph(uint32_t codepoint, uint8_t (&decoded)[18]) {
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
  return xiaoke_font::language_glyph(codepoint, decoded);
#else
  static constexpr uint32_t ranges[][2] = {
      {0x3000, 0x303f}, {0x4e00, 0x9fff}, {0xff00, 0xffef}};
  const uint8_t *glyph = nullptr;
  (void)decoded;
  size_t offset = 0;
  for (const auto &range : ranges) {
    if (codepoint >= range[0] && codepoint <= range[1]) {
#if defined(CONFIG_ESPTOOLPY_FLASHSIZE_4MB) && CONFIG_ESPTOOLPY_FLASHSIZE_4MB
      if (xiaoke_font::compact_glyph(offset + codepoint - range[0], decoded))
        glyph = decoded;
#else
      glyph = xiaoke_font::kCjk12 + (offset + codepoint - range[0]) * 18;
#endif
      break;
    }
    offset += range[1] - range[0] + 1;
  }
  if (!glyph) {
    offset = 0;
    for (const auto &range : xiaoke_font::kSupplementRanges) {
      if (codepoint >= range[0] && codepoint <= range[1]) {
        glyph =
            xiaoke_font::kSupplement12 + (offset + codepoint - range[0]) * 18;
        break;
      }
      offset += range[1] - range[0] + 1;
    }
  }
  if (!glyph) {
    offset = 0;
    for (const auto &range : xiaoke_font::kCommonSymbolRanges) {
      if (codepoint >= range[0] && codepoint <= range[1]) {
        glyph = xiaoke_font::kCommonSymbols12 + (offset + codepoint - range[0]) * 18;
        break;
      }
      offset += range[1] - range[0] + 1;
    }
  }
  return glyph;
#endif
}

static bool wide_ink(const uint8_t *glyph, int row, int col) {
  if (!glyph)
    return ((row == 1 || row == 10) && col >= 1 && col <= 10) ||
           ((col == 1 || col == 10) && row >= 1 && row <= 10);
  const int bit = row * 12 + col;
  return (glyph[bit / 8] & (0x80 >> (bit & 7))) != 0;
}

static void draw_body_glyph(int x, int y, uint32_t codepoint, uint16_t color) {
  uint8_t decoded[18];
  const auto *glyph = wide_glyph(codepoint, decoded);
#ifdef XIAOKE_PREVIEW_ELEMENTS
  GlyphAudit audit(codepoint, 12, x, y, !glyph ? PreviewGlyphSource::missing : PreviewGlyphSource::solid);
#endif
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
  if (!glyph)
    glyph = wide_glyph(0xfffd, decoded);
#endif
  for (int row = 0; row < 12; ++row) {
    for (int col = 0; col < 12; ++col) {
      if (wide_ink(glyph, row, col))
        base_display_pixel(x + col, y + row, color);
    }
  }
}

#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
static void draw_text_pixel(int x, int y, uint16_t color, unsigned coverage) {
  if (coverage == 3) {
    base_display_pixel(x, y, color);
    return;
  }
  if ((!s_fb && !s_indexed) || x < std::max(0, s_text_left) ||
      y < std::max(0, s_text_top) || x >= std::min(s_w, s_text_right) ||
      y >= std::min(s_h, s_text_bottom)) {
#ifdef XIAOKE_PREVIEW_ELEMENTS
    if (coverage >= 2)
      audit_ink_bounds(x, y, x + 1, y + 1);
#endif
    return;
  }
  if (Board::GetInstance().MonochromeDisplay() || (s_indexed && !s_palette_bank)) {
    if (coverage >= 2)
      base_display_pixel(x, y, color);
    return;
  }
  // Blend against the actual pixel so selected cards and normal cards do
  // not reuse an edge color mixed for a different surface.
  const size_t pixel = size_t(y) * s_w + x;
  const uint16_t bg = s_fb ? s_fb[pixel] : indexed_color(pixel);
  const unsigned back = 3 - coverage;
  const unsigned r = ((color >> 11) * coverage + (bg >> 11) * back + 1) / 3;
  const unsigned g = (((color >> 5) & 63) * coverage + ((bg >> 5) & 63) * back + 1) / 3;
  const unsigned b = ((color & 31) * coverage + (bg & 31) * back + 1) / 3;
  base_display_pixel(x, y, uint16_t((r << 11) | (g << 5) | b));
}

// Resample coverage only when a larger native glyph must fit a smaller cell.
// Weighted pixel areas retain narrow strokes on both axes.
static void draw_smaller_glyph(int x, int y, const uint8_t *mask, int sw, int sh,
                               int width, int height, uint16_t color) {
  for (int dy = 0; dy < height; ++dy) {
    for (int dx = 0; dx < width; ++dx) {
      unsigned sum = 0;
      for (int sy = dy * sh / height; sy * height < (dy + 1) * sh; ++sy) {
        const int wy = std::min((sy + 1) * height, (dy + 1) * sh) - std::max(sy * height, dy * sh);
        for (int sx = dx * sw / width; sx * width < (dx + 1) * sw; ++sx) {
          const int wx = std::min((sx + 1) * width, (dx + 1) * sw) - std::max(sx * width, dx * sw);
          sum += mask[sy * sw + sx] * wx * wy;
        }
      }
      const unsigned coverage = (sum + sw * sh / 2) / (sw * sh);
      if (coverage) draw_text_pixel(x + dx, y + dy, color, coverage);
    }
  }
}

template <typename Reader>
static void draw_native_coverage(int x, int y, unsigned width, unsigned top, unsigned bottom,
                                 uint32_t cp, uint16_t color, int source, int target,
                                 uint8_t *mask, Reader reader) {
#ifdef XIAOKE_PREVIEW_ELEMENTS
  GlyphAudit audit(cp, target, x, y, PreviewGlyphSource::native);
#endif
  const int pixels = width * (bottom - top);
  int bit = 0;
  while (reader.more() && bit < pixels) {
    const unsigned run = reader.next();
    const int count = (run & 127) + 1;
    if (run & 128) {
      bit += 4 * count;
      continue;
    }
    for (int i = 0; i < count && reader.more() && bit < pixels; ++i) {
      const uint8_t byte = reader.next();
      for (int shift = 6; shift >= 0 && bit < pixels; shift -= 2, ++bit) {
        const unsigned ink = (byte >> shift) & 3;
        const int col = bit % width, row = top + bit / width;
        if (mask) mask[row * width + col] = ink;
        else if (ink) draw_text_pixel(x + col, y + row, color, ink);
      }
    }
  }
  if (mask && width)
    draw_smaller_glyph(x, y, mask, width, source,
                       std::min<int>(width, heading_font::advance(cp, target)), target, color);
}

static void draw_native_glyph(int x, int y, const device_font::NativeGlyph &native,
                              uint16_t color, int source, int target, uint8_t *mask) {
  const auto &glyph = *native.glyph;
  draw_native_coverage(x, y, glyph.width, glyph.top, glyph.bottom, native.codepoint,
                       color, source, target, mask, device_font::GlyphReader(native));
}

[[gnu::noinline]] static void draw_reduced_native(int x, int y, const device_font::NativeGlyph &glyph,
                                                  uint16_t color, int source, int target) {
  uint8_t mask[32 * 32]{};
  draw_native_glyph(x, y, glyph, color, source, target, mask);
}
static device_font::NativeGlyph sized_native_glyph(uint32_t cp, int size, int &source) {
  auto glyph = device_font::native(size, cp);
  source = size;
  if (!glyph.glyph) {
    // Layout fits can produce sizes between the precompiled optical sizes.
    for (int candidate : {12, 14, 16, 18, 20, 22, 24, 28, 32}) {
      if (candidate <= size || candidate > device_font::max_size) continue;
      glyph = device_font::native(candidate, cp);
      if (glyph.glyph) { source = candidate; break; }
    }
  }
  if (!glyph.glyph && device_font::catalog_size) {
    glyph = device_font::native(-1, cp);
    source = device_font::catalog_size;
  }
  if (!glyph.glyph && size > device_font::max_size && device_font::max_size > 0) {
    source = device_font::max_size;
    glyph = device_font::native(source, cp);
  }
  return glyph;
}

[[gnu::noinline]] static void draw_downloaded_title_glyph(int x, int y, const title_glyphs::Glyph &glyph,
                                                         uint16_t color, int size) {
  struct Reader {
    const uint8_t *current, *end;
    bool more() const { return current < end; }
    uint8_t next() { return *current++; }
  };
  uint8_t mask[32 * 32]{};
  draw_native_coverage(x, y, glyph.width, glyph.top, glyph.bottom, glyph.codepoint,
                       color, glyph.size, size, glyph.size > size ? mask : nullptr,
                       Reader{glyph.data.data(), glyph.data.data() + glyph.length});
}

static void draw_app_title(int x, int y, const char *text, uint16_t color, int size) {
  // Use one optical source for the surface, independent of a name's contents.
  const int source = size <= 12 || device_font::max_size < 18 ? 12 : device_font::max_size;
  const int target = std::min(size, source);
  y += (size - target) / 2;
  for (const char *p = text; *p;) {
    const uint32_t cp = text_metrics::next(p);
    const int advance = source == 12 ? text_metrics::advance(cp) : heading_font::advance(cp, size);
    if (cp > ' ' && cp != 127) {
      uint8_t body[18];
      auto glyph = source == 12 ? device_font::NativeGlyph{} : device_font::native(source, cp);
      if (!glyph.glyph && device_font::catalog_size == source)
        glyph = device_font::native(-1, cp);
      if (source == 12 && wide_glyph(cp, body)) {
        draw_body_glyph(x, y, cp, color);
      } else if (glyph.glyph) {
        if (source == target) draw_native_glyph(x, y, glyph, color, source, target, nullptr);
        else draw_reduced_native(x, y, glyph, color, source, target);
      } else if (const auto *downloaded = title_glyphs::cache.find(cp, source)) {
        draw_downloaded_title_glyph(x, y, *downloaded, color, target);
      } else {
        title_glyphs::cache.request(cp, source);
        const auto missing = device_font::native(source, 0xfffd);
        if (missing.glyph) {
          if (source == target) draw_native_glyph(x, y, missing, color, source, target, nullptr);
          else draw_reduced_native(x, y, missing, color, source, target);
        } else {
          const int width = std::max(4, std::min(advance, target) - 2);
          const int height = std::max(4, target - 3);
          const int left = x + (advance - width) / 2;
          base_display_rect(left, y + 1, width, 1, color);
          base_display_rect(left, y + height, width, 1, color);
          base_display_rect(left, y + 1, 1, height, color);
          base_display_rect(left + width - 1, y + 1, 1, height, color);
        }
      }
    }
    x += advance;
  }
}
#endif

static void draw_sized_glyph(int x, int y, uint32_t cp, uint16_t color, int size,
                             [[maybe_unused]] int lookup_size) {
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
  int source;
  const auto glyph = sized_native_glyph(cp, lookup_size, source);
  if (glyph.glyph) {
    if (source > size) draw_reduced_native(x, y, glyph, color, source, size);
    else draw_native_glyph(x, y + (size - source) / 2, glyph, color, source, source, nullptr);
    return;
  }
#else
  if (cp < 128) {
    draw_char(x, y + std::max(0, size - 7) / 2, static_cast<char>(cp), color);
    return;
  }
#endif
  if (size >= 12) {
    draw_body_glyph(x + (heading_font::advance(cp, size) - text_metrics::advance(cp)) / 2,
                    y + (size - 12) / 2, cp, color);
    return;
  }
  // Tiny displays may condense the 12 px fallback. Project each occupied
  // source pixel once so a one-pixel stroke cannot disappear.
  uint8_t decoded[18];
  const auto *body = wide_glyph(cp, decoded);
#ifdef XIAOKE_PREVIEW_ELEMENTS
  GlyphAudit audit(cp, size, x, y, body ? PreviewGlyphSource::scaled : PreviewGlyphSource::missing);
#endif
  const int sw = std::min(12, text_metrics::advance(cp));
  const int width = std::min(sw, heading_font::advance(cp, size));
  for (int row = 0; row < 12; ++row)
    for (int col = 0; col < sw; ++col)
      if (wide_ink(body, row, col))
        base_display_pixel(x + (2 * col + 1) * width / (2 * sw), y + (2 * row + 1) * size / 24, color);
}

void base_display_heading(int x, int y, const char *text, uint16_t color,
                          uint16_t background, int size, [[maybe_unused]] bool app_title) {
  if (!text || size <= 0)
    return;
  (void)background;
  int lookup_size = size;
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
  if (app_title) {
    draw_app_title(x, y + 3, text, color, size);
    return;
  }
  // Use one raster size throughout the heading. If the title atlas cannot
  // cover the whole run, use the natural body size for the whole run.
  bool use_body = false;
  if (size >= 12) {
    for (const char *p = text; *p;) {
      const auto cp = text_metrics::next(p);
      if (cp <= ' ' || cp == 127) continue;
      int source;
      if (!sized_native_glyph(cp, size, source).glyph || (size == 12 && source > size)) {
        use_body = true;
        break;
      }
      lookup_size = std::max(lookup_size, source);
    }
  }
#endif
  for (const char *p = text; *p;) {
    const auto cp = text_metrics::next(p);
    const auto advance = heading_font::advance(cp, size);
    if (cp > ' ' && cp != 127) {
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
      if (use_body)
        draw_body_glyph(x + (advance - text_metrics::advance(cp)) / 2, y + 3 + (size - 12) / 2,
                        cp, color);
      else
#endif
        draw_sized_glyph(x, y + 3, cp, color, size, lookup_size);
    }
    x += advance;
  }
}

void base_display_text(int x, int y, const char *text, uint16_t color,
                       uint8_t size) {
  if (!text)
    return;
  size = std::max<uint8_t>(1, size);
  int cx = x;
  const bool wide = text_metrics::height(text) == 12;
  for (const char *p = text; *p;) {
    const uint32_t cp = text_metrics::next(p);
    if (cp == '\n') {
      cx = x;
      y += (wide ? 13 : 8) * size;
      continue;
    }
    const int advance = text_metrics::advance(cp);
    if (cp > ' ' && cp != 127 && cx + advance * size > s_text_left && cx < s_text_right) {
      draw_sized_glyph(cx, y, cp, color, 12 * size, 12 * size);
    }
    cx += advance * size;
  }
}

void base_display_text_clipped(int x, int y, const char *text, uint16_t color,
                               int left, int right, int top, int bottom) {
#ifdef XIAOKE_PREVIEW_ELEMENTS
  const bool previous_window = s_audit_text_window;
  s_audit_text_window = true;
#endif
  const int previous_left = s_text_left, previous_right = s_text_right;
  const int previous_top = s_text_top, previous_bottom = s_text_bottom;
  s_text_top = std::max(previous_top, top);
  s_text_bottom = std::min(previous_bottom, bottom);
  s_text_left = std::max(previous_left, left);
  s_text_right = std::min(previous_right, right);
  if (s_text_left < s_text_right)
    base_display_text(x, y, text, color, 1);
  s_text_left = previous_left;
#ifdef XIAOKE_PREVIEW_ELEMENTS
  s_audit_text_window = previous_window;
#endif
  s_text_right = previous_right;
  s_text_top = previous_top;
  s_text_bottom = previous_bottom;
}

void base_display_flush_rows(int y, int rows) {
  const int end = std::min(s_h, y + rows);
  y = std::max(0, y);
  if (y >= end)
    return;
  auto &board = Board::GetInstance();
  if (!board.SupportsPartialFlush()) {
    base_display_flush();
    return;
  }
  if (s_fb)
    board.FlushDisplayRows(s_fb + size_t(y) * s_w, y, end - y);
  else if (s_indexed) {
    for (; y < end; y += kExpandRows) {
      const int count = std::min(kExpandRows, end - y);
      const size_t first = size_t(y) * s_w;
      for (size_t i = 0; i < size_t(count) * s_w; ++i) {
        const size_t pixel = first + i;
        s_rows[i] = indexed_color(pixel);
      }
#if XIAOKE_CARD_ARTWORK
      for (size_t i = 0; i < s_thumbnail_count; ++i)
        draw_thumbnail(s_rows, y, count, s_thumbnails[i]);
#endif
      board.FlushDisplayRows(s_rows, y, count);
    }
  }
}

void base_display_flush(void) {
  if (s_fb) {
    Board::GetInstance().FlushDisplay(s_fb);
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
    lab_hash_flushed_rows(s_fb, 0, s_h);
#endif
  } else if (s_indexed) {
    for (int y = 0; y < s_h; y += kExpandRows) {
      const int rows = std::min(kExpandRows, s_h - y);
      const size_t first = size_t(y) * s_w, count = size_t(rows) * s_w;
      for (size_t i = 0; i < count; ++i) {
        const size_t pixel = first + i;
        s_rows[i] = indexed_color(pixel);
      }
#if XIAOKE_CARD_ARTWORK
      for (size_t i = 0; i < s_thumbnail_count; ++i)
        draw_thumbnail(s_rows, y, rows, s_thumbnails[i]);
#endif
      Board::GetInstance().FlushDisplayRows(s_rows, y, rows);
#ifdef CONFIG_XIAOKE_LAB_DIAGNOSTICS
      lab_hash_flushed_rows(s_rows, y, rows);
#endif
    }
  }
}

int base_display_width(void) { return s_w; }

int base_display_height(void) { return s_h; }
