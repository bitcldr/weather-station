#pragma once
#include <cstdint>

// The power chip AXP2101.
namespace device {

struct Power {
  bool on_battery;
  uint8_t pct;
};
Power power_read();

}  // namespace device
