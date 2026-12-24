#pragma once
#include <cstdint>

namespace astro {

struct SunTimes {
  int64_t rise, set;
  bool polar_day, polar_night;
};

// height drives the scene colors: sin(pi * arc) by day, negative by night.
struct SkyState {
  float height;
  float arc;
  bool is_day;
};

SunTimes sun_times(int64_t utc, double lat, double lon, int32_t utc_offset_s);
SkyState sky_state(int64_t utc, double lat, double lon, int32_t utc_offset_s);
double moon_phase(int64_t utc);  // 0 new, 0.25 first quarter, 0.5 full
double moon_illumination(double phase);
int64_t next_full_moon(int64_t utc);
const char* phase_name(double phase);

}  // namespace astro
