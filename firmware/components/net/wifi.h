#pragma once
#include <string>

#include "app_state.h"

namespace net {

// Connects to the stored network and reconnects without a limit. False if no network is stored.
bool wifi_start();
Link link();

// The rest is for the setup.
enum class Trial : uint8_t { None, Connecting, Ok, WrongPassword, NotFound };
void wifi_prepare_setup();  // starts the radio and stops all connection attempts
void wifi_open_access_point(const std::string& ssid, const std::string& password);
void wifi_close_access_point();
bool wifi_phone_connected();
// Tries a network without storing it. The stored one stays until wifi_keep().
bool wifi_try(const std::string& ssid, const std::string& password);
Trial wifi_trial();
bool wifi_keep();
void wifi_forget();

}  // namespace net
