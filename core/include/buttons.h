#pragma once
#include <cstdint>

enum class Press : uint8_t { None, Short, Hold };

// Turns the raw state of one button into presses. Call it about every 10 ms.
class Button {
 public:
  // Short comes when the button goes up. Hold comes after 0.7 s and then every 0.5 s.
  Press update(bool down, uint32_t ms);

 private:
  // A button that is down at the start means nothing until it was up once.
  bool raw_ = true, steady_ = true, ready_ = false;
  bool held_ = false;
  uint32_t changed_ = 0, next_hold_ = 0;
};
