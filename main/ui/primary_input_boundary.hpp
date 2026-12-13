#pragma once
#include "button_names.hpp"
#include "primary_click.hpp"

namespace base_ui {
inline void discard_primary_input(Board &board, PrimaryClick &click) {
  const bool swap = swaps_primary_key(board);
  PrimaryButtonInput queued;
  if (!swap && board.TakePrimaryButtonInput(queued)) {
    click.DiscardPress(queued.down);
    return;
  }
  click.DiscardPress(board.ButtonRead(swap ? BoardButton::Back : BoardButton::Ok));
}
} // namespace base_ui
