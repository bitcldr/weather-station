#include <doctest/doctest.h>

#include <cmath>
#include <functional>

#include "hill.h"

static Forecast with_temps(int hours, const std::function<float(int)>& temp) {
  Forecast f{};
  f.hour_count = uint16_t(hours);
  for (int i = 0; i < hours; ++i) f.hours[i] = {i * 3600LL, temp(i), 0, 0, Weather::Clear};
  return f;
}
static const int64_t kNow = 2 * 3600;

TEST_CASE("flat hill") {
  Forecast f = with_temps(48, [](int) { return 12.f; });
  Hill h = Hill::build(&f, kNow);
  for (int x = 0; x <= 480; ++x) CHECK(h.y(float(x)) == doctest::Approx((Hill::kTop + Hill::kBottom) / 2));
  CHECK(Hill::build(nullptr, kNow).y(300) == doctest::Approx((Hill::kTop + Hill::kBottom) / 2));
}

TEST_CASE("one degree does not look like a mountain") {
  Forecast f = with_temps(48, [](int i) { return 10 + (i - 1) / 12.f; });
  Hill h = Hill::build(&f, kNow);
  CHECK(std::fabs(h.y(413) - h.y(62)) <= 62 / 6.f + 0.5f);
  CHECK(h.y(413) < h.y(62));
}

TEST_CASE("large change stays on the screen") {
  for (float dir : {1.f, -1.f}) {
    Forecast f = with_temps(48, [&](int i) { return dir * 20 * std::sin(i * 0.4f); });
    Hill h = Hill::build(&f, kNow);
    for (int x = 0; x <= 480; ++x) {
      CHECK(h.y(float(x)) >= Hill::kTop);
      CHECK(h.y(float(x)) <= Hill::kBottom);
    }
  }
  Forecast up = with_temps(48, [](int i) { return i * 20 / 12.f; });
  CHECK(Hill::build(&up, kNow).y(413) < Hill::build(&up, kNow).y(62) - 30);
}

TEST_CASE("level ground under the house") {
  Forecast f = with_temps(48, [](int i) { return float(i * i % 17); });
  Hill h = Hill::build(&f, kNow);
  for (int x = 20; x <= 112; ++x) CHECK(h.y(float(x)) == doctest::Approx(h.y(62)));
}

TEST_CASE("no steps in the hill") {
  Forecast f = with_temps(48, [](int i) { return i % 2 ? 0.f : 25.f; });
  Hill h = Hill::build(&f, kNow + 1700);
  for (int x = 1; x <= 480; ++x) CHECK(std::fabs(h.y(float(x)) - h.y(float(x - 1))) < 4);
}

TEST_CASE("forecast that ends soon") {
  Forecast f = with_temps(6, [](int i) { return float(i * 3); });
  Hill h = Hill::build(&f, kNow);
  for (int x = 0; x <= 480; ++x) CHECK(std::isfinite(h.y(float(x))));
  CHECK(h.y(460) == doctest::Approx(Hill::kTop).epsilon(0.02));
}

TEST_CASE("ended forecast gives a flat hill") {
  Forecast f = with_temps(6, [](int i) { return float(i * 3); });
  CHECK(Hill::build(&f, 100 * 3600).y(300) == doctest::Approx((Hill::kTop + Hill::kBottom) / 2));
}

TEST_CASE("steady warming gives a steady slope, not stairs") {
  Forecast f = with_temps(48, [](int i) { return float(i * 2); });
  Hill h = Hill::build(&f, kNow);
  const float slope = (h.y(420) - h.y(200)) / 220;
  for (int x = 200; x < 420; ++x)
    CHECK(h.y(float(x + 1)) - h.y(float(x)) == doctest::Approx(slope).epsilon(0.1));
}

TEST_CASE("hill comparison") {
  Forecast a = with_temps(48, [](int i) { return float(i); });
  Forecast b = with_temps(48, [](int i) { return float(-i); });
  CHECK(Hill::build(&a, kNow).differs(Hill::build(&b, kNow), 0.25f));
  CHECK_FALSE(Hill::build(&a, kNow).differs(Hill::build(&a, kNow), 0.25f));
}
