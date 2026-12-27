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

// Gives the same answers as sky_state, but calculates the sun times only once per day and place.
class SkyClock {
 public:
  SkyState at(int64_t utc, double lat, double lon, int32_t utc_offset_s);

 private:
  int64_t day_ = INT64_MIN;
  double lat_ = 0, lon_ = 0;
  int32_t offset_ = 0;
  SunTimes days_[3];
};

double moon_phase(int64_t utc);  // 0 new, 0.25 first quarter, 0.5 full
double moon_illumination(double phase);
int64_t next_full_moon(int64_t utc);
const char* phase_name(double phase);

}  // namespace astro
