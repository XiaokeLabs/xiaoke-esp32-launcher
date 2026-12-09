#pragma once
#include "fonts/heading_advances.hpp"
#include "fonts/language_advances.hpp"
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
#include "fonts/device_font_metrics.hpp"
#endif

namespace heading_font {
inline int height(int size) { return size + 6; }
inline int advance(uint32_t codepoint, int size) {
#ifdef XIAOKE_LANGUAGE_FONT_SELECTED
  const auto cp = codepoint < 32 || codepoint == 127 ? ' ' : codepoint;
  return device_font::advance(cp, size);
#else
  const int source_size = size < 24 ? 18 : 24;
  int width;
  if (codepoint >= 128)
    width = xiaoke_font::language_advance(codepoint, source_size);
  else {
    if (codepoint < 32 || codepoint == 127)
      codepoint = ' ';
    width = source_size == 24 ? xiaoke_font::kHeadingAdvance24[codepoint - 32]
                              : xiaoke_font::kHeadingAdvance18[codepoint - 32];
  }
  return (width * size + source_size / 2) / source_size;
#endif
}
}
