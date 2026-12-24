#pragma once
#include <cstdint>
#include <functional>

namespace net {

// Sets the system clock from the internet and repeats it each hour.
void time_start(std::function<void(int64_t utc)> on_sync);
// False until the internet or the clock chip set the system clock.
bool time_valid();

}  // namespace net
