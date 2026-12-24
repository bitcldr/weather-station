// Registers from the QST data sheet QMI8658C, revision 0.6. The address and the direction of the
// axes on this board come from Waveshare's examples.
#include "motion.h"

#include <cstdint>

#include "i2c_chip.h"

namespace device {
namespace {

constexpr uint8_t kWhoAmI = 0x00, kId = 0x05;
constexpr uint8_t kInterface = 0x02, kAutoIncrement = 0x40;    // and low bytes first
constexpr uint8_t kAccelerometer = 0x03, k4gAt31Hz = 0x18;
constexpr uint8_t kEnable = 0x08, kAccelerometerOnly = 0x01;
constexpr uint8_t kData = 0x35;
constexpr float kPerG = 8192;

bool start(const I2cChip& chip) {
  uint8_t id = 0;
  if (!chip.read(kWhoAmI, &id, 1) || id != kId) return false;
  const uint8_t setup[][2] = {{kInterface, kAutoIncrement}, {kAccelerometer, k4gAt31Hz}, {kEnable, kAccelerometerOnly}};
  for (const auto& s : setup)
    if (!chip.write(s, sizeof s)) return false;
  return true;
}

}  // namespace

std::optional<Gravity> gravity_read() {
  static const I2cChip chip(0x6B);
  static bool started = false;
  if (!started) {
    started = start(chip);
    return std::nullopt;  // the first measurement needs some time
  }
  uint8_t d[6];
  if (!chip.read(kData, d, sizeof d)) return std::nullopt;
  const auto g = [&d](int i) { return float(int16_t(d[i] | d[i + 1] << 8)) / kPerG; };
  // The sensor measures the push against gravity. Its axes point right, up, and out of the screen.
  return Gravity{-g(0), g(2), g(4)};
}

}  // namespace device
