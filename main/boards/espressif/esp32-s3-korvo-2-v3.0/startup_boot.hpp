#pragma once

#include "adc_keys.hpp"
#include "debounced_navigation.hpp"
#include "primary_click.hpp"

class KorvoStartupBoot {
public:
  void Sample(bool valid, int mv, int64_t now) {
    if (!valid) {
      key_.Reset();
      click_.DiscardPress();
      pending_ = false;
      waiting_for_release_ = true;
      return;
    }
    const bool down = Korvo3AdcBoot(mv);
    if (waiting_for_release_) {
      if (!down) waiting_for_release_ = false;
      return;
    }
    key_.Update(down ? 4 : 0, now);
    if (click_.UpdateLevel(key_.Read(BoardButton::Ok), now) == base_ui::PrimaryAction::Execute)
      pending_ = true;
  }
  bool Take() {
    const bool pending = pending_;
    pending_ = false;
    return pending;
  }

private:
  DebouncedNavigation key_;
  base_ui::PrimaryClick click_;
  bool pending_ = false, waiting_for_release_ = false;
};
