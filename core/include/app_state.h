#pragma once
#include <cstdint>

struct Forecast;

struct Settings {
  char city[64];
  double lat, lon;
  bool fahrenheit, clock_24h;
  uint8_t brightness;  // percent
};

enum class Link : uint8_t { Connecting, Online, Offline };

// The temporary network that a phone uses during the setup.
struct SetupNetwork {
  const char *ssid = "", *password = "";
  bool phone_connected = false;
};

struct AppState {
  Settings settings;
  const Forecast* forecast;  // null before the first download
  bool time_valid;
  Link link;
  bool on_battery;
  uint8_t battery_pct;
  SetupNetwork setup = {};
  const char* version = "";  // of this software
};
