#pragma once
#include <cstdint>
#include <optional>

// The clock chip PCF85063A. It keeps UTC while a battery is connected.
namespace device {

std::optional<int64_t> rtc_read();  // nothing if the chip lost the time
void rtc_write(int64_t utc);

}  // namespace device
