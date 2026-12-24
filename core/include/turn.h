#pragma once
#include <cstdint>

// Decides which edge of the screen is the bottom, from the direction of gravity.
class Turn {
 public:
  // Gravity along the screen in g: x to the right, y down, z into the screen. All for the
  // unturned screen. Returns the quarter turns, counterclockwise, that make the picture upright.
  int update(float x, float y, float z, uint32_t ms);

 private:
  int now_ = 0, wanted_ = 0;
  bool known_ = false;
  uint32_t since_ = 0;
};
