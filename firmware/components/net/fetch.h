#pragma once
#include <functional>

#include "app_state.h"
#include "forecast.h"

namespace net {

// Asks for the forecast of the place in the settings, now and then every 15 minutes. A second call
// changes the place. `on_forecast` runs in the network task.
void fetch_start(const Settings& s, std::function<void(const Forecast&)> on_forecast);
void fetch_now();
// No request and no report until the next fetch_start(), so that the weather of the old place
// cannot arrive after a new setup.
void fetch_pause();
// True after two failed requests in a row, for example if the router has no internet.
bool fetch_failing();

}  // namespace net
