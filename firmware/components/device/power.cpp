// Registers from the X-Powers data sheet AXP2101 V1.0.
#include "power.h"

#include <algorithm>

#include "i2c_chip.h"

namespace device {
namespace {
constexpr uint8_t kStatus = 0x00, kUsbGood = 1 << 5, kBatteryPresent = 1 << 3;
constexpr uint8_t kPercent = 0xA4;
}  // namespace

Power power_read() {
  static const I2cChip chip(0x34);
  uint8_t status, percent;
  if (!chip.read(kStatus, &status, 1) || !chip.read(kPercent, &percent, 1)) return {false, 0};
  // Without USB there must be a battery, so its flag is not needed for `on_battery`.
  const uint8_t pct = status & kBatteryPresent ? std::min<uint8_t>(percent, 100) : 0;
  return {(status & kUsbGood) == 0, pct};
}

}  // namespace device
