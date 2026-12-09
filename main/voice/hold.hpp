#pragma once
#include <cstdint>
namespace voice_input {
enum class Edge { None, Begin, End, Cancel };
// Failed samples and dragged-out presses cancel; neither can submit audio or
// turn a consumed long press into a tap/installation.
class Hold {
public:
  Edge Update(bool valid, bool down, bool inside, int64_t now) {
    if (!valid) {
      bool was = active_;
      active_ = false;
      pressed_ = false;
      blocked_ = true;
      return was ? Edge::Cancel : Edge::None;
    }
    if (!down) {
      bool was = active_;
      active_ = pressed_ = blocked_ = false;
      return was ? Edge::End : Edge::None;
    }
    if (blocked_)
      return Edge::None;
    if (!inside) {
      bool was = active_;
      active_ = pressed_ = false;
      blocked_ = true;
      return was ? Edge::Cancel : Edge::None;
    }
    if (!pressed_) {
      pressed_ = true;
      since_ = now;
    }
    if (!active_ && now - since_ >= 350000) {
      active_ = true;
      return Edge::Begin;
    }
    return Edge::None;
  }
  bool Active() const { return active_; }
  void Reset() { active_ = pressed_ = blocked_ = false; }

private:
  bool active_ = false, pressed_ = false, blocked_ = false;
  int64_t since_ = 0;
};
} // namespace voice_input
