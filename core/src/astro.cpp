#include "astro.h"

#include <algorithm>
#include <cmath>

namespace astro {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRad = kPi / 180;
constexpr int64_t kDay = 86400;
constexpr float kPolarHeight = 0.05f;

double centuries(double utc) { return (utc / kDay + 2440587.5 - 2451545.0) / 36525.0; }

struct SunPosition {
  double declination;    // radians
  double equation_time;  // seconds
};

SunPosition sun_position(double utc) {  // NOAA solar equations
  const double t = centuries(utc);
  const double l0 = std::fmod(280.46646 + t * (36000.76983 + t * 0.0003032), 360) * kRad;
  const double m = (357.52911 + t * (35999.05029 - 0.0001537 * t)) * kRad;
  const double e = 0.016708634 - t * 0.000042037;
  const double center = (1.914602 - t * 0.004817) * std::sin(m) + 0.019993 * std::sin(2 * m) +
                        0.000289 * std::sin(3 * m);
  const double omega = (125.04 - 1934.136 * t) * kRad;
  const double lambda = l0 + (center - 0.00569 - 0.00478 * std::sin(omega)) * kRad;
  const double eps = (23.439291 - t * 0.0130042 + 0.00256 * std::cos(omega)) * kRad;
  const double y = std::pow(std::tan(eps / 2), 2);
  const double eq = y * std::sin(2 * l0) - 2 * e * std::sin(m) +
                    4 * e * y * std::sin(m) * std::cos(2 * l0) -
                    0.5 * y * y * std::sin(4 * l0) - 1.25 * e * e * std::sin(2 * m);
  return {std::asin(std::sin(eps) * std::sin(lambda)), eq / kRad * 240};
}

// Half the length of the day in seconds. 0 means no sunrise, half a day means no sunset.
double half_day(double utc, double lat) {
  const double phi = std::clamp(lat, -89.9, 89.9) * kRad;
  const double decl = sun_position(utc).declination;
  const double c = std::cos(90.833 * kRad) / (std::cos(phi) * std::cos(decl)) -
                   std::tan(phi) * std::tan(decl);
  return std::acos(std::clamp(c, -1.0, 1.0)) / kRad * 240;
}

double elongation(double utc) {  // moon minus sun, degrees, main terms from Meeus
  const double t = centuries(utc);
  const double d = 297.8501921 + 445267.1114034 * t;
  const double m = (357.5291092 + 35999.0502909 * t) * kRad;
  const double mp = (134.9633964 + 477198.8675055 * t) * kRad;
  const double d2 = 2 * d * kRad;
  return d + 6.289 * std::sin(mp) + 1.274 * std::sin(d2 - mp) + 0.658 * std::sin(d2) +
         0.214 * std::sin(2 * mp) - 0.186 * std::sin(m) - 1.915 * std::sin(m);
}

int64_t local_day(int64_t utc, int32_t utc_offset_s) {
  const int64_t local = utc + utc_offset_s;
  return local / kDay - (local % kDay < 0);
}
}  // namespace

SunTimes sun_times(int64_t utc, double lat, double lon, int32_t utc_offset_s) {
  const int64_t day = local_day(utc, utc_offset_s);
  const double clock_noon = double(day * kDay + kDay / 2 - utc_offset_s);
  double noon = double(day * kDay + kDay / 2) - lon * 240 - sun_position(clock_noon).equation_time;
  // Some zones, such as Samoa, sit across the date line from their longitude.
  while (noon - clock_noon > kDay / 2) noon -= kDay;
  while (clock_noon - noon > kDay / 2) noon += kDay;

  const double at_noon = half_day(noon, lat);
  if (at_noon <= 0) return {int64_t(noon), int64_t(noon), false, true};
  if (at_noon >= kDay / 2 - 1)
    return {int64_t(noon) - kDay / 2, int64_t(noon) + kDay / 2, true, false};
  // The sun moves between noon and the event, so use its position at the event.
  const double before = half_day(noon - at_noon, lat);
  const double after = half_day(noon + at_noon, lat);
  return {int64_t(noon - before), int64_t(noon + after), false, false};
}

SkyState sky_state(int64_t utc, double lat, double lon, int32_t utc_offset_s) {
  return SkyClock().at(utc, lat, lon, utc_offset_s);
}

SkyState SkyClock::at(int64_t utc, double lat, double lon, int32_t utc_offset_s) {
  const SunTimes* const days = days_;
  const int64_t today = local_day(utc, utc_offset_s);
  if (today != day_ || lat != lat_ || lon != lon_ || utc_offset_s != offset_) {
    for (int i = 0; i < 3; ++i) days_[i] = sun_times(utc + (i - 1) * kDay, lat, lon, utc_offset_s);
    day_ = today, lat_ = lat, lon_ = lon, offset_ = utc_offset_s;
  }

  // In high summer the sun can set after midnight, so yesterday's day counts too.
  for (const SunTimes& d : days_) {
    if (utc < d.rise || utc >= d.set) continue;
    const float arc = float(double(utc - d.rise) / double(d.set - d.rise));
    float height = std::sin(float(kPi) * arc);
    if (d.polar_day) height = std::max(height, kPolarHeight);
    return {height, arc, true};
  }
  int64_t dusk = days[0].set, dawn = days[2].rise;
  for (const SunTimes& d : days_) {
    if (d.set <= utc) dusk = std::max(dusk, d.set);
    if (d.rise > utc) dawn = std::min(dawn, d.rise);
  }
  const float arc =
      std::clamp(float(double(utc - dusk) / double(std::max<int64_t>(dawn - dusk, 1))), 0.f, 1.f);
  float height = -std::sin(float(kPi) * arc);
  if (days[1].polar_night) height = std::min(height, -kPolarHeight);
  return {height, arc, false};
}

double moon_phase(int64_t utc) {
  const double p = std::fmod(elongation(double(utc)) / 360, 1.0);
  return p < 0 ? p + 1 : p;
}

double moon_illumination(double phase) { return (1 - std::cos(phase * 2 * kPi)) / 2; }

int64_t next_full_moon(int64_t utc) {
  const auto past_full = [](int64_t t) {
    const double p = moon_phase(t);
    return p >= 0.5 && p < 0.75;
  };
  int64_t lo = utc;
  while (past_full(lo) || !past_full(lo + 3600)) lo += 3600;
  int64_t hi = lo + 3600;
  while (hi - lo > 60) {
    const int64_t mid = (lo + hi) / 2;
    (past_full(mid) ? hi : lo) = mid;
  }
  return hi;
}

const char* phase_name(double phase) {
  static const char* const kNames[] = {"New moon",  "Waxing crescent", "First quarter", "Waxing gibbous",
                                       "Full moon", "Waning gibbous",  "Last quarter",  "Waning crescent"};
  return kNames[int(std::lround(phase * 8)) & 7];
}

}  // namespace astro
