#pragma once
#include <cstdint>
#include "../boards/common/primary_button_input.hpp"
#ifndef XIAOKE_SELECTION_BACK
#define XIAOKE_SELECTION_BACK 0
#endif
#ifndef XIAOKE_BACK_DIRECTION
#define XIAOKE_BACK_DIRECTION 0
#endif
namespace base_ui {
enum class PrimaryAction { None, Execute, Back, Hold, Triple };
class PrimaryClick {
public:
  // Raw debounced key level: no BSP click can leak into a new page.
  PrimaryAction UpdateLevel(bool down, int64_t now, bool double_click = true,
                            uint8_t source = 0, bool triple_click = false) {
    if (down && !down_) {
      down_ = true;
      since_ = now;
      held_ = false;
      ignored_ = pending_ && now - at_ <= kDoubleClickDelay && source != pending_source_;
      source_ = source;
      if (pending_ && now - at_ > kDoubleClickDelay) {
        return FinishClicks();
      }
    }
    if (down && !ignored_) {
      if (!held_ && now - since_ >= kHoldDelay) {
        held_ = true;
        Cancel();
        return PrimaryAction::Hold;
      }
      return PrimaryAction::None;
    }
    if (down_) {
      down_ = down;
      if (ignored_) {
        ignored_ = down;
      } else if (held_) {
        held_ = false;
        return PrimaryAction::None;
      } else if (now - since_ >= kHoldDelay) {
        Cancel();
        return PrimaryAction::Hold;
      } else if (!double_click) {
        return PrimaryAction::Execute;
      } else if (pending_ && since_ - at_ <= kDoubleClickDelay) {
        if (!triple_click || double_pending_) {
          const auto action = double_pending_ ? PrimaryAction::Triple : PrimaryAction::Back;
          Cancel();
          return action;
        }
        double_pending_ = true;
        at_ = now;
      } else {
        pending_ = true;
        pending_source_ = source_;
        at_ = now;
      }
    }
    if (pending_ && now - at_ >= kDoubleClickDelay) {
      return FinishClicks();
    }
    return PrimaryAction::None;
  }
  void Cancel() { pending_ = double_pending_ = false; }
  bool InProgress() const { return down_ || pending_; }
  void DiscardPress(bool down = false) {
    down_ = held_ = down;
    ignored_ = false;
    Cancel();
  }

  template <typename Consumer>
  void Replay(const PrimaryButtonInput& input, int64_t now, bool double_click, Consumer consume,
              bool triple_click = false) {
    if (input.overflow) {
      down_ = held_ = input.down;
      ignored_ = false;
      since_ = now;
      Cancel();
      consume(false, PrimaryAction::None, input.source);
      return;
    }
    for (unsigned i = 0; i < input.count; ++i) {
      const auto edge = input.edges[i];
      // Resolve deadlines on the edge so the consumer sees the new press
      // before acting on an expired single click.
      consume(edge.down, UpdateLevel(edge.down, edge.at_us, double_click, edge.source, triple_click),
              edge.source);
    }
    consume(input.down, UpdateLevel(input.down, now, double_click, input.source, triple_click),
            input.source);
  }

private:
  PrimaryAction FinishClicks() {
    const auto action = double_pending_ ? PrimaryAction::Back : PrimaryAction::Execute;
    Cancel();
    return action;
  }
  static constexpr int64_t kDoubleClickDelay = 350000;
  static constexpr int64_t kHoldDelay = 600000;
  bool down_ = false, held_ = false, pending_ = false, ignored_ = false;
  bool double_pending_ = false;
  uint8_t source_ = 0, pending_source_ = 0;
  int64_t since_ = 0, at_ = 0;
};
// A gesture belongs to the control where the finger first landed. Dragging
// off the main button or losing its sample must never execute the selection.
class TouchPrimary {
public:
  struct Sample {
    bool captured, cancelled;
  };
  Sample Update(bool valid, bool down, bool inside) {
    if (!valid) {
      const bool cancelled = down_;
      contact_ = true;
      down_ = false;
      return {captured_, cancelled};
    }
    if (!down) {
      const bool captured = captured_;
      contact_ = captured_ = down_ = false;
      return {captured, false};
    }
    if (!contact_) {
      contact_ = true;
      captured_ = down_ = inside;
    }
    const bool cancelled = down_ && !inside;
    if (cancelled)
      down_ = false;
    return {captured_, cancelled};
  }
  void Cancel() { down_ = false; }
  bool Down() const { return down_; }
private:
  bool contact_ = false, captured_ = false, down_ = false;
};
enum class DirectionAction { None, Step, Page };
class DirectionPress {
public:
  DirectionAction Update(bool down, bool edge, int64_t now, bool step_on_press = false,
                         int64_t hold_us = 600000) {
    if (down && !down_) {
      down_ = true;
      handled_ = step_on_press;
      since_ = now;
      return step_on_press ? DirectionAction::Step : DirectionAction::None;
    }
    if (Pending() && now - since_ >= hold_us) {
      down_ = down;
      handled_ = true;
      return DirectionAction::Page;
    }
    if (down_)
      return down ? DirectionAction::None : Release();
    return edge ? DirectionAction::Step : DirectionAction::None;
  }

  bool InProgress() const { return down_; }
  bool Pending() const { return down_ && !handled_; }
  void Cancel() { handled_ = true; }
  void Discard(bool down) {
    down_ = down;
    Cancel();
  }

private:
  DirectionAction Release() {
    down_ = false;
    return handled_ ? DirectionAction::None : DirectionAction::Step;
  }
  bool down_ = false, handled_ = false;
  int64_t since_ = 0;
};
// Dedicated direction keys repeat in the UI, independent of whether a BSP
// supplies one press edge, repeated edges, or a sampled raw level.
class DirectionRepeat {
public:
  void Discard(bool down) {
    down_ = false;
    blocked_ = down;
  }
  bool Update(bool down, bool edge, int64_t now) {
    if (blocked_) {
      blocked_ = down;
      return false;
    }
    if (down) {
      if (!down_) {
        down_ = true;
        next_ = now + 420000;
        return true;
      }
      if (now >= next_) {
        next_ = now + 110000;
        return true;
      }
      return false;
    }
    if (down_) {
      down_ = false;
      return false;
    }
    return edge;
  }

private:
  bool down_ = false, blocked_ = false;
  int64_t next_ = 0;
};
} // namespace base_ui
