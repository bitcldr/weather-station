#pragma once
#include <cstdint>
#include <string>

#include "gfx.h"

// Seconds until the next forecast request.
int refresh_delay_s(int failures_in_a_row);
bool is_night(int local_minute);  // 22:00 to 07:00
// Percent. Dim from 22:00 to 07:00, except for 15 seconds after a touch.
int brightness_now(int local_minute, uint32_t ms_since_touch, int normal_pct);
// The shortest wait between two frames.
int frame_interval_ms(bool on_battery);
// Moves still text by one pixel every three minutes, so that it does not burn into the panel.
Point text_shift(int64_t utc);
// Empty while the forecast is less than two hours old.
std::string age_label(int64_t fetched_at, int64_t now);

std::string format_temp(float celsius, bool fahrenheit);
std::string format_time(int64_t utc, int32_t offset_s, bool clock_24h);
std::string format_date(int64_t utc, int32_t offset_s);  // such as "Sun 27 Dec"
std::string format_hour(int64_t utc, int32_t offset_s, bool clock_24h);
