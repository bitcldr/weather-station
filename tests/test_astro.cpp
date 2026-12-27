#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include "astro.h"

static double dist(double p, double q) {
  double d = std::fabs(p - q);
  return std::min(d, 1 - d);
}

// The moon dates are eclipses, so they do not depend on our own formula.
TEST_CASE("moon phase matches published eclipses") {
  CHECK(dist(astro::moon_phase(1712600460), 0.0) < 0.01);  // 2024-04-08 18:21 new
  CHECK(dist(astro::moon_phase(1741935300), 0.5) < 0.01);  // 2025-03-14 06:55 full
  CHECK(dist(astro::moon_phase(1757268540), 0.5) < 0.01);  // 2025-09-07 18:09 full
  CHECK(dist(astro::moon_phase(1786556220), 0.0) < 0.01);  // 2026-08-12 17:37 new
}

TEST_CASE("next full moon") {
  CHECK(std::llabs(astro::next_full_moon(1757268540 - 5 * 86400) - 1757268540) < 6 * 3600);
}

TEST_CASE("next full moon is always ahead") {
  for (int d = 0; d < 60; ++d) {
    int64_t t = 1757268540 + d * 43200LL;
    int64_t n = astro::next_full_moon(t);
    CHECK(n > t);
    CHECK(n - t < 30 * 86400);
  }
}

TEST_CASE("phase names and light") {
  CHECK(std::string(astro::phase_name(0.99)) == "New moon");
  CHECK(std::string(astro::phase_name(0.25)) == "First quarter");
  CHECK(std::string(astro::phase_name(0.62)) == "Waning gibbous");
  CHECK(astro::moon_illumination(0.5) == doctest::Approx(1.0));
  CHECK(astro::moon_illumination(0.25) == doctest::Approx(0.5));
}

TEST_CASE("London sun times") {
  auto s = astro::sun_times(1782043200, 51.5, -0.12, 3600);  // 2026-06-21
  CHECK(std::llabs(s.rise - 1782013380) < 240);
  CHECK(std::llabs(s.set - 1782073260) < 240);
  auto w = astro::sun_times(1797854400, 51.5, -0.12, 0);  // 2026-12-21
  CHECK(std::llabs(w.rise - 1797840240) < 240);
  CHECK(std::llabs(w.set - 1797868380) < 240);
}

TEST_CASE("far from Greenwich the sun times belong to the local day") {
  // Auckland, UTC+13, 2026-12-21 12:00 local
  int64_t noon = 1797854400 - 13 * 3600;
  auto s = astro::sun_times(noon, -36.85, 174.76, 13 * 3600);
  CHECK(s.rise < noon);
  CHECK(s.set > noon);
  CHECK(astro::sky_state(noon, -36.85, 174.76, 13 * 3600).is_day);
}

TEST_CASE("polar places stay finite for the whole day") {
  CHECK(astro::sun_times(1782043200, 69.65, 18.96, 7200).polar_day);
  CHECK(astro::sun_times(1797854400, 69.65, 18.96, 3600).polar_night);
  for (int64_t base : {1782043200LL, 1797854400LL})
    for (int h = 0; h < 24; ++h) {
      auto k = astro::sky_state(base + h * 3600, 69.65, 18.96, 3600);
      CHECK(std::isfinite(k.height));
      CHECK(k.arc >= 0.f);
      CHECK(k.arc <= 1.f);
      CHECK(k.is_day == (base == 1782043200LL));
      CHECK(std::fabs(k.height) >= 0.0499f);
    }
}

TEST_CASE("sky at noon and sunset") {
  auto noon = astro::sky_state(1797854400, 51.5, -0.12, 0);
  CHECK(noon.is_day);
  CHECK(noon.height > 0.98f);
  auto dusk = astro::sky_state(1797868380 - 300, 51.5, -0.12, 0);
  CHECK(dusk.is_day);
  CHECK(dusk.height < 0.1f);
}

TEST_CASE("sky after midnight belongs to the same night") {
  auto a = astro::sky_state(1797854400 + 11 * 3600, 51.5, -0.12, 0);  // 23:00
  auto b = astro::sky_state(1797854400 + 14 * 3600, 51.5, -0.12, 0);  // 02:00
  CHECK_FALSE(a.is_day);
  CHECK_FALSE(b.is_day);
  CHECK(b.arc > a.arc);
}

TEST_CASE("Samoa keeps its own calendar day") {
  // Apia: longitude -172, but the clock is UTC+13. 2026-12-21 12:00 local.
  int64_t noon = 1797854400 - 13 * 3600;
  auto s = astro::sun_times(noon, -13.83, -171.77, 13 * 3600);
  CHECK(std::llabs((s.rise + s.set) / 2 - noon) < 2 * 3600);
}

TEST_CASE("sun that sets after midnight is still day") {
  // Reykjavik, 2026-06-21: sunset is a few minutes after local midnight.
  auto s = astro::sun_times(1782043200, 64.15, -21.94, 0);
  REQUIRE(s.set > 1782086400);
  CHECK(astro::sky_state(1782086400 + 60, 64.15, -21.94, 0).is_day);
}

TEST_CASE("the sky clock always agrees with a fresh calculation") {
  astro::SkyClock clock;
  const struct { double lat, lon; int32_t offset; } places[] = {
      {51.5, -0.12, 3600}, {69.65, 18.96, 7200}, {-13.8, -171.8, 46800}, {51.5, -0.12, 0}};
  for (const auto& p : places)
    for (int64_t t = 1782031200; t < 1782031200 + 3 * 86400; t += 1100) {
      const auto want = astro::sky_state(t, p.lat, p.lon, p.offset), got = clock.at(t, p.lat, p.lon, p.offset);
      REQUIRE(got.is_day == want.is_day);
      REQUIRE(got.arc == want.arc);
      REQUIRE(got.height == want.height);
    }
}
