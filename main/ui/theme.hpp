#pragma once
#include <cstdint>

namespace base_ui {
constexpr uint16_t rgb565(unsigned rgb) {
  return ((((rgb >> 16) & 255) * 31 + 127) / 255 << 11) |
         ((((rgb >> 8) & 255) * 63 + 127) / 255 << 5) |
         (((rgb & 255) * 31 + 127) / 255);
}

struct Palette {
  uint16_t background, text, muted, surface, selected, accent, primary, on_primary;
  uint16_t secondary, line, danger, danger_fill, success, warning;
  uint16_t selected_text, destructive_surface, confirmation_surface, destructive_text, action_surface;
};

enum class StatusTone { Notice, Success, Warning, Failure, Neutral };
inline constexpr uint16_t status_ink(const Palette &colors, StatusTone tone) {
  switch (tone) {
  case StatusTone::Success: return colors.success;
  case StatusTone::Warning: return colors.warning;
  case StatusTone::Failure: return colors.danger;
  case StatusTone::Notice: return colors.accent;
  case StatusTone::Neutral: return colors.text;
  }
  return colors.accent;
}

inline constexpr Palette palette(bool mono, bool paper = false) {
  if (paper && mono)
    return {0xffff, 0, 0, 0xffff, 0, 0, 0, 0xffff, 0xffff, 0, 0, 0, 0, 0,
            0xffff, 0xffff, 0xffff, 0, 0xffff};
  if (mono)
    return {0, 0xffff, 0xffff, 0, 0xffff, 0xffff, 0xffff, 0, 0, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff,
            0, 0, 0, 0xffff, 0};
// Apple HIG grouped surfaces and increased-contrast semantic accents.
#if defined(XIAOKE_UI_DARK) && XIAOKE_UI_DARK
  return {rgb565(0x000000), rgb565(0xffffff), rgb565(0xaeaeb2),
          rgb565(0x1c1c1e), rgb565(0x2c2c2e), rgb565(0x5cb8ff),
          rgb565(0x1e6ef4), rgb565(0xffffff), rgb565(0x2c2c2e),
          rgb565(0x38383a), rgb565(0xff6165), rgb565(0xe9152d), rgb565(0x60d68b), rgb565(0xffc56c),
          rgb565(0x5cb8ff), rgb565(0x1c1c1e), rgb565(0x1c1c1e), rgb565(0xff6165), rgb565(0x1c1c1e)};
#else
  constexpr auto neutral_action = rgb565(0xd8d8dc);  // Apple HIG systemGray5, increased contrast.
  // Blend HIG blue at 38% and HIG red at 30% (26% for confirmation) over white.
  // Their title inks use 57% blue and 55% red over black for small-text contrast.
  return {rgb565(0xf2f2f7), rgb565(0x000000), rgb565(0x505056),
          rgb565(0xffffff), rgb565(0xaac8fb), rgb565(0x005fcb),
          rgb565(0x1e6ef4), rgb565(0xffffff), neutral_action,
          rgb565(0xc6c6c8), rgb565(0xc51b2a), rgb565(0xe9152d), rgb565(0x1f713b), rgb565(0x8a5200),
          rgb565(0x113f8b), rgb565(0xf8b9c0), rgb565(0xf9c2c8), rgb565(0x800c19), neutral_action};
#endif
}

struct Box {
  int x, y, width, height;
  bool contains(int px, int py) const {
    return px >= x && px < x + width && py >= y && py < y + height;
  }
};
}
