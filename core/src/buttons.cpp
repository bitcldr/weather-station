#include "buttons.h"

namespace {
constexpr uint32_t kSteadyMs = 30, kHoldMs = 700, kRepeatMs = 500;
}

Press Button::update(bool down, uint32_t ms) {
  if (down != raw_) {
    raw_ = down;
    changed_ = ms;
  }
  if (raw_ != steady_ && ms - changed_ >= kSteadyMs) {
    steady_ = raw_;
    if (steady_) {
      held_ = false;
      next_hold_ = changed_ + kHoldMs;
    } else {
      const bool counts = ready_ && !held_;
      ready_ = true;
      if (counts) return Press::Short;
    }
  }
  if (ready_ && steady_ && raw_ && int32_t(ms - next_hold_) >= 0) {
    held_ = true;
    next_hold_ += kRepeatMs;
    return Press::Hold;
  }
  return Press::None;
}
