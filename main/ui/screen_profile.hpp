#pragma once

#include "board.h"
#include <algorithm>
#include <cstring>
#ifdef HOST_TEST
#include <cstdlib>
#endif

#define XIAOKE_UI_MEDIUM_SHORT_EDGE 240
#define XIAOKE_UI_LARGE_SHORT_EDGE 480

namespace base_ui {
enum class ScreenClass { Small, Medium, Large };

constexpr ScreenClass screen_class(int width, int height) {
  const int short_edge = std::min(width, height);
  if (short_edge < XIAOKE_UI_MEDIUM_SHORT_EDGE)
    return ScreenClass::Small;
  return short_edge < XIAOKE_UI_LARGE_SHORT_EDGE ? ScreenClass::Medium : ScreenClass::Large;
}

// Class rules govern which navigation elements a panel supports. Its exact
// geometry, touch capability and monochrome behavior are applied afterwards.
inline bool single_primary_key(const Board &board) {
  return !strcmp(board.PhysicalNavigationHint(), "Click: next; double-click: open; hold: return");
}

constexpr bool uses_single_page(ScreenClass size, bool touch, bool one_key) {
  return size == ScreenClass::Small || (!touch && one_key);
}

inline bool has_column_pages(const Board &board) {
#ifdef XIAOKE_UI_SCREEN_CLASS
  constexpr auto size = static_cast<ScreenClass>(XIAOKE_UI_SCREEN_CLASS);
#else
  auto size = screen_class(board.DisplayWidth(), board.DisplayHeight());
#ifdef HOST_TEST
  if (const auto *override_class = std::getenv("XIAOKE_PREVIEW_SCREEN_CLASS");
      override_class && !strcmp(override_class, "medium"))
    size = ScreenClass::Medium;
#endif
#endif
  const bool has_pointer = board.HasPointer();
  return !uses_single_page(size, has_pointer, single_primary_key(board)) &&
         (has_pointer || board.HasPhysicalColumnGesture());
}
} // namespace base_ui
