#pragma once
#include "app_state.h"
#include "forecast.h"
#include "soundscape.h"

// Settings and the last forecast, kept in flash.
namespace device {

void storage_start();
bool load_settings(Settings& out);  // leaves `out` unchanged when it returns false
bool save_settings(const Settings& s);  // a new place also removes the stored forecast
void clear_settings();
bool load_sound(SoundSettings& out);
bool save_sound(const SoundSettings& s);
bool load_forecast(Forecast& out);
// Writes at most once per hour, because flash memory wears out. Returns true if it wrote.
bool save_forecast(const Forecast& f, int64_t now);

}  // namespace device
