#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// The device stores these numbers in flash, so new values go at the end.
enum class Weather : uint8_t { Clear, Cloudy, Fog, Rain, Snow, Storm, Overcast };
constexpr int kWeatherCount = 7;

struct Hour {
  int64_t t;
  float temp_c;
  float wind_kmh;
  uint8_t rain_pct;
  Weather weather;
};

struct Day {
  int64_t t;
  float hi_c, lo_c;
  uint8_t rain_pct;
  Weather weather;
};

// Holds no pointers, so it can be stored in flash as one block.
struct Forecast {
  int64_t fetched_at;
  int32_t utc_offset_s;
  Hour current;
  std::array<Hour, 170> hours;  // seven days with a clock change have 167 or 169
  uint16_t hour_count;
  std::array<Day, 7> days;
  uint8_t day_count;
};

Weather weather_from_wmo(int code);
// The place is rounded to about one kilometer, because the service needs no more.
std::string forecast_url(double lat, double lon);
// Leaves `out` unchanged when it returns false.
bool parse_forecast(std::string_view json, int64_t fetched_at, Forecast& out);
std::optional<Hour> forecast_at(const Forecast& f, int64_t t);
std::optional<Hour> forecast_now(const Forecast& f, int64_t t);
