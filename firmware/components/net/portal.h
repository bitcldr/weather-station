#pragma once
#include <string>

#include "app_state.h"

namespace net {

struct SetupInfo {
  std::string ssid, password;
};
SetupInfo portal_start();  // opens a temporary network with the setup page
// True once, after the phone sent everything and the temporary network is closed. Fills only the
// values that the page asks for: the place, the units and the clock.
bool portal_finished(Settings& out);

}  // namespace net
