#pragma once
#include "board.h"
#include "i18n_strings.h"
#include "screen_profile.hpp"
#include <cstdio>
#include <cstring>
#ifdef HOST_TEST
#include <cstdlib>
#endif

#ifndef XIAOKE_BACK_DIRECTION
#define XIAOKE_BACK_DIRECTION 0
#endif
#ifndef XIAOKE_SELECTION_BACK
#define XIAOKE_SELECTION_BACK 0
#endif
#ifndef XIAOKE_CONFIRM_KEY_NAME
#define XIAOKE_CONFIRM_KEY_NAME ""
#endif
#ifndef XIAOKE_BACK_KEY_NAME
#define XIAOKE_BACK_KEY_NAME ""
#endif
#ifndef XIAOKE_PREVIOUS_KEY_NAME
#define XIAOKE_PREVIOUS_KEY_NAME ""
#endif
#ifndef XIAOKE_NEXT_KEY_NAME
#define XIAOKE_NEXT_KEY_NAME ""
#endif
#ifndef XIAOKE_DEDICATED_BACK
#define XIAOKE_DEDICATED_BACK 0
#endif
#ifndef XIAOKE_VOICE_BUTTON
#define XIAOKE_VOICE_BUTTON 1
#endif

namespace base_ui {
enum class KeyName { Confirm, Back, Previous, Next };
inline const char *key_binding(KeyName role) {
#ifdef HOST_TEST
  const char *names[] = {"XIAOKE_PREVIEW_CONFIRM_KEY", "XIAOKE_PREVIEW_BACK_KEY",
                         "XIAOKE_PREVIEW_PREVIOUS_KEY", "XIAOKE_PREVIEW_NEXT_KEY"};
  if (const auto *name = std::getenv(names[static_cast<unsigned>(role)]))
    return name;
#endif
  return role == KeyName::Confirm    ? XIAOKE_CONFIRM_KEY_NAME
         : role == KeyName::Back     ? XIAOKE_BACK_KEY_NAME
         : role == KeyName::Previous ? XIAOKE_PREVIOUS_KEY_NAME
                                     : XIAOKE_NEXT_KEY_NAME;
}
inline const char *key_name(KeyName role) {
  const auto &board = Board::GetInstance();
  if (role == KeyName::Confirm && board.PrimaryControlLabel())
    return board.PrimaryControlLabel();
  if (role == KeyName::Next && board.NextControlLabel())
    return board.NextControlLabel();
  const char *physical = key_binding(role);
  if (*physical)
    return (!strcmp(physical, "BOOT") || !strcmp(physical, "RST") || !strcmp(physical, "PWR"))
               ? physical
               : i18n_text(physical);
  return i18n_text(role == KeyName::Confirm    ? "confirm button"
                   : role == KeyName::Back     ? "back button"
                   : role == KeyName::Previous ? "up button"
                                               : "down button");
}
// Main UI thread only. This text is generated from the selected board's labels;
// on-screen touch controls keep their own action names.
inline char navigation_text[384]{};
inline int selection_back() {
#ifdef HOST_TEST
  if (const auto *value = std::getenv("XIAOKE_PREVIEW_SELECTION_BACK"))
    return std::atoi(value);
#endif
  return XIAOKE_SELECTION_BACK;
}
inline int back_direction() {
#ifdef HOST_TEST
  if (const auto *value = std::getenv("XIAOKE_PREVIEW_BACK_DIRECTION"))
    return std::atoi(value);
#endif
  return XIAOKE_BACK_DIRECTION;
}
inline bool voice_button() {
#ifdef HOST_TEST
  if (const auto *value = std::getenv("XIAOKE_PREVIEW_VOICE_BUTTON"))
    return *value == '1';
#endif
  return XIAOKE_VOICE_BUTTON;
}
inline bool has_independent_back(const Board &board) {
  bool dedicated = XIAOKE_DEDICATED_BACK;
#ifdef HOST_TEST
  if (const auto *value = std::getenv("XIAOKE_PREVIEW_DEDICATED_BACK"))
    dedicated = *value == '1';
#endif
  return dedicated && !back_direction() &&
         !single_primary_key(board) && strcmp(board.name(), "esp-box-lite");
}
inline bool swaps_primary_key(const Board &board) {
  return !single_primary_key(board) &&
         (has_independent_back(board) || selection_back() || back_direction()) &&
         !strcmp(key_binding(KeyName::Back), "BOOT") && strcmp(key_binding(KeyName::Confirm), "BOOT");
}
inline const char *primary_key_name() {
  return swaps_primary_key(Board::GetInstance())
             ? "BOOT"
             : key_name(KeyName::Confirm);
}
inline const char *independent_back_key_name(const Board &board) {
  return key_name(swaps_primary_key(board) ? KeyName::Confirm : KeyName::Back);
}
inline const char *selection_key_name(const Board &board) {
  return (board.NextControlLabel() || *key_binding(KeyName::Next))
      ? key_name(KeyName::Next) : i18n_text("selection button");
}
inline bool show_column_key_hint(const Board &board, bool root_view) {
  return root_view && !board.HasPointer() && has_column_pages(board);
}
inline const char *column_key_hint(const Board &board) {
  const char *source = board.PhysicalNavigationHint();
  const char *key = nullptr;
  if (selection_back())
    key = selection_key_name(board);
  else if (!strncmp(source, "Next:", 5))
    key = key_name(KeyName::Next);
  else if (!strncmp(source, "Previous:", 9))
    key = key_name(KeyName::Previous);
  if (key)
    snprintf(navigation_text, sizeof(navigation_text), i18n_text("Hold %s to switch pages"), key);
  else
    snprintf(navigation_text, sizeof(navigation_text), i18n_text("Hold %s/%s to switch pages"),
             key_name(KeyName::Previous), key_name(KeyName::Next));
  return navigation_text;
}
inline const char *navigation_hint(const Board &board, bool can_speak = true,
                                   bool root_view = false) {
  const char *source = board.PhysicalNavigationHint();
  if (!voice_button() && board.HasPointer())
    return i18n_text(root_view && has_column_pages(board)
                         ? "Tap: open; swipe left/right to switch pages"
                         : "Tap: open; swipe: choose; swipe right: return");
  const char *format;
  if (single_primary_key(board)) {
    format = can_speak ? "%s: next; double: execute; hold: conversation"
                       : "%s: next; double: execute";
    snprintf(navigation_text, sizeof(navigation_text), i18n_text(format), primary_key_name());
  } else if (!strncmp(source, "Turn:", 5)) {
    format = can_speak ? "Turn: choose; %s: execute; double: back; hold: conversation"
                       : "Turn: choose; %s: execute; double: back";
    snprintf(navigation_text, sizeof(navigation_text), i18n_text(format), primary_key_name());
  } else if (selection_back() || !strncmp(source, "Next:", 5) ||
             !strncmp(source, "Previous:", 9)) {
    format = can_speak ? "%s: choose; %s: execute; double: back; hold: conversation"
                       : "%s: choose; %s: execute; double: back";
    const char *direction = selection_back() ? selection_key_name(board)
        : key_name(!strncmp(source, "Next:", 5) ? KeyName::Next : KeyName::Previous);
    snprintf(navigation_text, sizeof(navigation_text), i18n_text(format),
             direction, primary_key_name());
  } else if (has_independent_back(board)) {
    snprintf(navigation_text, sizeof(navigation_text),
             i18n_text("%s/%s: choose; %s: open; %s: return"),
             key_name(KeyName::Previous), key_name(KeyName::Next), primary_key_name(),
             independent_back_key_name(board));
  } else if (back_direction() || strstr(source, "choose;")) {
    format = can_speak ? "%s/%s: choose; %s: execute; double: back; hold: conversation"
                       : "%s/%s: choose; %s: execute; double: back";
    snprintf(navigation_text, sizeof(navigation_text), i18n_text(format),
             key_name(KeyName::Previous), key_name(KeyName::Next), primary_key_name());
  } else
    return i18n_text(source);
  return navigation_text;
}
inline const char *reading_hint(const Board &board, bool can_speak = true) {
  if (board.HasPointer())
    return i18n_text("Swipe to read; swipe right: back");
  const bool single = !selection_back() && single_primary_key(board);
  if (single)
    snprintf(navigation_text, sizeof(navigation_text),
             i18n_text(can_speak
                           ? "%s: scroll; double: back; hold: conversation"
                           : "%s: scroll; double: back"),
             primary_key_name());
  else if (selection_back())
    snprintf(navigation_text, sizeof(navigation_text),
             i18n_text("%s: scroll; double %s: back"),
             selection_key_name(board), primary_key_name());
  else if (has_independent_back(board))
    snprintf(navigation_text, sizeof(navigation_text),
             i18n_text("%s/%s: scroll; %s: back"), key_name(KeyName::Previous),
             key_name(KeyName::Next),
             independent_back_key_name(board));
  else
    snprintf(navigation_text, sizeof(navigation_text),
             i18n_text("%s/%s: scroll; double %s: back"),
             key_name(KeyName::Previous), key_name(KeyName::Next),
             primary_key_name());
  return navigation_text;
}
inline const char *voice_hint(const Board &board) {
  if (board.HasPointer())
    return i18n_text("Hold microphone to start or end conversation");
  snprintf(navigation_text, sizeof(navigation_text),
           i18n_text("Hold %s to start or end conversation"),
           primary_key_name());
  return navigation_text;
}
inline void back_key_hint(const Board &board, char *out, size_t capacity) {
  if (board.HasPointer()) {
    if (capacity)
      out[0] = 0;
  } else if (has_independent_back(board)) {
    snprintf(out, capacity, "%s · %s", independent_back_key_name(board),
             i18n_text("Back"));
  } else {
    snprintf(out, capacity, "%s ×2 · %s", primary_key_name(), i18n_text("Back"));
  }
}
} // namespace base_ui
