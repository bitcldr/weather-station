// Registers from the NXP data sheet PCF85063A, revision 7.
#include "clock_chip.h"

#include <esp_log.h>

#include "calendar.h"
#include "i2c_chip.h"

namespace device {
namespace {

constexpr uint8_t kControl = 0x00;      // zero: the clock runs in 24-hour mode
constexpr uint8_t kSeconds = 0x04;      // then minutes, hours, days, weekdays, months, years
constexpr uint8_t kStopped = 0x80;      // in the seconds: the oscillator stopped, so the time is wrong

const I2cChip& chip() {
  static const I2cChip c(0x51);
  return c;
}
int from_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }
uint8_t to_bcd(int v) { return uint8_t(v / 10 << 4 | v % 10); }

}  // namespace

std::optional<int64_t> rtc_read() {
  uint8_t r[7];  // in one transfer, or the time could change in between
  if (!chip().read(kSeconds, r, sizeof r) || r[0] & kStopped) return std::nullopt;
  const DateTime d{2000 + from_bcd(r[6]), from_bcd(r[5] & 0x1F), from_bcd(r[3] & 0x3F),
                   from_bcd(r[2] & 0x3F), from_bcd(r[1] & 0x7F), from_bcd(r[0] & 0x7F)};
  const int64_t t = from_date_time(d);
  const DateTime back = to_date_time(t);  // differs for an impossible date such as 31 February
  if (back.month != d.month || back.day != d.day || back.hour != d.hour || back.minute != d.minute) return std::nullopt;
  return t;
}

void rtc_write(int64_t utc) {
  const DateTime d = to_date_time(utc);
  const uint8_t weekday = uint8_t((utc / 86400 + 4) % 7);  // 1970-01-01 was a Thursday
  // Writing the seconds also clears the "stopped" flag.
  const uint8_t data[] = {kSeconds,       to_bcd(d.second), to_bcd(d.minute), to_bcd(d.hour),
                          to_bcd(d.day), weekday,          to_bcd(d.month),  to_bcd(d.year % 100)};
  // The chip keeps its mode while it has power, so another program can have changed it.
  const uint8_t control[] = {kControl, 0};
  if (!chip().write(control, sizeof control) || !chip().write(data, sizeof data)) ESP_LOGW("clock", "time not written to the clock chip");
}

}  // namespace device
