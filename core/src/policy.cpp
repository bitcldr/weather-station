#include "policy.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "calendar.h"

namespace {
constexpr int kRefresh = 900, kFirstRetry = 60;
constexpr int kNightStart = 22 * 60, kNightEnd = 7 * 60, kNightPct = 10;
constexpr uint32_t kWakeMs = 15000;

int local_minute_of_day(int64_t utc, int32_t offset_s) {
  constexpr int64_t kDay = 86400;
  return int((((utc + offset_s) % kDay + kDay) % kDay) / 60);
}

template <typename... Args>
std::string print(const char* format, Args... args) {
  char text[40];
  std::snprintf(text, sizeof text, format, args...);
  return text;
}

int hour_12(int hour) { return hour % 12 == 0 ? 12 : hour % 12; }
const char* half_of_day(int hour) { return hour < 12 ? "AM" : "PM"; }
}  // namespace

int refresh_delay_s(int failures) {
  if (failures <= 0 || failures > 4) return kRefresh;
  return kFirstRetry << (failures - 1);
}

bool is_night(int local_minute) { return local_minute >= kNightStart || local_minute < kNightEnd; }

int brightness_now(int local_minute, uint32_t ms_since_touch, int normal_pct) {
  return is_night(local_minute) && ms_since_touch >= kWakeMs ? std::min(normal_pct, kNightPct) : normal_pct;
}

int frame_interval_ms(bool on_battery) { return on_battery ? 66 : 5; }

Point text_shift(int64_t utc) {
  // Walks a 5 x 5 grid row by row, alternating direction, and then the same way back.
  constexpr int kSide = 5, kLast = kSide * kSide - 1;
  const int step = int(utc / 180 % (2 * kLast));
  const int cell = step <= kLast ? step : 2 * kLast - step;
  const int row = cell / kSide, along = cell % kSide;
  return {float((row % 2 ? kSide - 1 - along : along) - 2), float(row - 2)};
}

std::string age_label(int64_t fetched_at, int64_t now) {
  const int64_t hours = (now - fetched_at) / 3600;
  if (hours < 2) return "";
  if (hours < 24) return print("Updated %d h ago", int(hours));
  const int days = int(hours / 24);
  return print(days == 1 ? "Updated %d day ago" : "Updated %d days ago", days);
}

std::string format_temp(float celsius, bool fahrenheit) {
  const int degrees = int(std::lround(fahrenheit ? celsius * 1.8f + 32 : celsius));
  return print("%s%d°", degrees < 0 ? "\u2212" : "", std::abs(degrees));
}

std::string format_time(int64_t utc, int32_t offset_s, bool clock_24h) {
  const int minute = local_minute_of_day(utc, offset_s), hour = minute / 60;
  if (clock_24h) return print("%02d:%02d", hour, minute % 60);
  return print("%d:%02d %s", hour_12(hour), minute % 60, half_of_day(hour));
}

std::string format_date(int64_t utc, int32_t offset_s) {
  static const char* const kDays[] = {"Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed"};  // day 0 was a Thursday
  static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  constexpr int64_t kDay = 86400;
  const int64_t local = utc + offset_s, day = (local - ((local % kDay) + kDay) % kDay) / kDay;
  const DateTime d = to_date_time(local);
  return print("%s %d %s", kDays[(day % 7 + 7) % 7], int(d.day), kMonths[d.month - 1]);
}

std::string format_hour(int64_t utc, int32_t offset_s, bool clock_24h) {
  const int hour = local_minute_of_day(utc, offset_s) / 60;
  if (clock_24h) return print("%02d:00", hour);
  return print("%d %s", hour_12(hour), half_of_day(hour));
}
