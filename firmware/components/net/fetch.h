#pragma once
#include <functional>

#include "app_state.h"
#include "forecast.h"

namespace net {

// Asks for the forecast of the place in the settings, now and then every 15 minutes. A second call
// changes the place. `on_forecast` runs in the network task.
void fetch_start(const Settings& s, std::function<void(const Forecast&)> on_forecast);
void fetch_now();

}  // namespace net
